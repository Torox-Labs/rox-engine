#include "RoxShaderTranspiler.h"
#include "RoxShaderCodeParser.h"

#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <SPIRV/GlslangToSpv.h>

#include <spirv_msl.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace RoxRender
{

namespace
{

constexpr unsigned int kVsUboBinding = 16;
constexpr unsigned int kFsUboBinding = 17;

std::once_flag s_glslang_init_flag;

void ensureGlslangInitialized()
{
    std::call_once(s_glslang_init_flag, []() {
        glslang::InitializeProcess();
    });
}

std::string trim(const std::string& s)
{
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
        ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
        --end;
    return s.substr(start, end - start);
}

bool isIdentChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

std::vector<std::string> splitWhitespace(const std::string& s)
{
    std::vector<std::string> tokens;
    size_t i = 0;
    while (i < s.size())
    {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i])))
            ++i;
        if (i >= s.size())
            break;
        size_t j = i;
        while (j < s.size() && !std::isspace(static_cast<unsigned char>(s[j])))
            ++j;
        tokens.push_back(s.substr(i, j - i));
        i = j;
    }
    return tokens;
}

bool isSamplerType(const std::string& type_name)
{
    return type_name == "sampler2D" || type_name == "samplerCube";
}

RoxShader::UNIFORM_TYPE uniformTypeFromString(const std::string& type_name)
{
    if (type_name == "float") return RoxShader::UNIFORM_FLOAT;
    if (type_name == "vec2") return RoxShader::UNIFORM_VEC2;
    if (type_name == "vec3") return RoxShader::UNIFORM_VEC3;
    if (type_name == "vec4") return RoxShader::UNIFORM_VEC4;
    if (type_name == "mat4") return RoxShader::UNIFORM_MAT4;
    if (type_name == "sampler2D") return RoxShader::UNIFORM_SAMPLER2D;
    if (type_name == "samplerCube") return RoxShader::UNIFORM_SAMPLER_CUBE;
    return RoxShader::UNIFORM_NOT_FOUND;
}

int locationSlotsForType(const std::string& type_name, unsigned int array_size)
{
    int per_elem = 1;
    if (type_name == "mat2")
        per_elem = 2;
    else if (type_name == "mat3")
        per_elem = 3;
    else if (type_name == "mat4")
        per_elem = 4;
    return per_elem * static_cast<int>(array_size > 0 ? array_size : 1);
}

int fixedAttributeLocation(const std::string& name)
{
    if (name == "_rox_Vertex")
        return 0;
    if (name == "_rox_Normal")
        return 1;
    if (name == "_rox_Color")
        return 2;
    const char* tc_prefix = "_rox_MultiTexCoord";
    const size_t prefix_len = std::strlen(tc_prefix);
    if (name.rfind(tc_prefix, 0) == 0)
    {
        const std::string suffix = name.substr(prefix_len);
        if (suffix.empty())
            return 3;
        return 3 + std::atoi(suffix.c_str());
    }
    return -1;
}

struct ParsedDecl
{
    std::string storage;          // "uniform", "in", "out"
    std::string qualifiers;       // e.g. "flat ", "smooth ", "noperspective "
    std::string type;
    std::string name;
    unsigned int array_size = 1;
    bool is_array = false;
    bool has_layout = false;
    std::string raw;
};

struct StatementSpan
{
    size_t start = 0;
    size_t end = 0; // exclusive
    std::string text;
};

