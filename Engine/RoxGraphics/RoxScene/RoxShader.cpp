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

#include "RoxShader.h"
#include "RoxScene.h"
#include "RoxCamera.h"
#include "RoxMemory/RoxInvalidObject.h"
#include "RoxTransform.h"
#include "RoxRender/RoxRender.h"
#include "RoxRender/RoxScreenQuad.h"
#include "RoxRender/RoxFBO.h"
#include "RoxFormats/RoxTextParser.h"
#include "RoxFormats/RoxMathExprParser.h"
#include "RoxMath/RoxQuaternion.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace RoxScene
{

namespace
{

class SkeletonBlitClass
{
public:
    void init()
    {
        if (isValid())
            return;

        char text[1024];

        std::snprintf(text, sizeof(text), R"(varying float idx;
                     void main(){
                     idx=rox_MultiTexCoord0.x*%d.0;
                     gl_Position=rox_Vertex;})", array_size);

        m_sh3.addProgram(RoxRender::RoxShader::VERTEX, text);
        m_sh4.addProgram(RoxRender::RoxShader::VERTEX, text);

        const char ps[] = R"(uniform vec%d data[%d];
                        varying float idx;
                        void main(){
                        gl_FragColor=vec4(data[int(idx)]%s);})";

        std::snprintf(text, sizeof(text), ps, 3, array_size, ",0.0");
        m_sh3.addProgram(RoxRender::RoxShader::PIXEL, text);

        std::snprintf(text, sizeof(text), ps, 4, array_size, "");
        m_sh4.addProgram(RoxRender::RoxShader::PIXEL, text);

        m_data_uniform = m_sh3.findUniform("data");
        m_quad.init();
    }

    bool isValid() const { return m_quad.isValid(); }

    void blit(RoxRender::RoxTexture& dst, const float* data, int count, int dimension)
    {
        const RoxRender::RoxFBO prev_fbo = RoxRender::RoxFBO::getCurrent();
        m_fbo.setColorTarget(dst);
        m_fbo.bind();
        const RoxRender::Rectangle oldvp = RoxRender::getViewport();
        const RoxRender::Rectangle oldsc = RoxRender::Scissor::get();
        const bool issc = RoxRender::Scissor::isEnabled();
        if (issc)
            RoxRender::Scissor::disable();

        static RoxRender::State s, oldstate;
        oldstate = RoxRender::getState();
        RoxRender::setState(s);

        const RoxRender::RoxShader& sh = dimension == 3 ? m_sh3 : m_sh4;

        for (int offset = 0; offset < count; offset += array_size)
        {
            int size = count - offset;
            if (size > array_size)
                size = array_size;

            if (dimension == 3)
                sh.setUniform3Array(m_data_uniform, data + offset * 3, size);
            else
                sh.setUniform4Array(m_data_uniform, data + offset * 4, size);

            sh.bind();
            RoxRender::setViewport(offset, 0, array_size, 1);
            m_quad.draw();
            sh.unbind();
        }

        RoxRender::setState(oldstate);
        m_fbo.unbind();
        prev_fbo.bind();
        static RoxRender::RoxTexture notex;
        m_fbo.setColorTarget(notex);
        RoxRender::setViewport(oldvp);

        if (issc)
            RoxRender::Scissor::enable(oldsc);
    }

    void release()
    {
        m_sh3.release();
        m_sh4.release();
        m_quad.release();
        m_fbo.release();
    }

private:
    RoxRender::RoxShader m_sh3, m_sh4;
    RoxRender::RoxFBO m_fbo;
    RoxRender::RoxScreenQuad m_quad;
    int m_data_uniform = -1;
    static const int array_size = 17;

} skeleton_blit;

struct ShaderDescription
{
    struct Predefined
    {
        std::string name;
        SharedShader::TransformType transform = SharedShader::NONE;
    };

    Predefined predefines[SharedShader::PREDEFINES_COUNT];

    typedef std::map<std::string, std::string> StringsMap;
    StringsMap samplers;
    StringsMap uniforms;

    std::vector<std::pair<std::string, RoxFormats::RoxMathExprParser> > procedural;

    std::string vertex;
    std::string pixel;
};

SharedShader::TransformType transformFromString(const char* str)
{
    if (!str)
        return SharedShader::NONE;

    if (std::strcmp(str, "local") == 0)
        return SharedShader::LOCAL;

    if (std::strcmp(str, "local_rot") == 0)
        return SharedShader::LOCAL_ROT;

    if (std::strcmp(str, "local_rot_scale") == 0)
        return SharedShader::LOCAL_ROT_SCALE;

    return SharedShader::NONE;
}

}

