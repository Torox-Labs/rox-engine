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

#pragma once

#include "RoxScene/RoxMaterial.h"
#include "RoxRender/RoxScreenQuad.h"
#include "RoxRender/RoxFBO.h"
#include "RoxRender/RoxRender.h"
#include "RoxTags.h"

namespace RoxScene
{

struct SharedPostprocess
{
    struct Line
    {
        std::string type, name;
        std::vector<std::pair<std::string, std::string> > values;

        const char* getValue(const char* n) const;
    };

    std::vector<Line> lines;

    bool release() { lines.clear(); return true; }
};

class RoxPostprocess : public RoxSceneShared<SharedPostprocess>
{
private:
    virtual void drawScene(const char* pass, const RoxTags& t) {}

public:
    bool load(const char* name);
    void unload();

public:
    bool build(const char* text);

public:
    void resize(unsigned int width, unsigned int height);
    void draw(int dt);

public:
    void setCondition(const char* condition, bool value);
    bool getCondition(const char* condition) const;
    void clearConditions();

    void setVariable(const char* name, float value);
    float getVariable(const char* name) const;

    void setTexture(const char* name, const RoxTextureProxy& tex);
    const RoxTextureProxy& getTexture(const char* name) const;

    void setShaderParam(const char* name, const RoxMath::Vector4& value);
    const RoxMath::Vector4& getShaderParam(const char* name) const;

public:
    unsigned int getWidth() const { return m_width; }
    unsigned int getHeight() const { return m_height; }

public:
    RoxPostprocess() : m_width(0), m_height(0), m_auto_resize(true) {}
    ~RoxPostprocess() { unload(); }

public:
    static bool loadText(SharedPostprocess& res, ResourceData& data, const char* name);

private:
    void update();
    void updateShaderParam(int idx);
    void clearOps();
    void unloadInternal();

private:
    unsigned int m_width, m_height;
    bool m_auto_resize;
    RoxMemory::RoxSharedPtr<RoxRender::RoxScreenQuad> m_quad;

    struct TexHolder
    {
        bool user_set;
        RoxTextureProxy tex;
        TexHolder() : user_set(false) {}
        TexHolder(bool u, const RoxTextureProxy& t) : user_set(u), tex(t) {}
    };

    std::vector<std::pair<std::string, bool> > m_conditions;
    std::vector<std::pair<std::string, float> > m_variables;
    std::vector<std::pair<std::string, TexHolder> > m_textures;
    std::vector<std::pair<std::string, RoxMath::Vector4> > m_shader_params;

    enum OpTypes
    {
        OP_SET_TARGET,
        OP_SET_TEXTURE,
        OP_SET_SHADER,
        OP_SET_MATERIAL,
        OP_CLEAR,
        OP_DRAW_SCENE,
        OP_DRAW_QUAD
    };

    struct Op
    {
        OpTypes type;
        size_t idx;
    };
    std::vector<Op> m_op;

    struct OpDrawScene
    {
        std::string pass;
        RoxTags t;
    };
    std::vector<OpDrawScene> m_op_draw_scene;

    struct OpClear
    {
        bool color, depth;
        RoxMath::Vector4 color_value;
        float depth_value;
    };
    std::vector<OpClear> m_op_clear;

    struct OpSetShader
    {
        RoxShader sh;
        std::vector<int> params_map;
        std::vector<std::pair<int, RoxMath::Vector4> > params;
    };
    std::vector<OpSetShader> m_op_set_shader;

    struct OpSetMaterial
    {
        RoxMaterial mat;
        std::vector<int> params_map;
        std::vector<std::pair<int, RoxMath::Vector4> > params;
    };
    std::vector<OpSetMaterial> m_op_set_material;

    struct OpSetTexture
    {
        size_t tex_idx;
        int layer;
    };
    std::vector<OpSetTexture> m_op_set_texture;

    struct OpTarget
    {
        RoxProxy<RoxRender::RoxFBO> fbo;
        RoxRender::Rectangle rect;
        int color_idx, depth_idx;
        int samples;

        OpTarget() : color_idx(-1), depth_idx(-1), samples(1) {}
    };
    std::vector<OpTarget> m_targets;
};

}