// Collects top-level semicolon-terminated statements outside braces (skips structs/functions/preprocessor).
std::vector<StatementSpan> collectTopLevelStatements(const std::string& code)
{
    std::vector<StatementSpan> out;
    int brace_depth = 0;
    size_t stmt_start = 0;
    bool at_line_start = true;
    bool in_preprocessor = false;

    for (size_t i = 0; i < code.size(); ++i)
    {
        const char c = code[i];

        if (in_preprocessor)
        {
            if (c == '\n')
            {
                in_preprocessor = false;
                at_line_start = true;
                if (brace_depth == 0)
                    stmt_start = i + 1;
            }
            continue;
        }

        if (at_line_start && brace_depth == 0)
        {
            if (c == '#')
            {
                in_preprocessor = true;
                continue;
            }
            if (!std::isspace(static_cast<unsigned char>(c)))
                at_line_start = false;
        }

        if (c == '\n')
            at_line_start = true;
        else if (!std::isspace(static_cast<unsigned char>(c)))
            at_line_start = false;

        if (c == '{')
        {
            ++brace_depth;
            continue;
        }
        if (c == '}')
        {
            if (brace_depth > 0)
                --brace_depth;
            if (brace_depth == 0)
                stmt_start = i + 1;
            continue;
        }
        if (c == ';' && brace_depth == 0)
        {
            const std::string raw = code.substr(stmt_start, i - stmt_start + 1);
            if (raw.find('{') == std::string::npos && raw.find('}') == std::string::npos &&
                (raw.find('(') == std::string::npos || raw.find("layout") != std::string::npos))
            {
                out.push_back({stmt_start, i + 1, raw});
            }
            stmt_start = i + 1;
        }
    }
    return out;
}

bool parseStorageDeclaration(const std::string& raw_stmt, ParsedDecl& out)
{
    std::string s = trim(raw_stmt);
    if (s.empty() || s.back() != ';')
        return false;
    s.pop_back();
    s = trim(s);
    if (s.empty())
        return false;

    // Ignore default initializers if somehow present (strip "= ...")
    const size_t eq_pos = s.find('=');
    if (eq_pos != std::string::npos)
    {
        // Make sure '=' isn't inside layout(...)
        const size_t lparen = s.find('(');
        const size_t rparen = s.find(')');
        if (lparen == std::string::npos || eq_pos > rparen)
            s = trim(s.substr(0, eq_pos));
    }

    // Handle optional layout(...) prefix
    bool has_layout = false;
    if (s.rfind("layout", 0) == 0)
    {
        size_t pos = 6;
        while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos])))
            ++pos;
        if (pos < s.size() && s[pos] == '(')
        {
            int depth = 1;
            ++pos;
            while (pos < s.size() && depth > 0)
            {
                if (s[pos] == '(') ++depth;
                else if (s[pos] == ')') --depth;
                ++pos;
            }
            if (depth == 0)
            {
                has_layout = true;
                s = trim(s.substr(pos));
            }
        }
    }

    // Skip comma-separated multi-declarations for safety; handle single declaration cleanly
    if (s.find(',') != std::string::npos)
        return false;

    const auto tokens = splitWhitespace(s);
    if (tokens.size() < 3)
        return false;

    std::string storage;
    std::string qualifiers;
    size_t idx = 0;
    for (; idx + 2 < tokens.size(); ++idx)
    {
        const std::string& tok = tokens[idx];
        if (tok == "uniform" || tok == "in" || tok == "out")
        {
            storage = tok;
            ++idx;
            break;
        }
        if (tok == "flat" || tok == "smooth" || tok == "noperspective" ||
            tok == "centroid" || tok == "sample" || tok == "highp" ||
            tok == "mediump" || tok == "lowp")
        {
            qualifiers += tok + " ";
        }
        else
        {
            return false;
        }
    }

    if (storage.empty() || idx + 1 >= tokens.size())
        return false;

    // Allow precision qualifier after storage
    if (tokens[idx] == "highp" || tokens[idx] == "mediump" || tokens[idx] == "lowp")
    {
        qualifiers += tokens[idx] + " ";
        ++idx;
    }

    if (idx + 1 != tokens.size() - 1)
    {
        // Might be "type name [N]" with space before bracket
        std::string tail;
        for (size_t k = idx + 1; k < tokens.size(); ++k)
            tail += tokens[k];
        std::string type = tokens[idx];
        std::string name_part = tail;
        if (type.empty() || name_part.empty())
            return false;

        unsigned int arr = 1;
        bool is_arr = false;
        const size_t lb = name_part.find('[');
        if (lb != std::string::npos)
        {
            const size_t rb = name_part.find(']', lb + 1);
            if (rb == std::string::npos)
                return false;
            is_arr = true;
            const std::string count_str = trim(name_part.substr(lb + 1, rb - lb - 1));
            if (count_str.empty())
                return false;
            arr = static_cast<unsigned int>(std::max(1, std::atoi(count_str.c_str())));
            name_part = trim(name_part.substr(0, lb));
        }

        if (name_part.empty() || !isIdentChar(name_part[0]))
            return false;

        out = {storage, qualifiers, type, name_part, arr, is_arr, has_layout, raw_stmt};
        return true;
    }

    std::string type = tokens[idx];
    std::string name_part = tokens[idx + 1];

    unsigned int arr = 1;
    bool is_arr = false;
    const size_t lb = name_part.find('[');
    if (lb != std::string::npos)
    {
        const size_t rb = name_part.find(']', lb + 1);
        if (rb == std::string::npos)
            return false;
        is_arr = true;
        const std::string count_str = trim(name_part.substr(lb + 1, rb - lb - 1));
        if (count_str.empty())
            return false;
        arr = static_cast<unsigned int>(std::max(1, std::atoi(count_str.c_str())));
        name_part = trim(name_part.substr(0, lb));
    }

    if (name_part.empty() || (!std::isalpha(static_cast<unsigned char>(name_part[0])) && name_part[0] != '_'))
        return false;

    out = {storage, qualifiers, type, name_part, arr, is_arr, has_layout, raw_stmt};
    return true;
}