bool loadRoxShaderInternal(SharedShader& res, ShaderDescription& desc, ResourceData& data, const char* name, bool include)
{
    RoxFormats::RTextParser parser;
    parser.loadFromData((const char*)data.getData(), data.getSize());
    for (int section_idx = 0; section_idx < parser.getSectionsCount(); ++section_idx)
    {
        if (parser.isSectionType(section_idx, "include"))
        {
            const char* file = parser.getSectionName(section_idx);
            if (!file || !file[0])
            {
                log() << "unable to load include in shader " << name << ": invalid filename\n";
                return false;
            }

            std::string path(name ? name : "");
            size_t p = path.rfind("/");
            if (p == std::string::npos)
                p = path.rfind("\\");

            if (p == std::string::npos)
                path.clear();
            else
                path.resize(p + 1);

            path.append(file);

            RoxResources::IRoxResourceData* file_data = RoxResources::getResourcesProvider().access(path.c_str());
            if (!file_data)
            {
                log() << "unable to load include resource in shader " << name << ": unable to access resource " << path.c_str() << "\n";
                return false;
            }

            const size_t data_size = file_data->getSize();
            RoxMemory::RoxTmpBufferRef include_data(data_size);
            file_data->readAll(include_data.getData());
            file_data->release();

            if (!loadRoxShaderInternal(res, desc, include_data, path.c_str(), true))
            {
                log() << "unable to load include in shader " << name << ": unknown format or invalid data in " << path.c_str() << "\n";
                include_data.free();
                return false;
            }

            include_data.free();
        }
        else if (parser.isSectionType(section_idx, "all"))
        {
            const char* text = parser.getSectionValue(section_idx);
            if (text)
            {
                desc.vertex.append(text);
                desc.pixel.append(text);
            }
        }
        else if (parser.isSectionType(section_idx, "sampler"))
        {
            const char* sname = parser.getSectionName(section_idx, 0);
            const char* semantics = parser.getSectionName(section_idx, 1);
            if (!sname || !semantics)
            {
                log() << "unable to load shader " << name << ": invalid sampler syntax\n";
                return false;
            }

            desc.samplers[semantics] = sname;
        }
        else if (parser.isSectionType(section_idx, "vertex"))
        {
            const char* text = parser.getSectionValue(section_idx);
            if (text)
                desc.vertex.append(text);
        }
        else if (parser.isSectionType(section_idx, "fragment"))
        {
            const char* text = parser.getSectionValue(section_idx);
            if (text)
                desc.pixel.append(text);
        }
        else if (parser.isSectionType(section_idx, "predefined"))
        {
            const char* pname = parser.getSectionName(section_idx, 0);
            const char* semantics = parser.getSectionName(section_idx, 1);
            if (!pname || !semantics)
            {
                log() << "unable to load shader " << name << ": invalid predefined syntax\n";
                return false;
            }

            //compatibility crutch
            if (std::strcmp(semantics, "nya camera position") == 0)
                semantics = "nya camera pos";
            else if (std::strcmp(semantics, "nya camera rotation") == 0)
                semantics = "nya camera rot";
            else if (std::strcmp(semantics, "rox camera position") == 0)
                semantics = "rox camera pos";
            else if (std::strcmp(semantics, "rox camera rotation") == 0)
                semantics = "rox camera rot";

            const char* nya_predefined_semantics[] = {
                "nya camera pos", "nya camera rot", "nya camera dir",
                "nya bones pos", "nya bones pos transform", "nya bones rot", "nya bones rot transform",
                "nya bones pos texture", "nya bones pos transform texture", "nya bones rot texture",
                "nya viewport", "nya model pos", "nya model rot", "nya model scale"
            };
            const char* rox_predefined_semantics[] = {
                "rox camera pos", "rox camera rot", "rox camera dir",
                "rox bones pos", "rox bones pos transform", "rox bones rot", "rox bones rot transform",
                "rox bones pos texture", "rox bones pos transform texture", "rox bones rot texture",
                "rox viewport", "rox model pos", "rox model rot", "rox model scale"
            };

            static_assert(sizeof(nya_predefined_semantics) / sizeof(nya_predefined_semantics[0]) == SharedShader::PREDEFINES_COUNT,
                          "predefined semantics count mismatch");
            static_assert(sizeof(rox_predefined_semantics) / sizeof(rox_predefined_semantics[0]) == SharedShader::PREDEFINES_COUNT,
                          "rox predefined semantics count mismatch");

            for (int i = 0; i < SharedShader::PREDEFINES_COUNT; ++i)
            {
                if (std::strcmp(semantics, nya_predefined_semantics[i]) == 0 ||
                    std::strcmp(semantics, rox_predefined_semantics[i]) == 0)
                {
                    desc.predefines[i].name = pname;
                    desc.predefines[i].transform = transformFromString(parser.getSectionOption(section_idx));

                    if (i == SharedShader::BONES_POS_TEX || i == SharedShader::BONES_POS_TR_TEX)
                    {
                        skeleton_blit.init();
                        res.texture_buffers.allocate();
                        res.texture_buffers->skeleton_pos_max_count = int(parser.getSectionValueVec4(section_idx).x);
                        res.texture_buffers->skeleton_pos_texture.buildTexture(0, res.texture_buffers->skeleton_pos_max_count, 1, RoxRender::RoxTexture::COLOR_RGB32F, 1);
                        res.texture_buffers->skeleton_pos_texture.setFilter(RoxRender::RoxTexture::FILTER_NEAREST,
                            RoxRender::RoxTexture::FILTER_NEAREST, RoxRender::RoxTexture::FILTER_NEAREST);
                    }
                    else if (i == SharedShader::BONES_ROT_TEX)
                    {
                        skeleton_blit.init();
                        res.texture_buffers.allocate();
                        res.texture_buffers->skeleton_rot_max_count = int(parser.getSectionValueVec4(section_idx).x);
                        res.texture_buffers->skeleton_rot_texture.buildTexture(0, res.texture_buffers->skeleton_rot_max_count, 1, RoxRender::RoxTexture::COLOR_RGBA32F, 1);
                        res.texture_buffers->skeleton_rot_texture.setFilter(RoxRender::RoxTexture::FILTER_NEAREST,
                            RoxRender::RoxTexture::FILTER_NEAREST, RoxRender::RoxTexture::FILTER_NEAREST);
                    }
                    break;
                }
            }
        }
        else if (parser.isSectionType(section_idx, "uniform"))
        {
            const char* uname = parser.getSectionName(section_idx, 0);
            const char* semantics = parser.getSectionName(section_idx, 1);
            if (!uname || !semantics)
            {
                log() << "unable to load shader " << name << ": invalid uniform syntax\n";
                return false;
            }

            desc.uniforms[semantics] = uname;
            res.uniforms.resize(res.uniforms.size() + 1);
            res.uniforms.back().name = semantics;
            res.uniforms.back().transform = transformFromString(parser.getSectionOption(section_idx));
            res.uniforms.back().default_value = parser.getSectionValueVec4(section_idx);
        }
        else if (parser.isSectionType(section_idx, "procedural"))
        {
            const char* pname = parser.getSectionName(section_idx, 0);
            RoxFormats::RoxMathExprParser p;
            if (!pname || !pname[0] || !p.parse(parser.getSectionValue(section_idx)))
            {
                log() << "unable to load shader " << name << ": invalid procedural\n";
                return false;
            }

            desc.procedural.push_back(std::make_pair(pname, p));
        }
        else
            log() << "scene shader load warning: unsupported shader tag " << parser.getSectionType(section_idx) << " in " << name << "\n";
    }

    if (include)
        return true;

    if (desc.vertex.empty())
    {
        log() << "scene shader load error: empty vertex shader in " << name << "\n";
        return false;
    }

    if (desc.pixel.empty())
    {
        log() << "scene shader load error: empty pixel shader in " << name << "\n";
        return false;
    }

    if (!res.shdr.addProgram(RoxRender::RoxShader::VERTEX, desc.vertex.c_str()))
        return false;

    if (!res.shdr.addProgram(RoxRender::RoxShader::PIXEL, desc.pixel.c_str()))
        return false;

    for (int i = 0; i < SharedShader::PREDEFINES_COUNT; ++i)
    {
        const ShaderDescription::Predefined& p = desc.predefines[i];
        if (p.name.empty())
            continue;

        res.predefines.resize(res.predefines.size() + 1);
        res.predefines.back().type = (SharedShader::PredefinedValues)i;
        if (i == SharedShader::BONES_POS_TEX || i == SharedShader::BONES_POS_TR_TEX || i == SharedShader::BONES_ROT_TEX)
        {
            res.predefines.back().location = res.shdr.getSamplerLayer(p.name.c_str());
            continue;
        }

        res.predefines.back().transform = p.transform;
        res.predefines.back().location = res.shdr.findUniform(p.name.c_str());
    }

    for (int i = 0; i < (int)res.uniforms.size(); ++i)
    {
        const int l = res.uniforms[i].location = res.shdr.findUniform(desc.uniforms[res.uniforms[i].name].c_str());
        const RoxMath::Vector4& v = res.uniforms[i].default_value;
        res.shdr.setUniform(l, v.x, v.y, v.z, v.w);
    }

    for (ShaderDescription::StringsMap::const_iterator it = desc.samplers.begin();
         it != desc.samplers.end(); ++it)
    {
        int layer = res.shdr.getSamplerLayer(it->second.c_str());
        if (layer < 0)
            continue;

        if (layer >= (int)res.samplers.size())
            res.samplers.resize(layer + 1);

        res.samplers[layer] = it->first;
    }

    for (int i = 0; i < (int)desc.procedural.size(); ++i)
    {
        const int idx = res.shdr.findUniform(desc.procedural[i].first.c_str());
        if (idx < 0)
            continue;

        const int count = (int)res.shdr.getUniformArraySize(idx);
        RoxFormats::RoxMathExprParser& p = desc.procedural[i].second;
        p.setVar("count", (float)count);

        std::vector<RoxMath::Vector4> values(count);
        for (int j = 0; j < count; ++j)
        {
            p.setVar("i", (float)j);
            values[j] = p.calculateVec4();
        }

        res.shdr.setUniform4Array(idx, &values[0].x, count);
    }

    return true;
}

