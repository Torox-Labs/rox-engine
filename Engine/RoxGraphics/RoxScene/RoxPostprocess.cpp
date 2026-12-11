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

#include "RoxPostprocess.h"
#include "RoxFormats/RoxTextParser.h"
#include "RoxFormats/RoxStringConvert.h"
#include "RoxFormats/RoxMathExprParser.h"
#include "RoxMemory/RoxInvalidObject.h"
#include "RoxScene.h"
#include "RoxCamera.h"
#include <cstdlib>
#include <cstring>

#ifdef min
    #undef min
    #undef max
#endif

namespace RoxScene
{

bool RoxPostprocess::load(const char* name)
{
    defaultLoadFunction(loadText);
    unloadInternal();
    if (!RoxSceneShared::load(name))
        return false;

    m_quad = RoxMemory::RoxSharedPtr<RoxRender::RoxScreenQuad>(RoxRender::RoxScreenQuad());
    m_quad->init();
    update();
    return true;
}

bool RoxPostprocess::build(const char* text)
{
    unloadInternal();
    if (!text)
        return false;

    SharedPostprocess s;
    RoxMemory::RoxTmpBufferRef data(std::strlen(text));
    data.copyFrom(text, data.getSize());
    const bool result = loadText(s, data, "");
    data.free();
    if (!result)
        return false;

    create(s);
    m_quad = RoxMemory::RoxSharedPtr<RoxRender::RoxScreenQuad>(RoxRender::RoxScreenQuad());
    m_quad->init();
    update();
    return true;
}

void RoxPostprocess::resize(unsigned int width, unsigned int height)
{
    m_width = width;
    m_height = height;
    m_auto_resize = false;
    update();
}

void RoxPostprocess::draw(int dt)
{
    if (m_targets.empty())
        return;

    RoxRender::Rectangle prev_rect = RoxRender::getViewport();
    RoxRender::RoxFBO prev_fbo = RoxRender::RoxFBO::getCurrent();

    if (m_auto_resize && (prev_rect.width != m_width || prev_rect.height != m_height))
    {
        m_width = prev_rect.width;
        m_height = prev_rect.height;
        update();
    }
    m_targets[0].fbo.set(prev_fbo);
    const RoxRender::State prev_state = RoxRender::getState();
    RoxRender::State state;
    state.depth_test = false;
    const RoxMath::Vector4 prev_color = RoxRender::getClearColor();
    RoxRender::setClearColor(RoxMath::Vector4::zero());
    const float prev_depth = RoxRender::getClearDepth();
    RoxRender::setClearDepth(1.0f);
    std::vector<size_t> textures_set;

    bool material_set = false;
    for (size_t i = 0; i < m_op.size(); ++i)
    {
        const size_t idx = m_op[i].idx;
        switch (m_op[i].type)
        {
        case OP_SET_SHADER:
            material_set = false;
            m_op_set_shader[idx].sh.internal().set();

            for (int j = 0; j < (int)m_op_set_shader[idx].params_map.size(); ++j)
            {
                const int param_idx = m_op_set_shader[idx].params_map[j];
                if (param_idx < 0)
                    continue;

                const RoxMath::Vector4& v = m_shader_params[param_idx].second;
                m_op_set_shader[idx].sh.internal().setUniformValue(j, v.x, v.y, v.z, v.w);
            }

            for (int j = 0; j < (int)m_op_set_shader[idx].params.size(); ++j)
            {
                const int pidx = m_op_set_shader[idx].params[j].first;
                const RoxMath::Vector4& v = m_op_set_shader[idx].params[j].second;
                m_op_set_shader[idx].sh.internal().setUniformValue(pidx, v.x, v.y, v.z, v.w);
            }

            break;

        case OP_SET_MATERIAL:
            material_set = true;
            m_op_set_material[idx].mat.internal().set();
            break;

        case OP_SET_TARGET:
        {
            OpTarget& t = m_targets[idx];
            RoxRender::setViewport(t.rect);

            if (t.color_idx >= 0)
            {
                RoxTextureProxy& tp = m_textures[t.color_idx].second.tex;
                if (tp.isValid() && tp->internal().getSharedData().isValid())
                    t.fbo->setColorTarget(tp->internal().getSharedData()->tex, 0, t.samples);
            }

            if (t.depth_idx >= 0)
            {
                RoxTextureProxy& tp = m_textures[t.depth_idx].second.tex;
                if (tp.isValid() && tp->internal().getSharedData().isValid())
                    t.fbo->setDepthTarget(tp->internal().getSharedData()->tex);
            }

            t.fbo->bind();
        }
        break;

        case OP_SET_TEXTURE:
        {
            const size_t tex_idx = m_op_set_texture[idx].tex_idx;
            textures_set.push_back(tex_idx);
            const RoxTextureProxy& t = m_textures[tex_idx].second.tex;
            if (t.isValid())
                t->internal().set(m_op_set_texture[idx].layer);
        }
        break;

        case OP_CLEAR:
        {
            const OpClear& o = m_op_clear[idx];
            RoxRender::setClearColor(o.color_value);
            RoxRender::setClearDepth(o.depth_value);
            RoxRender::clear(o.color, o.depth);
        }
        break;

        case OP_DRAW_SCENE:
            RoxRender::setState(prev_state);
            drawScene(m_op_draw_scene[idx].pass.c_str(), m_op_draw_scene[idx].t);
            break;

        case OP_DRAW_QUAD:
            if (!material_set)
                RoxRender::setState(state);
            RoxRender::setModelViewMatrix(getCamera().getViewMatrix());
            m_quad->draw();
            break;
        }
    }

    prev_fbo.bind();
    RoxRender::setViewport(prev_rect);
    RoxShaderInternal::unset();
    RoxRender::setState(prev_state);
    for (size_t i = 0; i < textures_set.size(); ++i)
    {
        const RoxTextureProxy& t = m_textures[textures_set[i]].second.tex;
        if (t.isValid())
            t->internal().unset();
    }
    RoxRender::setClearColor(prev_color);
    RoxRender::setClearDepth(prev_depth);
    RoxRender::applyState();
}

bool RoxPostprocess::loadText(SharedPostprocess& res, ResourceData& data, const char* name)
{
    RoxFormats::RTextParser parser;
    if (!parser.loadFromData((char*)data.getData(), data.getSize()))
        return false;

    res.lines.resize(parser.getSectionsCount());
    for (int i = 0; i < parser.getSectionsCount(); ++i)
    {
        SharedPostprocess::Line& l = res.lines[i];
        const char* sec_type = parser.getSectionType(i);
        l.type.assign(sec_type && sec_type[0] ? sec_type + 1 : "");
        const char* sec_name = parser.getSectionName(i);
        l.name.assign(sec_name ? sec_name : "");

        l.values.resize(parser.getSubsectionsCount(i));
        for (int j = 0; j < parser.getSubsectionsCount(i); ++j)
        {
            l.values[j].first = parser.getSubsectionType(i, j);
            const char* value = parser.getSubsectionValue(i, j);
            l.values[j].second = value ? value : "";
        }
    }

    return true;
}

template<typename t>
bool setNamedValue(std::vector<std::pair<std::string, t> >& vec, const char* name, const t& value)
{
    if (!name)
        return false;

    for (int i = 0; i < (int)vec.size(); ++i)
    {
        if (vec[i].first != name)
            continue;

        vec[i].second = value;
        return true;
    }

    vec.push_back(std::make_pair(name, value));
    return true;
}

template<typename t>
int getNamedIdx(const std::vector<std::pair<std::string, t> >& vec, const char* name)
{
    if (!name)
        return -1;

    for (int i = 0; i < (int)vec.size(); ++i)
    {
        if (vec[i].first == name)
            return i;
    }

    return -1;
}

void RoxPostprocess::setCondition(const char* condition, bool value)
{
    if (setNamedValue(m_conditions, condition, value))
        update();
}

bool RoxPostprocess::getCondition(const char* condition) const
{
    const int i = getNamedIdx(m_conditions, condition);
    return i < 0 ? false : m_conditions[i].second;
}

void RoxPostprocess::clearConditions()
{
    for (int i = 0; i < (int)m_conditions.size(); ++i)
        m_conditions[i].second = false;
    update();
}

void RoxPostprocess::setVariable(const char* name, float value)
{
    if (setNamedValue(m_variables, name, value))
        update();
}

float RoxPostprocess::getVariable(const char* name) const
{
    const int i = getNamedIdx(m_variables, name);
    return i < 0 ? 0.0f : m_variables[i].second;
}

void RoxPostprocess::setTexture(const char* name, const RoxTextureProxy& tex)
{
    setNamedValue(m_textures, name, TexHolder(true, tex));
}

const RoxTextureProxy& RoxPostprocess::getTexture(const char* name) const
{
    const int i = getNamedIdx(m_textures, name);
    return i < 0 ? RoxMemory::invalidObject<RoxTextureProxy>() : m_textures[i].second.tex;
}

void RoxPostprocess::setShaderParam(const char* name, const RoxMath::Vector4& value)
{
    if (!name)
        return;

    const int i = getNamedIdx(m_shader_params, name);
    if (i >= 0)
    {
        m_shader_params[i].second = value;
        updateShaderParam(i);
        return;
    }

    const int idx = (int)m_shader_params.size();
    m_shader_params.push_back(std::make_pair(name, value));
    updateShaderParam(idx);
}

void RoxPostprocess::updateShaderParam(int param_idx)
{
    if (param_idx < 0 || param_idx >= (int)m_shader_params.size())
        return;

    for (size_t i = 0; i < m_op_set_shader.size(); ++i)
    {
        int idx = -1;
        for (int j = 0; j < m_op_set_shader[i].sh.internal().getUniformsCount(); ++j)
        {
            if (m_op_set_shader[i].sh.internal().getUniform(j).name != m_shader_params[param_idx].first)
                continue;

            idx = j;
            break;
        }

        if (idx < 0)
            continue;

        m_op_set_shader[i].params_map.resize(m_op_set_shader[i].sh.internal().getUniformsCount(), -1);
        m_op_set_shader[i].params_map[idx] = param_idx;
    }

    for (int i = 0; i < (int)m_op_set_material.size(); ++i)
    {
        RoxMaterial& m = m_op_set_material[i].mat;
        const int idx = m.getParamIdx(m_shader_params[param_idx].first.c_str());
        if (idx >= 0)
            m.setParam(idx, m_shader_params[param_idx].second);
    }
}

const RoxMath::Vector4& RoxPostprocess::getShaderParam(const char* name) const
{
    const int i = getNamedIdx(m_shader_params, name);
    return i < 0 ? RoxMemory::invalidObject<RoxMath::Vector4>() : m_shader_params[i].second;
}

template <typename op_t, typename t, typename op_e>
t& addOp(op_t& ops, std::vector<t>& spec_ops, op_e type)
{
    ops.resize(ops.size() + 1);
    ops.back().type = type;
    ops.back().idx = spec_ops.size();
    spec_ops.resize(spec_ops.size() + 1);
    return spec_ops.back();
}

static bool getColorFormat(std::string s, RoxRender::RoxTexture::COLOR_FORMAT& f)
{
    if (s == "rgba" || s == "rgba8") f = RoxRender::RoxTexture::COLOR_RGBA;
    else if (s == "rgb" || s == "rgb8") f = RoxRender::RoxTexture::COLOR_RGB;
    else if (s == "grayscale") f = RoxRender::RoxTexture::GREYSCALE;
    else if (s == "rgba32f") f = RoxRender::RoxTexture::COLOR_RGBA32F;
    else if (s == "rgb32f") f = RoxRender::RoxTexture::COLOR_RGB32F;
    else if (s == "r32f") f = RoxRender::RoxTexture::COLOR_R32F;
    else return false;
    return true;
}

void encodeColor(const RoxMath::Vector4& v, unsigned char* buf, int channels)
{
    const float* c = &v.x;
    for (int i = 0; i < channels; ++i)
        *(buf++) = (unsigned char)(RoxMath::clamp(*(c++), 0.0f, 1.0f) * 255.0f);
}

void encodeColor(const RoxMath::Vector4& v, float* buf, int channels)
{
    const float* c = &v.x;
    for (int i = 0; i < channels; ++i)
        *(buf++) = *(c++);
}

template<typename t>
void generateTexture(RoxMemory::RoxTmpBufferRef& buf, int w, int h, int channels, RoxFormats::RoxMathExprParser& p)
{
    buf.allocate(w * h * channels * sizeof(t));
    t* color = (t*)buf.getData();
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            p.setVar("x", float(x));
            p.setVar("y", float(y));
            encodeColor(p.calculateVec4(), color, channels);
            color += channels;
        }
    }
}