std::string formatDeclBody(const ParsedDecl& d)
{
    std::string s = d.type + " " + d.name;
    if (d.is_array)
        s += "[" + std::to_string(d.array_size) + "]";
    return s;
}

bool containsIdentifier(const std::string& code, const std::string& ident)
{
    size_t pos = 0;
    while ((pos = code.find(ident, pos)) != std::string::npos)
    {
        const bool left_ok = (pos == 0) || !isIdentChar(code[pos - 1]);
        const size_t end = pos + ident.size();
        const bool right_ok = (end >= code.size()) || !isIdentChar(code[end]);
        if (left_ok && right_ok)
            return true;
        pos = end;
    }
    return false;
}

// Finds top-level "void main(...)" header and rewrites it to "void _rox_user_main(...)",
// appending a wrapper main() that handles _rox_flip_y and default gl_PointSize.
bool wrapVertexMain(std::string& code, bool has_flip_y, bool emit_point_size)
{
    int brace_depth = 0;
    size_t pos = 0;
    while (pos < code.size())
    {
        const char c = code[pos];
        if (c == '{')
        {
            ++brace_depth;
            ++pos;
            continue;
        }
        if (c == '}')
        {
            if (brace_depth > 0) --brace_depth;
            ++pos;
            continue;
        }

        if (brace_depth == 0 && code.compare(pos, 4, "main") == 0)
        {
            const bool left_ok = (pos == 0) || !isIdentChar(code[pos - 1]);
            const size_t after_main = pos + 4;
            const bool right_ok = (after_main < code.size()) && !isIdentChar(code[after_main]);
            if (left_ok && right_ok)
            {
                size_t p = after_main;
                while (p < code.size() && std::isspace(static_cast<unsigned char>(code[p])))
                    ++p;
                if (p < code.size() && code[p] == '(')
                {
                    code.replace(pos, 4, "_rox_user_main");
                    std::string wrapper = "\nvoid main()\n{\n    _rox_user_main();\n";
                    if (has_flip_y)
                        wrapper += "    gl_Position.y *= _rox_flip_y;\n";
                    if (emit_point_size)
                        wrapper += "    gl_PointSize = 1.0;\n";
                    wrapper += "}\n";
                    code.append(wrapper);
                    return true;
                }
            }
        }
        ++pos;
    }
    return false;
}