bool RoxShader::loadRoxShader(SharedShader& res, ResourceData& data, const char* name)
{
    ShaderDescription desc;
    return loadRoxShaderInternal(res, desc, data, name, false);
}

bool RoxShader::load(const char* name)
{
    RoxShaderInternal::defaultLoadFunction(loadRoxShader);
    m_internal.resetSkeleton();
    return m_internal.load(name);
}

void RoxShader::unload()
{
    m_internal.unload();
    if (skeleton_blit.isValid() && !m_internal.getSharedResources().getFirstResource().isValid())
        skeleton_blit.release();
}

void RoxShader::create(const SharedShader& res)
{
    m_internal.resetSkeleton();
    m_internal.create(res);
}

bool RoxShader::build(const char* code_text)
{
    if (!code_text)
        return false;

    SharedShader s;
    RoxMemory::RoxTmpBufferRef data(std::strlen(code_text));
    data.copyFrom(code_text, data.getSize());
    const bool result = loadRoxShader(s, data, "");
    data.free();
    create(s);
    return result;
}

void RoxShaderInternal::set() const
{
    if (!m_shared.isValid())
        return;

    m_shared->shdr.bind();

    for (size_t i = 0; i < m_shared->predefines.size(); ++i)
    {
        const SharedShader::Predefined& p = m_shared->predefines[i];
        switch (p.type)
        {
        case SharedShader::CAMERA_POS:
        {
            if (p.transform == SharedShader::LOCAL)
            {
                const RoxMath::Vector3 v = RoxTransform::get().inverseTransform(getCamera().getPos());
                m_shared->shdr.setUniform(p.location, v.x, v.y, v.z);
            }
            else if (p.transform == SharedShader::LOCAL_ROT)
            {
                const RoxMath::Vector3 v = RoxTransform::get().inverseRot(getCamera().getPos());
                m_shared->shdr.setUniform(p.location, v.x, v.y, v.z);
            }
            else if (p.transform == SharedShader::LOCAL_ROT_SCALE)
            {
                const RoxMath::Vector3 v = RoxTransform::get().inverseRotScale(getCamera().getPos());
                m_shared->shdr.setUniform(p.location, v.x, v.y, v.z);
            }
            else
            {
                const RoxMath::Vector3 v = getCamera().getPos();
                m_shared->shdr.setUniform(p.location, v.x, v.y, v.z);
            }
        }
        break;

        case SharedShader::CAMERA_DIR:
        {
            if (p.transform == SharedShader::LOCAL_ROT || p.transform == SharedShader::LOCAL)
            {
                const RoxMath::Vector3 v = RoxTransform::get().inverseRot(getCamera().getDir());
                m_shared->shdr.setUniform(p.location, v.x, v.y, v.z);
            }
            else
            {
                const RoxMath::Vector3 v = getCamera().getDir();
                m_shared->shdr.setUniform(p.location, v.x, v.y, v.z);
            }
        }
        break;

        case SharedShader::CAMERA_ROT:
        {
            if (p.transform == SharedShader::LOCAL_ROT || p.transform == SharedShader::LOCAL)
            {
                const RoxMath::Quaternion v = RoxTransform::get().inverseTransform(getCamera().getRot());
                m_shared->shdr.setUniform(p.location, v.v.x, v.v.y, v.v.z, v.w);
            }
            else
            {
                const RoxMath::Quaternion v = getCamera().getRot();
                m_shared->shdr.setUniform(p.location, v.v.x, v.v.y, v.v.z, v.w);
            }
        }
        break;

        case SharedShader::BONES_POS:
        {
            if (m_skeleton && m_shared->last_skeleton_pos != m_skeleton)
            {
                m_shared->shdr.setUniform3Array(p.location, m_skeleton->getPosBuffer(), m_skeleton->getBonesCount());
                m_shared->last_skeleton_pos = m_skeleton;
            }
        }
        break;

        case SharedShader::BONES_POS_TR:
        {
            if (m_skeleton && m_shared->last_skeleton_pos != m_skeleton)
            {
                RoxMemory::RoxTmpBufferScoped tmp(m_skeleton->getBonesCount() * 3 * 4);
                RoxMath::Vector3* pos = (RoxMath::Vector3*)tmp.getData();

                if (m_skeleton->hasOriginalRot())
                {
                    for (int idx = 0; idx < m_skeleton->getBonesCount(); ++idx)
                    {
                        pos[idx] = m_skeleton->getBonePos(idx)
                            + (m_skeleton->getBoneRot(idx) * RoxMath::Quaternion::invert(m_skeleton->getBoneOriginalRot(idx)))
                            .rotate(-m_skeleton->getBoneOriginalPos(idx));
                    }
                }
                else
                {
                    for (int idx = 0; idx < m_skeleton->getBonesCount(); ++idx)
                    {
                        pos[idx] = m_skeleton->getBonePos(idx)
                            + m_skeleton->getBoneRot(idx).rotate(-m_skeleton->getBoneOriginalPos(idx));
                    }
                }

                m_shared->shdr.setUniform3Array(p.location, (float*)tmp.getData(), m_skeleton->getBonesCount());
                m_shared->last_skeleton_pos = m_skeleton;
            }
        }
        break;

        case SharedShader::BONES_ROT:
        {
            if (m_skeleton && m_shared->last_skeleton_rot != m_skeleton)
            {
                m_shared->shdr.setUniform4Array(p.location, m_skeleton->getRotBuffer(), m_skeleton->getBonesCount());
                m_shared->last_skeleton_rot = m_skeleton;
            }
        }
        break;

        case SharedShader::BONES_ROT_TR:
        {
            if (m_skeleton && m_shared->last_skeleton_rot != m_skeleton)
            {
                RoxMemory::RoxTmpBufferScoped tmp(m_skeleton->getBonesCount() * 4 * 4);
                RoxMath::Quaternion* rot = (RoxMath::Quaternion*)tmp.getData();
                for (int idx = 0; idx < m_skeleton->getBonesCount(); ++idx)
                    rot[idx] = m_skeleton->getBoneRot(idx) * RoxMath::Quaternion::invert(m_skeleton->getBoneOriginalRot(idx));

                m_shared->shdr.setUniform4Array(p.location, (float*)tmp.getData(), m_skeleton->getBonesCount());
                m_shared->last_skeleton_rot = m_skeleton;
            }
        }
        break;

        case SharedShader::BONES_POS_TEX:
        {
            if (!m_shared->texture_buffers.isValid())
                m_shared->texture_buffers.allocate();

            if (m_skeleton && m_shared->texture_buffers->last_skeleton_pos_texture != m_skeleton && m_skeleton->getBonesCount() > 0)
            {
                skeleton_blit.blit(m_shared->texture_buffers->skeleton_pos_texture, m_skeleton->getPosBuffer(), m_skeleton->getBonesCount(), 3);
                m_shared->texture_buffers->last_skeleton_pos_texture = m_skeleton;
            }

            m_shared->texture_buffers->skeleton_pos_texture.bind(p.location);
        }
        break;

        case SharedShader::BONES_POS_TR_TEX:
        {
            if (!m_shared->texture_buffers.isValid())
                m_shared->texture_buffers.allocate();

            if (m_skeleton && m_shared->texture_buffers->last_skeleton_pos_texture != m_skeleton && m_skeleton->getBonesCount() > 0)
            {
                RoxMemory::RoxTmpBufferScoped tmp(m_skeleton->getBonesCount() * 3 * 4);
                RoxMath::Vector3* pos = (RoxMath::Vector3*)tmp.getData();
                for (int idx = 0; idx < m_skeleton->getBonesCount(); ++idx)
                    pos[idx] = m_skeleton->getBonePos(idx) + m_skeleton->getBoneRot(idx).rotate(-m_skeleton->getBoneOriginalPos(idx));

                skeleton_blit.blit(m_shared->texture_buffers->skeleton_pos_texture, (float*)tmp.getData(), m_skeleton->getBonesCount(), 3);
                m_shared->texture_buffers->last_skeleton_pos_texture = m_skeleton;
            }

            m_shared->texture_buffers->skeleton_pos_texture.bind(p.location);
        }
        break;

        case SharedShader::BONES_ROT_TEX:
        {
            if (!m_shared->texture_buffers.isValid())
                m_shared->texture_buffers.allocate();

            if (m_skeleton && m_shared->texture_buffers->last_skeleton_rot_texture != m_skeleton && m_skeleton->getBonesCount() > 0)
            {
                skeleton_blit.blit(m_shared->texture_buffers->skeleton_rot_texture, m_skeleton->getRotBuffer(), m_skeleton->getBonesCount(), 4);
                m_shared->texture_buffers->last_skeleton_rot_texture = m_skeleton;
            }

            m_shared->texture_buffers->skeleton_rot_texture.bind(p.location);
        }
        break;

        case SharedShader::VIEWPORT:
        {
            RoxRender::Rectangle r = RoxRender::getViewport();
            m_shared->shdr.setUniform(p.location, float(r.x), float(r.y), float(r.width), float(r.height));
        }
        break;

        case SharedShader::MODEL_POS:
        {
            const RoxMath::Vector3 v = RoxTransform::get().getPos();
            m_shared->shdr.setUniform(p.location, v.x, v.y, v.z);
        }
        break;

        case SharedShader::MODEL_ROT:
        {
            const RoxMath::Quaternion v = RoxTransform::get().getRot();
            m_shared->shdr.setUniform(p.location, v.v.x, v.v.y, v.v.z, v.w);
        }
        break;

        case SharedShader::MODEL_SCALE:
        {
            const RoxMath::Vector3 v = RoxTransform::get().getScale();
            m_shared->shdr.setUniform(p.location, v.x, v.y, v.z);
        }
        break;

        case SharedShader::PREDEFINES_COUNT: break;
        }
    }

    m_shared->shdr.bind();
}

