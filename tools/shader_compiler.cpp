// Updated By the ROX_ENGINE
// Copyright (C) 2024 Torox Project
// Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
//
// This file was modified by the Torox Project.
//
// This file incorporates code from the nya-engine project, which is licensed under the MIT License.
// See the LICENSE-MIT file in the root directory for the full Rox-engine license terms.

#include <cstdio>
#include <cstring>
#include <string>

#include "RoxLogger/RoxLogger.h"
#include "RoxRender/RoxShader.h"
#include "RoxRender/RoxShaderCodeParser.h"
#include "RoxFormats/RoxTextParser.h"
#include "RoxSystem/RoxShadersCacheprovider.h"
#include "RoxResources/RoxFileResourcesProvider.h"

#ifdef _WIN32
#include <D3Dcompiler.h>
#include <io.h>
#include <fcntl.h>
#pragma comment(lib, "D3DCompiler.lib")
#pragma warning(disable: 4996)
#endif

const char* help =
    "Usage: shader_compiler <mode>\n"
    "accepts shader code from stdin\n"
    "stderr output begins with Error: if something goes wrong\n"
    "outputs converted/compiled shader to stdout\n"
    "modes:\n"
    "  glsl2hlsl  - converts Rox GLSL shader to HLSL\n"
    "  glsl2glsl3 - converts Rox GLSL shader to GLSL 330 core\n"
    "  glsl2metal - converts Rox GLSL shader to Metal Shading Language\n"
#ifdef _WIN32
    "  hlsl       - compiles HLSL shader to DXBC bytecode\n"
    "  hlsl2asm   - compiles HLSL shader and returns text assembly\n"
    "or use: shader_compiler gencache <src_dir> <dst_dir>\n"
#endif
    "\n";

bool loadRoxShader(const char* name, std::string& code_vs, std::string& code_ps)
{
    RoxResources::IRoxResourceData* rdata = RoxResources::getResourcesProvider().access(name);
    if (!rdata)
        return false;

    std::string shader_text;
    shader_text.resize(rdata->getSize());
    if (!shader_text.empty())
        rdata->readAll(&shader_text[0]);
    rdata->release();

    RoxFormats::RTextParser parser;
    parser.loadFromData(shader_text.c_str(), shader_text.size());
    for (int section_idx = 0; section_idx < parser.getSectionsCount(); ++section_idx)
    {
        if (parser.isSectionType(section_idx, "include"))
        {
            const char* file = parser.getSectionName(section_idx);
            if (!file || !file[0])
            {
                RoxLogger::log() << "unable to load shader include in shader " << name << ": invalid filename\n";
                return false;
            }

            std::string path(name);
            size_t p = path.rfind('/');
            if (p == std::string::npos)
                p = path.rfind('\\');

            if (p == std::string::npos)
                path.clear();
            else
                path.resize(p + 1);

            path.append(file);

            if (!loadRoxShader(path.c_str(), code_vs, code_ps))
                return false;
        }
        else if (parser.isSectionType(section_idx, "all"))
        {
            const char* text = parser.getSectionValue(section_idx);
            if (text)
            {
                code_vs.append(text);
                code_ps.append(text);
            }
        }
        else if (parser.isSectionType(section_idx, "vertex"))
        {
            const char* text = parser.getSectionValue(section_idx);
            if (text)
                code_vs.append(text);
        }
        else if (parser.isSectionType(section_idx, "fragment"))
        {
            const char* text = parser.getSectionValue(section_idx);
            if (text)
                code_ps.append(text);
        }
    }

    return true;
}

#ifdef _WIN32
ID3D10Blob* compileHlsl(const char* code)
{
    const bool is_ps = std::strstr(code, "SV_TARGET") != nullptr;
    const char* profile = is_ps ? "ps_4_0_level_9_3" : "vs_4_0_level_9_3";
    ID3D10Blob* compiled = nullptr;
    ID3D10Blob* error = nullptr;
    D3DCompile(code, std::strlen(code), nullptr, nullptr, nullptr, "main", profile, 0, 0, &compiled, &error);
    if (error)
    {
        std::fprintf(stderr, "Error: can't compile shader with profile %s\n", profile);
        std::string error_text(static_cast<const char*>(error->GetBufferPointer()), error->GetBufferSize());
        std::fprintf(stderr, "%s\n", error_text.c_str());
        error->Release();
        return nullptr;
    }

    if (!compiled)
        std::fprintf(stderr, "Error: compile error\n");

    return compiled;
}