void upgradeVersionDirective(std::string& code)
{
    const size_t pos = code.find("#version");
    if (pos != std::string::npos)
    {
        size_t line_end = code.find('\n', pos);
        if (line_end == std::string::npos)
            line_end = code.size();
        code.replace(pos, line_end - pos, "#version 450 core");
    }
    else
    {
        code.insert(0, "#version 450 core\n");
    }
}

struct EditRange
{
    size_t start = 0;
    size_t end = 0;
    std::string replacement;
};

void applyEdits(std::string& code, std::vector<EditRange>& edits)
{
    std::sort(edits.begin(), edits.end(), [](const EditRange& a, const EditRange& b) {
        return a.start > b.start;
    });
    for (const auto& e : edits)
        code.replace(e.start, e.end - e.start, e.replacement);
}

bool compileSingleStageToSpv(EShLanguage lang,
                             const std::string& src,
                             const char* stage_label,
                             std::vector<uint32_t>& out_spv,
                             std::string& out_error)
{
    ensureGlslangInitialized();

    const EShMessages messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);

    glslang::TShader shader(lang);
    const char* cstr = src.c_str();
    shader.setStrings(&cstr, 1);
    shader.setEnvInput(glslang::EShSourceGlsl, lang, glslang::EShClientVulkan, 110);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_1);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_3);

    const TBuiltInResource* resources = GetDefaultResources();
    if (!shader.parse(resources, 450, false, messages))
    {
        out_error = std::string(stage_label) + " shader parse failed:\n" +
                    shader.getInfoLog() + "\n" + shader.getInfoDebugLog();
        return false;
    }

    glslang::TProgram program;
    program.addShader(&shader);
    if (!program.link(messages))
    {
        out_error = std::string(stage_label) + " shader link failed:\n" +
                    program.getInfoLog() + "\n" + program.getInfoDebugLog();
        return false;
    }

    glslang::SpvOptions spv_opts;
    spv_opts.generateDebugInfo = false;
    spv_opts.stripDebugInfo = false;
    spv_opts.disableOptimizer = true;

    glslang::GlslangToSpv(*program.getIntermediate(lang), out_spv, &spv_opts);
    if (out_spv.empty())
    {
        out_error = std::string("glslang produced empty SPIR-V output for ") + stage_label + " shader";
        return false;
    }
    return true;
}

bool compilePairToSpv(const std::string& vs_src,
                      const std::string& fs_src,
                      std::vector<uint32_t>& out_vs_spv,
                      std::vector<uint32_t>& out_fs_spv,
                      std::string& out_error)
{
    if (!compileSingleStageToSpv(EShLangVertex, vs_src, "Vertex", out_vs_spv, out_error))
        return false;
    if (!compileSingleStageToSpv(EShLangFragment, fs_src, "Fragment", out_fs_spv, out_error))
        return false;
    return true;
}

bool isPredefinedMatrix(const std::string& name)
{
    return name == "_rox_ModelViewProjectionMatrix" ||
           name == "_rox_ModelViewMatrix" ||
           name == "_rox_ProjectionMatrix";
}

struct ReflectedMember
{
    int offset = -1;
    unsigned int array_stride = 0;
    unsigned int matrix_stride = 0;
};

void reflectUboMembers(spirv_cross::CompilerMSL& compiler,
                       const spirv_cross::SmallVector<spirv_cross::Resource>& ubos,
                       unsigned int target_binding,
                       unsigned int& out_size,
                       std::map<std::string, ReflectedMember>& out_members)
{
    for (const auto& ubo : ubos)
    {
        const unsigned int binding = compiler.get_decoration(ubo.id, spv::DecorationBinding);
        if (binding != target_binding)
            continue;

        const auto& base_type = compiler.get_type(ubo.base_type_id);
        out_size = static_cast<unsigned int>(compiler.get_declared_struct_size(base_type));

        const uint32_t member_count = static_cast<uint32_t>(base_type.member_types.size());
        for (uint32_t m = 0; m < member_count; ++m)
        {
            const std::string mname = compiler.get_member_name(base_type.self, m);
            ReflectedMember info;
            info.offset = static_cast<int>(compiler.type_struct_member_offset(base_type, m));

            const auto& mtype = compiler.get_type(base_type.member_types[m]);
            if (!mtype.array.empty())
            {
                info.array_stride = static_cast<unsigned int>(
                    compiler.type_struct_member_array_stride(base_type, m));
            }
            if (mtype.columns > 1)
            {
                info.matrix_stride = static_cast<unsigned int>(
                    compiler.type_struct_member_matrix_stride(base_type, m));
            }

            out_members[mname] = info;
        }
        break;
    }
}