int RoxShaderInternal::getTextureSlot(const char* semantics) const
{
    if (!semantics || !m_shared.isValid())
        return -1;

    for (int i = 0; i < (int)m_shared->samplers.size(); ++i)
    {
        if (m_shared->samplers[i] == semantics)
            return i;
    }

    return -1;
}

const char* RoxShaderInternal::getTextureSemantics(int slot) const
{
    if (!m_shared.isValid() || slot < 0 || slot >= (int)m_shared->samplers.size())
        return 0;

    return m_shared->samplers[slot].c_str();
}

int RoxShaderInternal::getTextureSlotsCount() const
{
    if (!m_shared.isValid())
        return 0;

    return (int)m_shared->samplers.size();
}

int RoxShaderInternal::getUniformIdx(const char* name) const
{
    if (!m_shared.isValid() || !name)
        return -1;

    for (int i = 0; i < (int)m_shared->uniforms.size(); ++i)
    {
        if (m_shared->uniforms[i].name == name)
            return i;
    }

    return -1;
}

const SharedShader::Uniform& RoxShaderInternal::getUniform(int idx) const
{
    if (!m_shared.isValid() || idx < 0 || idx >= (int)m_shared->uniforms.size())
        return RoxMemory::invalidObject<SharedShader::Uniform>();

    return m_shared->uniforms[idx];
}

