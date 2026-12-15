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

#include "RoxSharedResources.h"
#include "RoxRender/RoxShader.h"
#include "RoxRender/RoxSkeleton.h"
#include "RoxRender/RoxTexture.h"
#include "RoxMath/RoxVector.h"
#include "RoxMemory/RoxOptional.h"

namespace RoxScene
{

struct SharedShader
{
    RoxRender::RoxShader shdr;

    std::vector<std::string> samplers;

    enum PredefinedValues
    {
        CAMERA_POS = 0,
        CAMERA_ROT,
        CAMERA_DIR,
        BONES_POS,
        BONES_POS_TR,
        BONES_ROT,
        BONES_ROT_TR,
        BONES_POS_TEX,
        BONES_POS_TR_TEX,
        BONES_ROT_TEX,
        VIEWPORT,
        MODEL_POS,
        MODEL_ROT,
        MODEL_SCALE,

        PREDEFINES_COUNT
    };

    enum TransformType
    {
        NONE,
        LOCAL,
        LOCAL_ROT,
        LOCAL_ROT_SCALE
    };

    struct Predefined
    {
        PredefinedValues type;
        int location;
        TransformType transform;

        Predefined() : type(CAMERA_POS), location(-1), transform(NONE) {}
    };

    std::vector<Predefined> predefines;

    struct Uniform
    {
        std::string name;
        int location;
        TransformType transform;
        RoxMath::Vector4 default_value;

        Uniform() : location(-1), transform(NONE) {}
    };

    std::vector<Uniform> uniforms;

    SharedShader() : last_skeleton_pos(0), last_skeleton_rot(0) {}

    bool release()
    {
        shdr.release();
        predefines.clear();
        uniforms.clear();
        samplers.clear();
        if (texture_buffers.isValid())
        {
            texture_buffers->skeleton_pos_texture.release();
            texture_buffers->skeleton_rot_texture.release();
            texture_buffers.free();
        }
        last_skeleton_pos = last_skeleton_rot = 0;
        return true;
    }

    struct TextureBuffers
    {
        unsigned int skeleton_pos_max_count;
        unsigned int skeleton_rot_max_count;
        RoxRender::RoxTexture skeleton_pos_texture;
        RoxRender::RoxTexture skeleton_rot_texture;
        const RoxRender::RoxSkeleton* last_skeleton_pos_texture;
        const RoxRender::RoxSkeleton* last_skeleton_rot_texture;

        TextureBuffers() : skeleton_pos_max_count(0), skeleton_rot_max_count(0),
                           last_skeleton_pos_texture(0), last_skeleton_rot_texture(0) {}
    };

    mutable RoxMemory::RoxOptional<TextureBuffers> texture_buffers;

    //cache
    mutable const RoxRender::RoxSkeleton* last_skeleton_pos;
    mutable const RoxRender::RoxSkeleton* last_skeleton_rot;
};

class RoxShaderInternal : public RoxSceneShared<SharedShader>
{
public:
    void set() const;
    static void unset() { RoxRender::RoxShader::unbind(); }

    static void setSkeleton(const RoxRender::RoxSkeleton* skeleton) { m_skeleton = skeleton; }
    void resetSkeleton() { if (!m_shared.isValid()) return; m_shared->last_skeleton_pos = 0; m_shared->last_skeleton_rot = 0; }
    void skeletonChanged(const RoxRender::RoxSkeleton* skeleton) const;

public:
    int getTextureSlot(const char* semantic) const;
    const char* getTextureSemantics(int slot) const;
    int getTextureSlotsCount() const;

public:
    int getUniformsCount() const;
    int getUniformIdx(const char* name) const;
    const SharedShader::Uniform& getUniform(int idx) const;
    RoxRender::RoxShader::UNIFORM_TYPE getUniformType(int idx) const;
    unsigned int getUniformArraySize(int idx) const;
    void setUniformValue(int idx, float f0, float f1, float f2, float f3) const;
    void setUniform4Array(int idx, const float* array, unsigned int count) const;

private:
    static const RoxRender::RoxSkeleton* m_skeleton;
};

class RoxShader
{
public:
    bool load(const char* name);
    void unload();

public:
    void create(const SharedShader& res);
    bool build(const char* code_text);

public:
    static void setResourcesPrefix(const char* prefix) { RoxShaderInternal::setResourcesPrefix(prefix); }
    static void registerLoadFunction(RoxShaderInternal::LoadFunction function, bool clear_default = true) { RoxShaderInternal::registerLoadFunction(function, clear_default); }

public:
    const char* getName() const { return m_internal.getName(); }

public:
    RoxShader() {}
    RoxShader(const char* name) { *this = RoxShader(); load(name); }
    ~RoxShader() { unload(); }

public:
    static bool loadRsh(SharedShader& res, ResourceData& data, const char* name);
    static bool loadRoxShader(SharedShader& res, ResourceData& data, const char* name);

public:
    const RoxShaderInternal& internal() const { return m_internal; }

private:
    RoxShaderInternal m_internal;
};

}