void insertAfterVersion(std::string& code, const std::string& insertion)
{
    const size_t vpos = code.find("#version");
    if (vpos != std::string::npos)
    {
        size_t nl = code.find('\n', vpos);
        if (nl == std::string::npos)
        {
            code.push_back('\n');
            nl = code.size() - 1;
        }
        code.insert(nl + 1, insertion);
    }
    else
    {
        code.insert(0, insertion);
    }
}

} // namespace

bool transpileGlslToMetal(const char* vertex_code,
                          const char* fragment_code,
                          MetalTranspileResult& out)
{
    out = MetalTranspileResult();
    if (!vertex_code || !fragment_code)
    {
        out.error = "Null vertex or fragment shader source";
        return false;
    }

    // Step 1: Run RoxShaderCodeParser -> GLSL 330/400 core
    RoxShaderCodeParser vs_parser(vertex_code);
    RoxShaderCodeParser fs_parser(fragment_code);

    if (!vs_parser.convertToGlsl3(false))
    {
        out.error = std::string("Vertex RoxShaderCodeParser failed: ") + vs_parser.getError();
        return false;
    }
    if (!fs_parser.convertToGlsl3(true))
    {
        out.error = std::string("Fragment RoxShaderCodeParser failed: ") + fs_parser.getError();
        return false;
    }

    std::string vs_code = vs_parser.getCode();
    std::string fs_code = fs_parser.getCode();

    upgradeVersionDirective(vs_code);
    upgradeVersionDirective(fs_code);

    // Step 2: Parse top-level declarations in VS and FS
    const auto vs_stmts = collectTopLevelStatements(vs_code);
    const auto fs_stmts = collectTopLevelStatements(fs_code);

    std::vector<ParsedDecl> vs_uniforms;
    std::vector<ParsedDecl> fs_uniforms;
    std::vector<ParsedDecl> vs_samplers;
    std::vector<ParsedDecl> fs_samplers;

    std::map<std::string, int> varying_locations;
    int next_varying_loc = 0;
    int next_fs_out_loc = 0;

    std::vector<EditRange> vs_edits;
    std::vector<EditRange> fs_edits;

    // Track deterministic uniform declaration order (matching RoxRenderOpengl)
    std::vector<MetalUniformBinding> declared_uniforms;
    auto findOrAddUniform = [&](const ParsedDecl& d) -> MetalUniformBinding& {
        for (auto& u : declared_uniforms)
        {
            if (u.name == d.name)
                return u;
        }
        MetalUniformBinding u;
        u.name = d.name;
        u.type = uniformTypeFromString(d.type);
        u.array_size = d.array_size;
        declared_uniforms.push_back(u);
        return declared_uniforms.back();
    };

    // Unified sampler slot table across VS + FS
    std::map<std::string, int> sampler_slots;
    int next_sampler_slot = 0;
    auto assignSamplerSlot = [&](const std::string& name) -> int {
        auto it = sampler_slots.find(name);
        if (it != sampler_slots.end())
            return it->second;
        const int slot = next_sampler_slot++;
        sampler_slots[name] = slot;
        return slot;
    };

    // Process VS declarations
    for (const auto& stmt : vs_stmts)
    {
        ParsedDecl d;
        if (!parseStorageDeclaration(stmt.text, d))
            continue;

        if (d.storage == "in")
        {
            if (!d.has_layout)
            {
                const int loc = fixedAttributeLocation(d.name);
                if (loc >= 0)
                {
                    vs_edits.push_back({stmt.start, stmt.end,
                                        "\nlayout(location = " + std::to_string(loc) + ") " +
                                        d.qualifiers + "in " + formatDeclBody(d) + ";"});
                    if (std::find(out.vertex_attributes.begin(), out.vertex_attributes.end(), loc) ==
                        out.vertex_attributes.end())
                    {
                        out.vertex_attributes.push_back(loc);
                    }
                }
            }
        }
        else if (d.storage == "out")
        {
            if (!d.has_layout)
            {
                auto it = varying_locations.find(d.name);
                int loc = 0;
                if (it != varying_locations.end())
                {
                    loc = it->second;
                }
                else
                {
                    loc = next_varying_loc;
                    varying_locations[d.name] = loc;
                    next_varying_loc += locationSlotsForType(d.type, d.array_size);
                }
                vs_edits.push_back({stmt.start, stmt.end,
                                    "\nlayout(location = " + std::to_string(loc) + ") " +
                                    d.qualifiers + "out " + formatDeclBody(d) + ";"});
            }
        }
        else if (d.storage == "uniform")
        {
            if (isSamplerType(d.type))
            {
                const int slot = assignSamplerSlot(d.name);
                MetalUniformBinding& u = findOrAddUniform(d);
                u.sampler_slot = slot;
                u.sampler_in_vs = true;
                vs_samplers.push_back(d);
                vs_edits.push_back({stmt.start, stmt.end,
                                    "\nlayout(set = 0, binding = " + std::to_string(slot) + ") " +
                                    "uniform " + formatDeclBody(d) + ";"});
            }
            else if (!d.has_layout)
            {
                if (!isPredefinedMatrix(d.name))
                    findOrAddUniform(d);
                vs_uniforms.push_back(d);
                vs_edits.push_back({stmt.start, stmt.end, ""});
            }
        }
    }

    // Process FS declarations
    for (const auto& stmt : fs_stmts)
    {
        ParsedDecl d;
        if (!parseStorageDeclaration(stmt.text, d))
            continue;

        if (d.storage == "in")
        {
            if (!d.has_layout)
            {
                auto it = varying_locations.find(d.name);
                int loc = 0;
                if (it != varying_locations.end())
                {
                    loc = it->second;
                }
                else
                {
                    // Unmatched FS input: still assign a location so glslang compiles cleanly
                    loc = next_varying_loc;
                    varying_locations[d.name] = loc;
                    next_varying_loc += locationSlotsForType(d.type, d.array_size);
                }
                fs_edits.push_back({stmt.start, stmt.end,
                                    "\nlayout(location = " + std::to_string(loc) + ") " +
                                    d.qualifiers + "in " + formatDeclBody(d) + ";"});
            }
        }
        else if (d.storage == "out")
        {
            if (!d.has_layout)
            {
                const int loc = next_fs_out_loc++;
                fs_edits.push_back({stmt.start, stmt.end,
                                    "\nlayout(location = " + std::to_string(loc) + ") " +
                                    d.qualifiers + "out " + formatDeclBody(d) + ";"});
            }
        }
        else if (d.storage == "uniform")
        {
            if (isSamplerType(d.type))
            {
                const int slot = assignSamplerSlot(d.name);
                MetalUniformBinding& u = findOrAddUniform(d);
                u.sampler_slot = slot;
                u.sampler_in_fs = true;
                fs_samplers.push_back(d);
                fs_edits.push_back({stmt.start, stmt.end,
                                    "\nlayout(set = 0, binding = " + std::to_string(slot) + ") " +
                                    "uniform " + formatDeclBody(d) + ";"});
            }
            else if (!d.has_layout)
            {
                if (!isPredefinedMatrix(d.name))
                    findOrAddUniform(d);
                fs_uniforms.push_back(d);
                fs_edits.push_back({stmt.start, stmt.end, ""});
            }
        }
    }

    applyEdits(vs_code, vs_edits);
    applyEdits(fs_code, fs_edits);

    // Deduplicate VS/FS UBO member lists by name
    auto dedupByName = [](std::vector<ParsedDecl>& list) {
        std::vector<ParsedDecl> result;
        for (const auto& d : list)
        {
            bool exists = false;
            for (const auto& r : result)
            {
                if (r.name == d.name)
                {
                    exists = true;
                    break;
                }
            }
            if (!exists)
                result.push_back(d);
        }
        list.swap(result);
    };
    dedupByName(vs_uniforms);
    dedupByName(fs_uniforms);

    // Always inject _rox_VSUniforms with _rox_flip_y so FBO vs swapchain rendering shares one pipeline
    const bool has_gl_position = containsIdentifier(vs_code, "gl_Position");
    const bool has_point_size = containsIdentifier(vs_code, "gl_PointSize");
    {
        std::ostringstream ubo;
        ubo << "layout(std140, set = 0, binding = " << kVsUboBinding << ") uniform _rox_VSUniforms {\n";
        ubo << "    float _rox_flip_y;\n";
        for (const auto& d : vs_uniforms)
            ubo << "    " << formatDeclBody(d) << ";\n";
        ubo << "};\n";
        insertAfterVersion(vs_code, ubo.str());
    }

    if (!fs_uniforms.empty())
    {
        std::ostringstream ubo;
        ubo << "layout(std140, set = 0, binding = " << kFsUboBinding << ") uniform _rox_FSUniforms {\n";
        for (const auto& d : fs_uniforms)
            ubo << "    " << formatDeclBody(d) << ";\n";
        ubo << "};\n";
        insertAfterVersion(fs_code, ubo.str());
    }

    if (!wrapVertexMain(vs_code, has_gl_position, !has_point_size))
    {
        out.error = "Vertex shader is missing a top-level main() function";
        return false;
    }

    std::sort(out.vertex_attributes.begin(), out.vertex_attributes.end());

    // Step 3: Compile & link GLSL 450 -> SPIR-V
    std::vector<uint32_t> vs_spv;
    std::vector<uint32_t> fs_spv;
    if (!compilePairToSpv(vs_code, fs_code, vs_spv, fs_spv, out.error))
        return false;

    // Step 4: Transpile SPIR-V -> MSL 2.1 + reflect exact offsets/strides
    try
    {
        spirv_cross::CompilerMSL vs_compiler(vs_spv);
        spirv_cross::CompilerMSL fs_compiler(fs_spv);

        spirv_cross::CompilerGLSL::Options common_opts;
        common_opts.vertex.fixup_clipspace = true; // OpenGL NDC Z [-1,1] -> Metal [0,1]
        common_opts.vertex.flip_vert_y = false;    // Dynamic _rox_flip_y handles FBO vs swapchain

        spirv_cross::CompilerMSL::Options msl_opts;
        msl_opts.set_msl_version(2, 1);
        msl_opts.platform = spirv_cross::CompilerMSL::Options::macOS;
        msl_opts.enable_point_size_builtin = true;

        vs_compiler.set_common_options(common_opts);
        vs_compiler.set_msl_options(msl_opts);
        fs_compiler.set_common_options(common_opts);
        fs_compiler.set_msl_options(msl_opts);

        // Bind VS UBO -> MSL buffer(1) (buffer(0) is vertex data, buffer(30) is fallback attrib)
        {
            spirv_cross::MSLResourceBinding rb;
            rb.stage = spv::ExecutionModelVertex;
            rb.desc_set = 0;
            rb.binding = kVsUboBinding;
            rb.msl_buffer = 1;
            vs_compiler.add_msl_resource_binding(rb);
        }

        // Bind FS UBO -> MSL buffer(0)
        {
            spirv_cross::MSLResourceBinding rb;
            rb.stage = spv::ExecutionModelFragment;
            rb.desc_set = 0;
            rb.binding = kFsUboBinding;
            rb.msl_buffer = 0;
            fs_compiler.add_msl_resource_binding(rb);
        }

        // Bind samplers sequentially to matching texture/sampler indices
        for (const auto& kv : sampler_slots)
        {
            spirv_cross::MSLResourceBinding rb_vs;
            rb_vs.stage = spv::ExecutionModelVertex;
            rb_vs.desc_set = 0;
            rb_vs.binding = static_cast<uint32_t>(kv.second);
            rb_vs.msl_texture = static_cast<uint32_t>(kv.second);
            rb_vs.msl_sampler = static_cast<uint32_t>(kv.second);
            vs_compiler.add_msl_resource_binding(rb_vs);

            spirv_cross::MSLResourceBinding rb_fs;
            rb_fs.stage = spv::ExecutionModelFragment;
            rb_fs.desc_set = 0;
            rb_fs.binding = static_cast<uint32_t>(kv.second);
            rb_fs.msl_texture = static_cast<uint32_t>(kv.second);
            rb_fs.msl_sampler = static_cast<uint32_t>(kv.second);
            fs_compiler.add_msl_resource_binding(rb_fs);
        }

        out.vertex_msl = vs_compiler.compile();
        out.fragment_msl = fs_compiler.compile();

        // Entry points (must use cleansed MSL names, e.g. "main" -> "main0")
        const auto vs_entries = vs_compiler.get_entry_points_and_stages();
        if (!vs_entries.empty())
            out.vertex_entry = vs_compiler.get_cleansed_entry_point_name(vs_entries[0].name, spv::ExecutionModelVertex);
        const auto fs_entries = fs_compiler.get_entry_points_and_stages();
        if (!fs_entries.empty())
            out.fragment_entry = fs_compiler.get_cleansed_entry_point_name(fs_entries[0].name, spv::ExecutionModelFragment);

        // Reflect UBO sizes & offsets
        std::map<std::string, ReflectedMember> vs_members;
        std::map<std::string, ReflectedMember> fs_members;

        const auto vs_resources = vs_compiler.get_shader_resources();
        const auto fs_resources = fs_compiler.get_shader_resources();

        reflectUboMembers(vs_compiler, vs_resources.uniform_buffers, kVsUboBinding, out.vs_ubo_size, vs_members);
        reflectUboMembers(fs_compiler, fs_resources.uniform_buffers, kFsUboBinding, out.fs_ubo_size, fs_members);

        // Reflect internal VS members
        auto it_flip = vs_members.find("_rox_flip_y");
        if (it_flip != vs_members.end())
            out.vs_flip_y_offset = it_flip->second.offset;
        auto it_mvp = vs_members.find("_rox_ModelViewProjectionMatrix");
        if (it_mvp != vs_members.end())
            out.mat_mvp_offset = it_mvp->second.offset;
        auto it_mv = vs_members.find("_rox_ModelViewMatrix");
        if (it_mv != vs_members.end())
            out.mat_mv_offset = it_mv->second.offset;
        auto it_p = vs_members.find("_rox_ProjectionMatrix");
        if (it_p != vs_members.end())
            out.mat_p_offset = it_p->second.offset;

        // Attach reflected offsets & strides to declared user uniforms
        for (auto& u : declared_uniforms)
        {
            auto vit = vs_members.find(u.name);
            if (vit != vs_members.end())
            {
                u.vs_byte_offset = vit->second.offset;
                u.vs_array_stride = vit->second.array_stride;
                u.vs_matrix_stride = vit->second.matrix_stride;
            }
            auto fit = fs_members.find(u.name);
            if (fit != fs_members.end())
            {
                u.fs_byte_offset = fit->second.offset;
                u.fs_array_stride = fit->second.array_stride;
                u.fs_matrix_stride = fit->second.matrix_stride;
            }
        }

        out.uniforms = std::move(declared_uniforms);
        out.success = true;
        return true;
    }
    catch (const std::exception& e)
    {
        out.error = std::string("SPIRV-Cross MSL compilation failed: ") + e.what();
        return false;
    }
}

} // namespace RoxRender