void RoxPostprocess::update()
{
    clearOps();

    if (!m_shared.isValid())
        return;

    std::vector<std::pair<bool, bool> > ifs;
    m_targets.resize(1);
    m_targets.back().rect.width = m_width;
    m_targets.back().rect.height = m_height;
    m_targets.back().fbo.create();
    typedef std::map<std::string, size_t> StringMap;
    StringMap targets;
    StringMap current_tex;

    for (int i = (int)m_textures.size() - 1; i >= 0; --i)
    {
        if (m_textures[i].second.user_set)
            continue;

        m_textures.erase(m_textures.begin() + i);
    }

    //ToDo: don't create unused targets

    for (int i = 0; i < (int)m_shared->lines.size(); ++i)
    {
        const SharedPostprocess::Line& l = m_shared->lines[i];

        if (l.type == "if")
        {
            ifs.resize(ifs.size() + 1);
            ifs.back().first = ifs.back().second = getCondition(l.name.c_str());
            continue;
        }
        else if (l.type == "else")
        {
            if (ifs.empty())
            {
                log() << "warning: postprocess: syntax error - else without if in file " << m_shared.getName() << "\n";
                return;
            }

            ifs.back().second = !ifs.back().first;
            continue;
        }
        else if (l.type == "elif" || l.type == "else_if")
        {
            if (ifs.empty())
            {
                log() << "warning: postprocess: syntax error - else without if in file " << m_shared.getName() << "\n";
                return;
            }

            if (ifs.back().first)
            {
                ifs.back().second = false;
                continue;
            }

            ifs.back().second = getCondition(l.name.c_str());
            if (ifs.back().second)
                ifs.back().first = true;
            continue;
        }
        else if (l.type == "end")
        {
            if (ifs.empty())
            {
                log() << "warning: postprocess: syntax error - end without if in file " << m_shared.getName() << "\n";
                return;
            }
            else
                ifs.pop_back();
            continue;
        }

        bool should_continue = false;
        for (int j = 0; j < (int)ifs.size(); ++j)
        {
            if (!ifs[j].second)
            {
                should_continue = true;
                break;
            }
        }

        if (should_continue)
            continue;

        if (l.type.compare(0, 4, "draw") == 0)
        {
            for (StringMap::const_iterator it = current_tex.begin(); it != current_tex.end(); ++it)
            {
                int idx = -1;
                for (int op_i = (int)m_op.size() - 1; op_i >= 0; --op_i)
                {
                    const Op& op = m_op[op_i];
                    if (op.type == OP_SET_SHADER)
                    {
                        idx = m_op_set_shader[op.idx].sh.internal().getTextureSlot(it->first.c_str());
                        break;
                    }
                    else if (op.type == OP_SET_MATERIAL)
                    {
                        idx = m_op_set_material[op.idx].mat.getDefaultPass().getShader().internal().getTextureSlot(it->first.c_str());
                        break;
                    }
                }
                if (idx < 0)
                    continue;

                OpSetTexture& o = addOp(m_op, m_op_set_texture, OP_SET_TEXTURE);
                o.tex_idx = it->second;
                o.layer = idx;
            }
        }

        if (l.type == "target")
        {
            const char* color = l.getValue("color"), *depth = l.getValue("depth");
            const char* width = l.getValue("width"), *height = l.getValue("height");
            const char* samples = l.getValue("samples");

            RoxFormats::RoxMathExprParser p;
            p.setVar("screen_width", float(m_width));
            p.setVar("screen_height", float(m_height));
            for (size_t v_i = 0; v_i < m_variables.size(); ++v_i)
                p.setVar(m_variables[v_i].first.c_str(), m_variables[v_i].second);

            const unsigned int w = p.parse(width) ? (unsigned int)p.calculate() : m_width;
            const unsigned int h = p.parse(height) ? (unsigned int)p.calculate() : m_height;
            const unsigned int s = p.parse(samples) ? (unsigned int)p.calculate() : 1;

            if (targets.find(l.name) == targets.end())
            {
                targets[l.name] = m_targets.size();
                m_targets.resize(m_targets.size() + 1);
                m_targets.back().rect.width = w;
                m_targets.back().rect.height = h;
                m_targets.back().fbo.create();
            }
            else
            {
                log() << "warning: postprocess: target " << l.name << " redifinition in file " << m_shared.getName() << "\n";
                continue;
            }

            if (!w || !h)
                continue;

            if (color)
            {
                RoxRender::RoxTexture::COLOR_FORMAT f = RoxRender::RoxTexture::COLOR_RGBA;
                const char* format = l.getValue("color_format");
                if (format && !getColorFormat(format, f))
                {
                    log() << "warning: postprocess: invalid texture " << color << " format" << format << "in file " << m_shared.getName() << "\n";
                    log() << "available formats: rgba, rgb, rgba32f, rgb32f, r32f\n";
                }

                RoxTextureProxy t = getTexture(color);
                if (t.isValid())
                {
                    if (t->getWidth() != w || t->getHeight() != h)
                        log() << "warning: postprocess: texture " << color << " with different size in file " << m_shared.getName() << "\n";
                    if (t->getFormat() != f)
                        log() << "warning: postprocess: texture " << color << " with different format in file " << m_shared.getName() << "\n";
                }
                else
                {
                    const char* init_color = l.getValue("init_color");
                    RoxMemory::RoxTmpBufferRef color_buf;
                    if (init_color)
                    {
                        typedef unsigned char uchar;
                        const RoxMath::Vector4 cf = RoxFormats::vec4FromString(init_color);
                        const RoxMath::Vector4 cfc = RoxMath::Vector4::clamp(cf, RoxMath::Vector4(), RoxMath::Vector4(1.0f, 1.0f, 1.0f, 1.0f)) * 255.0;
                        const uchar c[4] = {uchar(cfc.x), uchar(cfc.y), uchar(cfc.z), uchar(cfc.w)};
                        switch (f)
                        {
                        case RoxRender::RoxTexture::COLOR_RGBA:
                        case RoxRender::RoxTexture::COLOR_RGB:
                        {
                            unsigned int bpp = f == RoxRender::RoxTexture::COLOR_RGBA ? 4 : 3;
                            color_buf.allocate(w * h * bpp);
                            for (unsigned int k = 0; k < w * h * bpp; k += bpp)
                                std::memcpy(color_buf.getData(k), c, bpp);
                        }
                        break;

                        case RoxRender::RoxTexture::COLOR_RGBA32F:
                        case RoxRender::RoxTexture::COLOR_RGB32F:
                        {
                            unsigned int bpp = f == RoxRender::RoxTexture::COLOR_RGBA32F ? 4 * 4 : 3 * 4;
                            color_buf.allocate(w * h * bpp);
                            for (unsigned int k = 0; k < w * h * bpp; k += bpp)
                                std::memcpy(color_buf.getData(k), &cf, bpp);
                        }
                        break;

                        default:
                            log() << "warning: postprocess: texture " << color << " invalid color format initialisation " << m_shared.getName() << "\n";
                        }
                    }

                    t.create();
                    t->build(color_buf.getData(), w, h, f);
                    color_buf.free();
                    RoxRender::RoxTexture tex = t->internal().getSharedData()->tex;
                    tex.setWrap(RoxRender::RoxTexture::WRAP_CLAMP, RoxRender::RoxTexture::WRAP_CLAMP);

                    m_textures.push_back(std::make_pair(color, TexHolder(false, t)));
                }

                m_targets.back().color_idx = getNamedIdx(m_textures, color);
                m_targets.back().samples = s;
            }

            if (depth)
            {
                RoxRender::RoxTexture::COLOR_FORMAT f = RoxRender::RoxTexture::DEPTH16;
                const char* format = l.getValue("depth_format");
                if (format)
                {
                    if (std::strcmp(format, "depth16") == 0)
                        f = RoxRender::RoxTexture::DEPTH16;
                    else if (std::strcmp(format, "depth24") == 0)
                        f = RoxRender::RoxTexture::DEPTH24;
                    else if (std::strcmp(format, "depth32") == 0)
                        f = RoxRender::RoxTexture::DEPTH32;
                    else
                    {
                        log() << "warning: postprocess: invalid texture " << depth << " format " << format << " in file " << m_shared.getName() << "\n";
                        log() << "available formats: depth16, depth24, depth32\n";
                    }
                }

                RoxTextureProxy t = getTexture(depth);
                if (t.isValid())
                {
                    if (t->getWidth() != w || t->getHeight() != h)
                        log() << "warning: postprocess: texture " << depth << " with different size in file " << m_shared.getName() << "\n";
                    if (t->getFormat() != f)
                        log() << "warning: postprocess: texture " << depth << " with different format in file " << m_shared.getName() << "\n";
                }
                else
                {
                    t.create();
                    t->build(0, w, h, f);
                    RoxRender::RoxTexture tex = t->internal().getSharedData()->tex;
                    tex.setWrap(RoxRender::RoxTexture::WRAP_CLAMP, RoxRender::RoxTexture::WRAP_CLAMP);
                    m_textures.push_back(std::make_pair(depth, TexHolder(false, t)));
                }

                m_targets.back().depth_idx = getNamedIdx(m_textures, depth);
            }
        }
        else if (l.type == "set_shader")
        {
            OpSetShader& o = addOp(m_op, m_op_set_shader, OP_SET_SHADER);
            o.sh.load(l.name.c_str());
            for (int v_i = 0; v_i < (int)l.values.size(); ++v_i)
            {
                const int idx = o.sh.internal().getUniformIdx(l.values[v_i].first.c_str());
                if (idx < 0)
                    continue;

                o.params.push_back(std::make_pair(idx, RoxFormats::vec4FromString(l.values[v_i].second.c_str())));
            }
        }
        else if (l.type == "set_material")
        {
            OpSetMaterial& o = addOp(m_op, m_op_set_material, OP_SET_MATERIAL);
            o.mat.load(l.name.c_str());
        }
        else if (l.type == "texture")
        {
            if (l.values.empty())
                continue;

            setNamedValue(m_textures, l.name.c_str(), TexHolder(false, RoxTextureProxy(RoxTexture(l.values.front().first.c_str()))));
        }
        else if (l.type == "procedural_texture")
        {
            if (l.values.empty())
                continue;

            const char* width = l.getValue("width"), *height = l.getValue("height");
            if (!width || !height)
                continue;

            RoxRender::RoxTexture::COLOR_FORMAT f = RoxRender::RoxTexture::COLOR_RGBA;
            const char* format = l.getValue("color_format");
            if (format && !getColorFormat(format, f))
            {
                log() << "warning: postprocess: invalid procedural texture " << l.name << " format" << format << "in file " << m_shared.getName() << "\n";
                log() << "available formats: rgba, rgb, GREYSCALE, rgba32f, rgb32f, r32f\n";
            }

            RoxTextureProxy t;
            t.create();

            RoxMemory::RoxTmpBufferRef buf;

            const int w = std::atoi(width), h = std::atoi(height);

            RoxFormats::RoxMathExprParser p;
            p.parse(l.getValue("function"));
            p.setVar("width", float(w));
            p.setVar("height", float(h));
            for (size_t v_i = 0; v_i < m_variables.size(); ++v_i)
                p.setVar(m_variables[v_i].first.c_str(), m_variables[v_i].second);

            switch (f)
            {
            case RoxRender::RoxTexture::GREYSCALE:
            case RoxRender::RoxTexture::COLOR_RGB:
            case RoxRender::RoxTexture::COLOR_RGBA:
            {
                const int channels = f == RoxRender::RoxTexture::GREYSCALE ? 1 : (f == RoxRender::RoxTexture::COLOR_RGB ? 3 : 4);
                generateTexture<unsigned char>(buf, w, h, channels, p);
            }
            break;

            case RoxRender::RoxTexture::COLOR_R32F:
            case RoxRender::RoxTexture::COLOR_RGB32F:
            case RoxRender::RoxTexture::COLOR_RGBA32F:
            {
                const int channels = f == RoxRender::RoxTexture::COLOR_R32F ? 1 : (f == RoxRender::RoxTexture::COLOR_RGB32F ? 3 : 4);
                generateTexture<float>(buf, w, h, channels, p);
            }
            break;

            default: break;
            }

            t->build(buf.getData(), w, h, f);
            buf.free();
            setNamedValue(m_textures, l.name.c_str(), TexHolder(false, t));
        }
        else if (l.type == "set_target")
        {
            m_op.resize(m_op.size() + 1);
            m_op.back().type = OP_SET_TARGET;
            StringMap::const_iterator it = targets.find(l.name);
            m_op.back().idx = it == targets.end() ? 0 : it->second;
        }
        else if (l.type == "set_texture")
        {
            if (l.values.empty())
                continue;

            int idx = getNamedIdx(m_textures, l.values.front().first.c_str());
            if (idx < 0)
            {
                idx = (int)m_textures.size();
                m_textures.push_back(std::make_pair(l.values.front().first, TexHolder(false, RoxTextureProxy())));
            }

            current_tex[l.name] = idx;
        }
        else if (l.type.compare(0, 5, "clear") == 0)
        {
            OpClear& o = addOp(m_op, m_op_clear, OP_CLEAR);
            o.color = l.type != "clear_depth";
            o.depth = l.type != "clear_color";

            const char* color_value = l.getValue("color");
            if (color_value)
                o.color_value = RoxFormats::vec4FromString(color_value);
            const char* depth_value = l.getValue("depth");
            if (depth_value)
                o.depth_value = (float)std::atof(depth_value);
            else
                o.depth_value = 1.0f;
        }
        else if (l.type == "draw_scene")
        {
            OpDrawScene& o = addOp(m_op, m_op_draw_scene, OP_DRAW_SCENE);
            o.pass = l.name;
            if (l.values.empty())
                continue;

            o.t = RoxTags(l.values.front().first.c_str());
        }
        else if (l.type == "draw_quad")
        {
            m_op.resize(m_op.size() + 1);
            m_op.back().type = OP_DRAW_QUAD;
        }
        else
            log() << "warning: postprocess: unknown operation " << l.type << " in file " << m_shared.getName() << "\n";
    }

    for (int i = 0; i < (int)m_shader_params.size(); ++i)
        updateShaderParam(i);
}

void RoxPostprocess::unload()
{
    unloadInternal();
    m_conditions.clear();
    m_variables.clear();
}

void RoxPostprocess::unloadInternal()
{
    if (m_quad.getRefCount() == 1)
        m_quad->release();
    m_quad.free();
    RoxSceneShared::unload();
    m_textures.clear();
    clearOps();
}

void RoxPostprocess::clearOps()
{
    m_op.clear();
    m_op_clear.clear();
    m_op_draw_scene.clear();
    m_op_set_shader.clear();
    m_op_set_material.clear();

    for (size_t i = 1; i < m_targets.size(); ++i)
    {
        if (m_targets[i].fbo.getRefCount() == 1)
            m_targets[i].fbo->release();
    }
    m_targets.clear();
}

const char* SharedPostprocess::Line::getValue(const char* val_name) const
{
    const int i = getNamedIdx(values, val_name);
    return i < 0 ? 0 : values[i].second.c_str();
}

}
