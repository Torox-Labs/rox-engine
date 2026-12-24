// Updated By the ROX_ENGINE
// Copyright (C) 2024 Torox Project
// Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
//
// This file was modified by the Torox Project.
//
// This file incorporates code from the nya-engine project, which is licensed under the MIT License.
// See the LICENSE-MIT file in the root directory for more information.
//
// This file is also part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License (for non-commercial and commercial use under specific conditions)
// 2. Commercial License (for use on proprietary platforms)
// See the LICENSE file in the root directory for the full Rox-engine license terms.

#include "RoxMaterial.h"
#include "RoxResourcePathHelper.h"
#include "RoxFormats/RoxTextParser.h"
#include "RoxFormats/RoxStringConvert.h"
#include "RoxMemory/RoxInvalidObject.h"
#include <list>
#include <cstring>

#ifdef _WIN32
    #include <windows.h>
#else
    #include <sys/time.h>
#endif

namespace RoxScene
{

const char* RoxMaterial::default_pass = "default";
const char* RoxMaterialInternal::default_pass = RoxMaterial::default_pass;

namespace
{
    bool enable_highlight_missing_texture = true;

    std::vector<std::pair<std::string, RoxTextureProxy> > global_textures_replace;

    bool isShaderSamplerCube(const RoxShader& sh, unsigned int layer)
    {
        if (!sh.internal().getSharedData().isValid())
            return false;

        const RoxRender::RoxShader& rsh = sh.internal().getSharedData()->shdr;
        for (int i = 0; i < rsh.getUniformsCount(); ++i)
        {
            if (rsh.getUniformType(i) != RoxRender::RoxShader::UNIFORM_SAMPLER_CUBE)
                continue;

            if (rsh.getSamplerLayer(rsh.getUniformName(i)) == (int)layer)
                return true;
        }

        return false;
    }

    unsigned long getTime()
    {
#ifdef _WIN32
        static LARGE_INTEGER freq;
        static bool initialised = false;
        if (!initialised)
        {
            QueryPerformanceFrequency(&freq);
            initialised = true;
        }

        LARGE_INTEGER time;
        QueryPerformanceCounter(&time);

        return (unsigned long)(time.QuadPart * 1000 / freq.QuadPart);
#else
        timeval tim;
        gettimeofday(&tim, 0);
        unsigned long sec = (unsigned long)tim.tv_sec;
        return (sec * 1000 + (tim.tv_usec / 1000));
#endif
    }