RoxRender::RoxShader::UNIFORM_TYPE RoxShaderInternal::getUniformType(int idx) const
{
    if (!m_shared.isValid())
        return RoxRender::RoxShader::UNIFORM_NOT_FOUND;

    return m_shared->shdr.getUniformType(getUniform(idx).location);
}

unsigned int RoxShaderInternal::getUniformArraySize(int idx) const
{
    if (!m_shared.isValid())
        return 0;

    return m_shared->shdr.getUniformArraySize(getUniform(idx).location);
}

void RoxShaderInternal::setUniformValue(int idx, float f0, float f1, float f2, float f3) const
{
    if (!m_shared.isValid() || idx < 0 || idx >= (int)m_shared->uniforms.size())
        return;

    if (m_shared->uniforms[idx].location < 0)
        return;

    if (m_shared->uniforms[idx].transform == SharedShader::LOCAL)
    {
        RoxMath::Vector3 v = RoxTransform::get().inverseTransform(RoxMath::Vector3(f0, f1, f2));
        m_shared->shdr.setUniform(m_shared->uniforms[idx].location, v.x, v.y, v.z, f3);
    }
    else if (m_shared->uniforms[idx].transform == SharedShader::LOCAL_ROT)
    {
        RoxMath::Vector3 v = RoxTransform::get().inverseRot(RoxMath::Vector3(f0, f1, f2));
        m_shared->shdr.setUniform(m_shared->uniforms[idx].location, v.x, v.y, v.z, f3);
    }
    else if (m_shared->uniforms[idx].transform == SharedShader::LOCAL_ROT_SCALE)
    {
        RoxMath::Vector3 v = RoxTransform::get().inverseRotScale(RoxMath::Vector3(f0, f1, f2));
        m_shared->shdr.setUniform(m_shared->uniforms[idx].location, v.x, v.y, v.z, f3);
    }
    else
        m_shared->shdr.setUniform(m_shared->uniforms[idx].location, f0, f1, f2, f3);
}