bool compileHlslCode(const char* code, bool text_asm)
{
    if (!code)
        return false;

    ID3D10Blob* compiled = compileHlsl(code);
    if (!compiled)
        return false;

    if (text_asm)
    {
        ID3D10Blob* asm_blob = nullptr;
        D3DDisassemble(compiled->GetBufferPointer(), compiled->GetBufferSize(),
                       D3D_DISASM_ENABLE_INSTRUCTION_NUMBERING, "", &asm_blob);
        if (!asm_blob)
        {
            compiled->Release();
            return false;
        }

        std::fwrite(asm_blob->GetBufferPointer(), 1, asm_blob->GetBufferSize(), stdout);
        asm_blob->Release();
    }
    else
    {
        std::fwrite(compiled->GetBufferPointer(), 1, compiled->GetBufferSize(), stdout);
    }

    compiled->Release();
    return true;
}

bool generateCache(const char* dir_from, const char* dir_to, bool recursive)
{
    if (!dir_from || !dir_to)
        return false;

    RoxSystem::RoxShaderCacheProvider csp;
    csp.setSavePath((std::string(dir_to) + "\\").c_str());

    RoxResources::RoxFileResourcesProvider fp;
    RoxResources::setResourcesProvider(&fp);
    fp.setFolder(dir_from, recursive);

    for (int i = 0; i < fp.getResourcesCount(); ++i)
    {
        const char* name = fp.getResourceName(i);
        if (!RoxResources::checkExtension(name, ".rsh"))
            continue;

        std::string code[2];
        if (!loadRoxShader(name, code[0], code[1]))
            continue;

        const char* st[2] = { "vs", "ps" };
        for (int j = 0; j < 2; ++j)
        {
            RoxRender::RoxShaderCodeParser parser(code[j].c_str(), "_rox_", j == 0 ? "_rox_flip_y_" : "");

            if (!parser.convertToHlsl())
            {
                std::fprintf(stderr, "Error: cannot convert to hlsl %s shader from %s\n", st[j], name);
                continue;
            }

            ID3D10Blob* blob = compileHlsl(parser.getCode());
            if (!blob)
            {
                std::fprintf(stderr, "Error: cannot compile %s shader from %s\n", st[j], name);
                continue;
            }

            RoxRender::RoxCompiledShader cs(blob->GetBufferSize());
            std::memcpy(cs.getData(), blob->GetBufferPointer(), blob->GetBufferSize());
            blob->Release();
            csp.set(code[j].c_str(), cs);
        }
    }

    return true;
}
#endif

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::fprintf(stderr, "Error: no arguments\n");
        std::printf("%s", help);
        return 0;
    }

#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stdin), _O_BINARY);
#endif

    RoxLogger::setLogger(&RoxLogger::noLogger());

#ifdef _WIN32
    if (std::strcmp(argv[1], "gencache") == 0)
    {
        if (argc != 4)
        {
            std::fprintf(stderr, "Error: src and dst dir not specified\n");
            std::printf("Usage: shader_compiler gencache <src_dir> <dst_dir>\n");
            return -1;
        }

        return generateCache(argv[2], argv[3], true) ? 0 : -1;
    }
#endif

    std::string shader_code;
    char buf[512];
    for (size_t size = std::fread(buf, 1, sizeof(buf), stdin); size > 0; size = std::fread(buf, 1, sizeof(buf), stdin))
        shader_code.append(buf, size);

    if (shader_code.empty())
    {
        std::fprintf(stderr, "Error: empty stdin\n");
        std::printf("%s", help);
        return 0;
    }

#ifdef _WIN32
    if (std::strcmp(argv[1], "hlsl") == 0)
        return compileHlslCode(shader_code.c_str(), false) ? 0 : -1;

    if (std::strcmp(argv[1], "hlsl2asm") == 0)
        return compileHlslCode(shader_code.c_str(), true) ? 0 : -1;
#endif

    if (std::strcmp(argv[1], "glsl2hlsl") == 0)
    {
        RoxRender::RoxShaderCodeParser parser(shader_code.c_str(), "_rox_", "_rox_flip_y_");
        if (!parser.convertToHlsl())
        {
            std::fprintf(stderr, "Error: cannot convert to hlsl: %s\n", parser.getError());
            return -1;
        }

        std::printf("%s", parser.getCode());
        return 0;
    }

    if (std::strcmp(argv[1], "glsl2glsl3") == 0)
    {
        RoxRender::RoxShaderCodeParser parser(shader_code.c_str(), "_rox_");
        if (!parser.convertToGlsl3())
        {
            std::fprintf(stderr, "Error: cannot convert to glsl3: %s\n", parser.getError());
            return -1;
        }

        std::printf("%s", parser.getCode());
        return 0;
    }

    if (std::strcmp(argv[1], "glsl2metal") == 0)
    {
        RoxRender::RoxShaderCodeParser parser(shader_code.c_str(), "_rox_");
        if (!parser.convertToMetal())
        {
            std::fprintf(stderr, "Error: cannot convert to metal: %s\n", parser.getError());
            return -1;
        }

        std::printf("%s", parser.getCode());
        return 0;
    }

    std::fprintf(stderr, "Error: invalid compile mode: %s\n", argv[1]);
    return -1;
}