    RoxTexture missingTexture(bool cube)
    {
        if (!enable_highlight_missing_texture)
        {
            static RoxTexture invalid;
            return invalid;
        }

        static RoxTexture missing_red;
        static RoxTexture missing_white;

        static RoxTexture missing_cube_red;
        static RoxTexture missing_cube_white;

        static bool initialised = false;
        if (!initialised)
        {
            const unsigned char red_data[4] = { 255, 0, 0, 255 };
            const unsigned char white_data[4] = { 255, 255, 255, 255 };

            SharedTexture red_res;
            red_res.tex.buildTexture(red_data, 1, 1, RoxRender::RoxTexture::COLOR_RGBA);
            missing_red.create(red_res);

            SharedTexture white_res;
            white_res.tex.buildTexture(white_data, 1, 1, RoxRender::RoxTexture::COLOR_RGBA);
            missing_white.create(white_res);

            const void* cube_red_data[6] = { red_data, red_data, red_data, red_data, red_data, red_data };
            const void* cube_white_data[6] = { white_data, white_data, white_data, white_data, white_data, white_data };

            SharedTexture cube_red_res;
            cube_red_res.tex.buildCubemap(cube_red_data, 1, 1, RoxRender::RoxTexture::COLOR_RGBA);
            missing_cube_red.create(cube_red_res);

            SharedTexture cube_white_res;
            cube_white_res.tex.buildCubemap(cube_white_data, 1, 1, RoxRender::RoxTexture::COLOR_RGBA);
            missing_cube_white.create(cube_white_res);

            initialised = true;
        }

        if ((getTime() / 200) % 2 > 0)
            return cube ? missing_cube_white : missing_white;

        return cube ? missing_cube_red : missing_red;
    }
}

void RoxMaterial::ParamArray::set(int idx, float f0, float f1, float f2, float f3)
{
    if (idx >= 0 && idx < (int)m_params.size())
        m_params[idx].set(f0, f1, f2, f3);
}

void RoxMaterial::ParamArray::set(int idx, const RoxMath::Vector3& v, float w)
{
    if (idx >= 0 && idx < (int)m_params.size())
        m_params[idx].set(v, w);
}

const RoxMaterial::Param& RoxMaterial::ParamArray::get(int idx) const
{
    if (idx < 0 || idx >= (int)m_params.size())
        return RoxMemory::invalidObject<Param>();

    return m_params[idx];
}

RoxMaterial::Param& RoxMaterial::ParamArray::get(int idx)
{
    if (idx < 0 || idx >= (int)m_params.size())
        return RoxMemory::invalidObject<Param>();

    return m_params[idx];
}

void RoxMaterialInternal::ParamHolder::applyToShader(const RoxShader& shader, int uniform_idx) const
{
    if (p.isValid())
        shader.internal().setUniformValue(uniform_idx, p->x, p->y, p->z, p->w);
    else if (a.isValid() && a->getCount() > 0)
        shader.internal().setUniform4Array(uniform_idx, a->getBuf(), a->getCount());
    else
        shader.internal().setUniformValue(uniform_idx, 0, 0, 0, 0);
}

void RoxMaterialInternal::skeletonChanged(const RoxRender::RoxSkeleton* skeleton) const
{
    for (int i = 0; i < (int)m_passes.size(); ++i)
        m_passes[i].m_shader.internal().skeletonChanged(skeleton);
}

bool RoxMaterial::loadText(SharedMaterial& res, ResourceData& data, const char* name)
{
    RoxFormats::RTextParser parser;
    parser.loadFromData((const char*)data.getData(), data.getSize());
    for (int section_idx = 0; section_idx < parser.getSectionsCount(); ++section_idx)
    {
        const char* section_type = parser.getSectionType(section_idx);
        if (std::strcmp(section_type, "@pass") == 0)
        {
            int pass_idx = res.addPass(parser.getSectionName(section_idx));
            Pass& p = res.getPass(pass_idx);

            for (int subsection_idx = 0; subsection_idx < parser.getSubsectionsCount(section_idx); ++subsection_idx)
            {
                const char* subsection_type = parser.getSubsectionType(section_idx, subsection_idx);
                const char* subsection_value = parser.getSubsectionValue(section_idx, subsection_idx);
                if (!subsection_type || !subsection_value)
                    continue;

                if (std::strcmp(subsection_type, "shader") == 0)
                {
                    const std::string resolved_shader = detail::resolveRelativeResourcePath(
                        name, subsection_value, RoxShaderInternal::getResourcesPrefix());
                    if (resolved_shader.empty() || !p.m_shader.load(resolved_shader.c_str()))
                    {
                        log() << "can't load shader '" << subsection_value
                              << "' (resolved '" << resolved_shader
                              << "') when loading material '" << (name ? name : "") << "'\n";
                        return false;
                    }
                    continue;
                }

                if (std::strcmp(subsection_type, "blend") == 0)
                {
                    RoxRender::State& s = p.getState();
                    s.blend = RoxFormats::blendModeFromString(subsection_value, s.blend_src, s.blend_dst);
                    continue;
                }

                if (std::strcmp(subsection_type, "zwrite") == 0)
                {
                    p.getState().zwrite = parser.getSubsectionValueBool(section_idx, subsection_idx);
                    continue;
                }

                if (std::strcmp(subsection_type, "cull") == 0)
                {
                    RoxRender::State& s = p.getState();
                    s.cull_face = RoxFormats::cullFaceFromString(subsection_value, s.cull_order);
                    continue;
                }

                if (std::strcmp(subsection_type, "depth_test") == 0)
                {
                    p.getState().depth_test = parser.getSubsectionValueBool(section_idx, subsection_idx);
                    continue;
                }

                p.setPassParam(subsection_type, Param(RoxFormats::vec4FromString(subsection_value)));
            }
        }
        else if (std::strcmp(section_type, "@texture") == 0)
        {
            const std::string resolved_tex = detail::resolveRelativeResourcePath(
                name, parser.getSectionValue(section_idx), RoxTextureInternal::getResourcesPrefix());
            RoxTextureProxy tex;
            tex.create();
            if (!resolved_tex.empty() && tex->load(resolved_tex.c_str()))
            {
                const int texture_idx = res.getTextureIdx(parser.getSectionName(section_idx));
                if (texture_idx < 0)
                {
                    RoxMaterialInternal::MaterialTexture mat;
                    mat.semantics = parser.getSectionName(section_idx);
                    mat.proxy = tex;
                    res.m_textures.push_back(mat);
                }
                else
                    res.m_textures[texture_idx].proxy = tex;
            }
            else
                log() << "can't load texture when loading material '" << (name ? name : "") << "'\n";
        }
        else if (std::strcmp(section_type, "@param") == 0)
        {
            RoxMaterialInternal::ParamHolder ph;
            ph.name = parser.getSectionName(section_idx);
            ph.p = ParamProxy(RoxMaterialInternal::Param(parser.getSectionValueVec4(section_idx)));

            const int param_idx = res.getParamIdx(parser.getSectionName(section_idx));
            if (param_idx >= 0)
                res.m_params[param_idx] = ph;
            else
                res.m_params.push_back(ph);
        }
        else
            log() << "unknown section when loading material '" << name << "'\n";
    }

    res.m_should_rebuild_passes_maps = true;
    return true;
}

void RoxMaterialInternal::set(const char* pass_name) const
{
    if (!pass_name)
        return;

    if (m_last_set_pass_idx >= 0)
        unset();

    m_last_set_pass_idx = getPassIdx(pass_name);
    if (m_last_set_pass_idx < 0)
        return;

    updatePassesMaps();
    const Pass& p = m_passes[m_last_set_pass_idx];

    p.m_shader.internal().set();
    for (int uniform_idx = 0; uniform_idx < (int)p.m_uniforms_idxs_map.size(); ++uniform_idx)
    {
        const int param_idx = p.m_uniforms_idxs_map[uniform_idx];
        if (param_idx >= 0 && param_idx < (int)m_params.size())
            m_params[param_idx].applyToShader(p.m_shader, uniform_idx);
    }

    for (int i = 0; i < (int)p.m_pass_params.size(); ++i)
    {
        const Pass::PassParam& pp = p.m_pass_params[i];
        p.m_shader.internal().setUniformValue(pp.uniform_idx, pp.p.x, pp.p.y, pp.p.z, pp.p.w);
    }

    RoxRender::setState(p.m_render_state);

    for (int slot_idx = 0; slot_idx < (int)p.m_textures_slots_map.size(); ++slot_idx)
    {
        int texture_idx = p.m_textures_slots_map[slot_idx];
        if (texture_idx < 0 || texture_idx >= (int)m_textures.size())
            continue;

        if (m_textures[texture_idx].proxy.isValid())
        {
            if (!m_textures[texture_idx].proxy->internal().set(slot_idx))
            {
                RoxLogger::warning() << "invalid texture for semantics '" << p.m_shader.internal().getTextureSemantics(slot_idx) << "' in material '" << m_name << "\n";
                missingTexture(isShaderSamplerCube(p.m_shader, slot_idx)).internal().set(slot_idx);
            }
        }
        else
        {
            RoxLogger::warning() << "invalid texture proxy for semantics '" << p.m_shader.internal().getTextureSemantics(slot_idx) << "' in material '" << m_name << "\n";
            missingTexture(isShaderSamplerCube(p.m_shader, slot_idx)).internal().set(slot_idx);
        }
    }

    for (size_t i = 0; i < global_textures_replace.size(); ++i)
    {
        const int slot = p.m_shader.internal().getTextureSlot(global_textures_replace[i].first.c_str());
        if (slot < 0)
            continue;

        if (!global_textures_replace[i].second.isValid())
            continue;

        global_textures_replace[i].second->internal().set(slot);
    }
}

void RoxMaterialInternal::unset() const
{
    if (m_last_set_pass_idx < 0 || m_last_set_pass_idx >= (int)m_passes.size())
    {
        m_last_set_pass_idx = -1;
        return;
    }

    updatePassesMaps();
    const Pass& p = m_passes[m_last_set_pass_idx];
    p.m_shader.internal().unset();

    RoxRender::setState(RoxRender::State());

    for (int slot_idx = 0; slot_idx < (int)p.m_textures_slots_map.size(); ++slot_idx)
    {
        const int texture_idx = (int)p.m_textures_slots_map[slot_idx];
        if (texture_idx >= 0 && texture_idx < (int)m_textures.size() && m_textures[texture_idx].proxy.isValid())
            m_textures[texture_idx].proxy->internal().unset();
        if (texture_idx >= 0)
            RoxRender::RoxTexture::unbind(static_cast<unsigned int>(slot_idx));
    }

    for (size_t i = 0; i < global_textures_replace.size(); ++i)
    {
        const int slot = p.m_shader.internal().getTextureSlot(global_textures_replace[i].first.c_str());
        if (slot < 0)
            continue;

        RoxRender::RoxTexture::unbind(static_cast<unsigned int>(slot));
    }

    m_last_set_pass_idx = -1;
}

int RoxMaterialInternal::getParamIdx(const char* name) const
{
    if (!name)
        return -1;

    updatePassesMaps();
    for (int i = 0; i < (int)m_params.size(); ++i)
    {
        if (m_params[i].name == name)
            return i;
    }

    return -1;
}

int RoxMaterialInternal::getTextureIdx(const char* semantics) const
{
    if (!semantics)
        return -1;

    for (int i = 0; i < (int)m_textures.size(); ++i)
    {
        if (m_textures[i].semantics == semantics)
            return i;
    }

    return -1;
}

RoxMaterialInternal::Pass& RoxMaterialInternal::Pass::operator=(const Pass& p)
{
    m_name = p.m_name;
    m_render_state = p.m_render_state;
    m_shader = p.m_shader;
    m_pass_params = p.m_pass_params;
    m_shader_changed = true;
    m_uniforms_idxs_map.clear();
    m_textures_slots_map.clear();
    return *this;
}

void RoxMaterialInternal::Pass::setShader(const RoxShader& shader)
{
    m_shader = shader;
    m_shader_changed = true;
    m_uniforms_idxs_map.clear();
    m_textures_slots_map.clear();
    updatePassParams();
}

void RoxMaterialInternal::Pass::setPassParam(const char* name, const Param& value)
{
    if (!name)
        return;

    for (int i = 0; i < (int)m_pass_params.size(); ++i)
    {
        if (m_pass_params[i].name == name)
        {
            m_pass_params[i].p = value;
            updatePassParams();
            return;
        }
    }

    m_pass_params.resize(m_pass_params.size() + 1);
    m_pass_params.back().name = name;
    m_pass_params.back().p = value;

    updatePassParams();
}

void RoxMaterialInternal::Pass::updatePassParams()
{
    for (int i = 0; i < (int)m_pass_params.size(); ++i)
    {
        PassParam& pp = m_pass_params[i];
        pp.uniform_idx = -1;

        for (int uniform_idx = 0; uniform_idx < m_shader.internal().getUniformsCount(); ++uniform_idx)
        {
            const std::string& name = m_shader.internal().getUniform(uniform_idx).name;
            if (pp.name == name)
            {
                pp.uniform_idx = uniform_idx;
                break;
            }
        }
    }
}

void RoxMaterialInternal::Pass::updateMaps(const RoxMaterialInternal& m) const
{
    m_uniforms_idxs_map.resize(m_shader.internal().getUniformsCount());
    std::fill(m_uniforms_idxs_map.begin(), m_uniforms_idxs_map.end(), -1);
    for (int uniform_idx = 0; uniform_idx < m_shader.internal().getUniformsCount(); ++uniform_idx)
    {
        const std::string& name = m_shader.internal().getUniform(uniform_idx).name;
        int param_idx = -1;
        for (int i = 0; i < (int)m.m_params.size(); ++i)
        {
            if (m.m_params[i].name == name)
            {
                param_idx = i;
                break;
            }
        }

        if (param_idx >= 0)
            m_uniforms_idxs_map[uniform_idx] = param_idx;
    }

    m_textures_slots_map.resize(m_shader.internal().getTextureSlotsCount());
    std::fill(m_textures_slots_map.begin(), m_textures_slots_map.end(), -1);
    for (int slot_idx = 0; slot_idx < m_shader.internal().getTextureSlotsCount(); ++slot_idx)
    {
        const char* semantics = m_shader.internal().getTextureSemantics(slot_idx);
        if (!semantics || !semantics[0])
            continue;

        const int texture_idx = m.getTextureIdx(semantics);
        if (texture_idx >= 0)
            m_textures_slots_map[slot_idx] = texture_idx;
    }
}

int RoxMaterialInternal::addPass(const char* pass_name)
{
    if (!pass_name)
        return -1;

    updatePassesMaps();

    for (std::vector<Pass>::iterator iter = m_passes.begin(); iter != m_passes.end(); ++iter)
    {
        if (iter->m_name == pass_name)
            return (int)(iter - m_passes.begin());
    }

    m_passes.push_back(Pass());
    m_passes.back().m_name.assign(pass_name);
    return (int)m_passes.size() - 1;
}

int RoxMaterialInternal::getPassIdx(const char* pass_name) const
{
    if (!pass_name)
        return -1;

    for (int i = 0; i < (int)m_passes.size(); ++i)
        if (m_passes[i].m_name == pass_name)
            return i;

    return -1;
}

RoxMaterialInternal::Pass& RoxMaterialInternal::getPass(int idx)
{
    if (idx < 0 || idx >= (int)m_passes.size())
        return RoxMemory::invalidObject<Pass>();

    return m_passes[idx];
}

const RoxMaterialInternal::Pass& RoxMaterialInternal::getPass(int idx) const
{
    if (idx < 0 || idx >= (int)m_passes.size())
        return RoxMemory::invalidObject<Pass>();

    return m_passes[idx];
}

void RoxMaterialInternal::removePass(const char* pass_name)
{
    const int idx = getPassIdx(pass_name);
    if (idx < 0)
        return;

    if (m_last_set_pass_idx == idx)
        m_last_set_pass_idx = -1;
    else if (m_last_set_pass_idx > idx)
        --m_last_set_pass_idx;

    m_passes.erase(m_passes.begin() + idx);
    m_should_rebuild_passes_maps = true;
}

void RoxMaterialInternal::updatePassesMaps() const
{
    if (!m_should_rebuild_passes_maps)
    {
        for (std::vector<Pass>::const_iterator it = m_passes.begin(); it != m_passes.end(); ++it)
        {
            if (it->m_shader_changed)
            {
                m_should_rebuild_passes_maps = true;
                break;
            }
        }
    }

    if (!m_should_rebuild_passes_maps)
        return;

    if (m_passes.empty())
        return;

    std::list<std::pair<std::string, RoxMath::Vector4> > parameters_to_add;
    std::list<std::pair<std::string, int> > param_arrays_to_add;
    for (int pass_idx = 0; pass_idx < (int)m_passes.size(); ++pass_idx)
    {
        const RoxShader& sh = m_passes[pass_idx].m_shader;
        for (int uniform_idx = 0; uniform_idx < sh.internal().getUniformsCount(); ++uniform_idx)
        {
            const std::string name = sh.internal().getUniform(uniform_idx).name;
            int param_idx = -1;
            for (int i = 0; i < (int)m_params.size(); ++i)
            {
                if (m_params[i].name == name)
                {
                    param_idx = i;
                    break;
                }
            }

            if (param_idx >= 0)
                continue;

            const int count = sh.internal().getUniformArraySize(uniform_idx);
            if (count > 1)
                param_arrays_to_add.push_back(std::make_pair(name, count));
            else
                parameters_to_add.push_back(std::make_pair(name, sh.internal().getUniform(uniform_idx).default_value));
        }
    }

    for (std::list<std::pair<std::string, RoxMath::Vector4> >::iterator iter = parameters_to_add.begin();
         iter != parameters_to_add.end(); ++iter)
    {
        m_params.push_back(ParamHolder());
        m_params.back().name = iter->first;
        m_params.back().p.create(iter->second);
    }

    for (std::list<std::pair<std::string, int> >::iterator iter = param_arrays_to_add.begin();
         iter != param_arrays_to_add.end(); ++iter)
    {
        m_params.push_back(ParamHolder());
        m_params.back().name = iter->first;
        m_params.back().a.create();
        m_params.back().a->setCount(iter->second);
    }

    std::map<std::string, bool> tex_semantics;

    for (std::vector<Pass>::const_iterator iter = m_passes.begin(); iter != m_passes.end(); ++iter)
    {
        const RoxShaderInternal& s = iter->getShader().internal();
        for (int i = 0; i < s.getTextureSlotsCount(); ++i)
        {
            const char* semantics = s.getTextureSemantics(i);
            if (!semantics || !semantics[0])
                continue;

            tex_semantics[semantics] = true;
        }
    }

    for (std::map<std::string, bool>::const_iterator iter = tex_semantics.begin(); iter != tex_semantics.end(); ++iter)
    {
        if (getTextureIdx(iter->first.c_str()) < 0)
        {
            m_textures.push_back(MaterialTexture());
            m_textures.back().semantics.assign(iter->first.c_str());
        }
    }

    for (std::vector<Pass>::const_iterator iter = m_passes.begin(); iter != m_passes.end(); ++iter)
        iter->updateMaps(*this);

    for (std::vector<Pass>::const_iterator it = m_passes.begin(); it != m_passes.end(); ++it)
        it->m_shader_changed = false;

    m_should_rebuild_passes_maps = false;
}

bool RoxMaterialInternal::release()
{
    m_passes.clear();
    m_textures.clear();
    m_params.clear();
    m_name.clear();
    m_should_rebuild_passes_maps = false;
    m_last_set_pass_idx = -1;

    return true;
}

bool RoxMaterial::load(const char* name)
{
    RoxMaterialInternal::defaultLoadFunction(loadText);

    if (!m_internal.load(name))
        return false;

    if (!internal().m_shared.isValid())
        return false;

    m_internal.m_last_set_pass_idx = -1;
    m_internal.m_should_rebuild_passes_maps = true;

    m_internal.m_name = m_internal.m_shared->m_name;
    m_internal.m_passes = m_internal.m_shared->m_passes;
    m_internal.m_params = m_internal.m_shared->m_params;
    m_internal.m_textures = m_internal.m_shared->m_textures;

    return true;
}

void RoxMaterial::setTexture(int idx, const RoxTexture& tex)
{
    setTexture(idx, RoxTextureProxy(tex));
}

void RoxMaterial::setTexture(int idx, const RoxTextureProxy& proxy)
{
    if (idx < 0 || idx >= (int)m_internal.m_textures.size())
        return;

    m_internal.m_textures[idx].proxy = proxy;
}

void RoxMaterial::setTexture(const char* semantics, const RoxTexture& tex)
{
    setTexture(semantics, RoxTextureProxy(tex));
}

void RoxMaterial::setTexture(const char* semantics, const RoxTextureProxy& proxy)
{
    if (!semantics || !semantics[0])
        return;

    int texture_idx = m_internal.getTextureIdx(semantics);
    if (texture_idx < 0)
    {
        m_internal.m_textures.push_back(RoxMaterialInternal::MaterialTexture());
        m_internal.m_textures.back().semantics.assign(semantics);
        m_internal.m_textures.back().proxy = proxy;
        m_internal.m_should_rebuild_passes_maps = true;
    }
    else
        m_internal.m_textures[texture_idx].proxy = proxy;
}

int RoxMaterial::getTexturesCount() const
{
    m_internal.updatePassesMaps();
    return (int)internal().m_textures.size();
}

const char* RoxMaterial::getTextureSemantics(int idx) const
{
    m_internal.updatePassesMaps();
    if (idx < 0 || idx >= (int)internal().m_textures.size())
        return 0;

    return internal().m_textures[idx].semantics.c_str();
}

int RoxMaterial::getTextureIdx(const char* semantics) const
{
    m_internal.updatePassesMaps();
    return m_internal.getTextureIdx(semantics);
}

const RoxTextureProxy& RoxMaterial::getTexture(int idx) const
{
    if (idx < 0 || idx >= (int)internal().m_textures.size())
        return RoxMemory::invalidObject<RoxTextureProxy>();

    return internal().m_textures[idx].proxy;
}

const RoxTextureProxy& RoxMaterial::getTexture(const char* semantics) const
{
    return getTexture(getTextureIdx(semantics));
}

const char* RoxMaterial::getParamName(int idx) const
{
    if (idx < 0 || idx >= (int)internal().m_params.size())
        return 0;

    return m_internal.m_params[idx].name.c_str();
}

void RoxMaterial::setParam(int idx, float f0, float f1, float f2, float f3)
{
    setParam(idx, Param(f0, f1, f2, f3));
}

void RoxMaterial::setParam(int idx, const RoxMath::Vector3& v, float w)
{
    setParam(idx, Param(v, w));
}

void RoxMaterial::setParam(int idx, const Param& p)
{
    setParam(idx, ParamProxy(p));
}

void RoxMaterial::setParam(int idx, const ParamProxy& p)
{
    if (idx < 0 || idx >= (int)internal().m_params.size())
        return;

    m_internal.m_params[idx].p = p;
    m_internal.m_params[idx].a.free();
}

void RoxMaterial::setParamArray(int idx, const ParamArray& a)
{
    setParamArray(idx, ParamArrayProxy(a));
}

void RoxMaterial::setParamArray(int idx, const ParamArrayProxy& p)
{
    if (idx < 0 || idx >= (int)internal().m_params.size())
        return;

    m_internal.m_params[idx].p.free();
    m_internal.m_params[idx].a = p;
}

void RoxMaterial::setParam(const char* name, float f0, float f1, float f2, float f3)
{
    setParam(name, ParamProxy(RoxMath::Vector4(f0, f1, f2, f3)));
}

void RoxMaterial::setParam(const char* name, const RoxMath::Vector3& v, float w)
{
    setParam(name, ParamProxy(RoxMath::Vector4(v, w)));
}

void RoxMaterial::setParam(const char* name, const Param& p)
{
    setParam(name, ParamProxy(p));
}

void RoxMaterial::setParam(const char* name, const ParamProxy& p)
{
    int idx = getParamIdx(name);
    if (idx < 0)
    {
        if (!name || !name[0])
            return;

        idx = (int)m_internal.m_params.size();
        m_internal.m_params.resize(idx + 1);
        m_internal.m_params[idx].name = name;
        m_internal.m_should_rebuild_passes_maps = true;
    }
    setParam(idx, p);
}

void RoxMaterial::setParamArray(const char* name, const ParamArray& a)
{
    setParamArray(name, ParamArrayProxy(a));
}

void RoxMaterial::setParamArray(const char* name, const ParamArrayProxy& p)
{
    int idx = getParamIdx(name);
    if (idx < 0)
    {
        if (!name || !name[0])
            return;

        idx = (int)m_internal.m_params.size();
        m_internal.m_params.resize(idx + 1);
        m_internal.m_params[idx].name = name;
        m_internal.m_should_rebuild_passes_maps = true;
    }
    setParamArray(idx, p);
}

int RoxMaterial::getParamsCount() const
{
    m_internal.updatePassesMaps();
    return (int)m_internal.m_params.size();
}

const RoxMaterial::ParamProxy& RoxMaterial::getParam(int idx) const
{
    if (idx < 0 || idx >= (int)internal().m_params.size())
        return RoxMemory::invalidObject<ParamProxy>();

    return m_internal.m_params[idx].p;
}

const RoxMaterial::ParamArrayProxy& RoxMaterial::getParamArray(int idx) const
{
    if (idx < 0 || idx >= (int)internal().m_params.size())
        return RoxMemory::invalidObject<ParamArrayProxy>();

    return internal().m_params[idx].a;
}

const RoxMaterial::ParamProxy& RoxMaterial::getParam(const char* name) const
{
    return getParam(getParamIdx(name));
}

const RoxMaterial::ParamArrayProxy& RoxMaterial::getParamArray(const char* name) const
{
    return getParamArray(getParamIdx(name));
}

void RoxMaterial::highlightMissingTextures(bool enable) { enable_highlight_missing_texture = enable; }

void RoxMaterial::globalTextureReplace(const char* semantics, const RoxTextureProxy& tex)
{
    if (!semantics)
        return;

    for (size_t i = 0; i < global_textures_replace.size(); ++i)
    {
        if (global_textures_replace[i].first != semantics)
            continue;

        if (!tex.isValid())
        {
            global_textures_replace.erase(global_textures_replace.begin() + i);
            return;
        }

        global_textures_replace[i].second = tex;
        return;
    }

    if (!tex.isValid())
        return;

    global_textures_replace.push_back(std::make_pair(semantics, tex));
}

}