void RoxShaderInternal::setUniform4Array(int idx, const float* array, unsigned int count) const
{
    if (!m_shared.isValid() || idx < 0 || idx >= (int)m_shared->uniforms.size())
        return;

    m_shared->shdr.setUniform4Array(m_shared->uniforms[idx].location, array, count);
}

int RoxShaderInternal::getUniformsCount() const
{
    if (!m_shared.isValid())
        return 0;

    return (int)m_shared->uniforms.size();
}

const RoxRender::RoxSkeleton* RoxShaderInternal::m_skeleton = 0;

void RoxShaderInternal::skeletonChanged(const RoxRender::RoxSkeleton* skeleton) const
{
    if (!m_shared.isValid())
        return;

    if (skeleton == m_shared->last_skeleton_pos)
        m_shared->last_skeleton_pos = 0;

    if (skeleton == m_shared->last_skeleton_rot)
        m_shared->last_skeleton_rot = 0;

    if (m_shared->texture_buffers.isValid())
    {
        if (skeleton == m_shared->texture_buffers->last_skeleton_pos_texture)
            m_shared->texture_buffers->last_skeleton_pos_texture = 0;

        if (skeleton == m_shared->texture_buffers->last_skeleton_rot_texture)
            m_shared->texture_buffers->last_skeleton_rot_texture = 0;
    }
}

}
