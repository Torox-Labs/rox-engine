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

#include "RoxRender/RoxRender.h"
#include "RoxScene.h"
#include "RoxShader.h"
#include "RoxTexture.h"

namespace RoxScene
{

class RoxMaterialInternal;
typedef RoxMaterialInternal SharedMaterial;

class RoxMaterialInternal : public RoxSceneShared<SharedMaterial>
{
public:
    static const char* default_pass;

public:
    void set(const char* pass_name = default_pass) const;
    void unset() const;
    void skeletonChanged(const RoxRender::RoxSkeleton* skeleton) const;
    int getParamIdx(const char* name) const;
    int getTextureIdx(const char* semantics) const;
    bool release();

    RoxMaterialInternal() : m_last_set_pass_idx(-1), m_should_rebuild_passes_maps(false) {}

private:
    friend class RoxMaterial;

    typedef RoxMath::Vector4 Param;
    typedef RoxProxy<Param> ParamProxy;

    class ParamArray
    {
    public:
        void setCount(int count) { m_params.resize(count); }
        int getCount() const { return (int)m_params.size(); }
        void set(int idx, const Param& p) { if (idx >= 0 && idx < (int)m_params.size()) m_params[idx] = p; }
        void set(int idx, float f0, float f1 = 0.0f, float f2 = 0.0f, float f3 = 0.0f);
        void set(int idx, const RoxMath::Vector3& v, float w = 0.0f);
        const Param& get(int idx) const;
        Param& get(int idx);
        const float* getBuf() const { return m_params.empty() ? 0 : &m_params[0].x; }
        float* getBuf() { return m_params.empty() ? 0 : &m_params[0].x; }

    private:
        std::vector<Param> m_params;
    };

    typedef RoxProxy<ParamArray> ParamArrayProxy;

    struct ParamHolder
    {
        std::string name;
        ParamProxy p;
        ParamArrayProxy a;

        void applyToShader(const RoxShader& shader, int uniform_idx) const;
    };

    struct MaterialTexture
    {
        std::string semantics;
        RoxTextureProxy proxy;
    };

    class Pass
    {
    public:
        const char* getName() const { return m_name.c_str(); }
        RoxRender::State& getState() { return m_render_state; }
        const RoxRender::State& getState() const { return m_render_state; }
        const RoxShader& getShader() const { return m_shader; }
        void setShader(const RoxShader& shader);
        void setPassParam(const char* name, const Param& value); //overrides material param

    public:
        Pass() : m_shader_changed(false) {}
        Pass(const Pass& p) { *this = p; }
        Pass& operator=(const Pass& p);

    private:
        friend class RoxMaterialInternal;
        friend class RoxMaterial;
        void updateMaps(const RoxMaterialInternal& m) const;
        void updatePassParams();

        std::string m_name;
        RoxRender::State m_render_state;
        RoxShader m_shader;
        mutable bool m_shader_changed;
        mutable std::vector<int> m_uniforms_idxs_map;
        mutable std::vector<int> m_textures_slots_map;

        struct PassParam
        {
            std::string name;
            Param p;
            int uniform_idx;

            PassParam() : uniform_idx(-1) {}
        };

        std::vector<PassParam> m_pass_params;
    };

    int addPass(const char* pass_name);
    int getPassIdx(const char* pass_name) const;
    Pass& getPass(int idx);
    const Pass& getPass(int idx) const;
    void removePass(const char* pass_name);
    void updatePassesMaps() const;

private:
    std::string m_name;
    std::vector<Pass> m_passes;
    mutable int m_last_set_pass_idx;
    mutable bool m_should_rebuild_passes_maps;
    mutable std::vector<ParamHolder> m_params;
    mutable std::vector<MaterialTexture> m_textures;
};

class RoxMaterial
{
public:
    static const char* default_pass;

public:
    typedef RoxMaterialInternal::Param Param;
    typedef RoxMaterialInternal::ParamProxy ParamProxy;
    typedef RoxMaterialInternal::ParamArray ParamArray;
    typedef RoxMaterialInternal::ParamArrayProxy ParamArrayProxy;
    typedef RoxMaterialInternal::Pass Pass;

    bool load(const char* name);
    void unload() { m_internal.release(); }

    const char* getName() const { return internal().m_name.c_str(); }
    void setName(const char* name) { m_internal.m_name.assign(name ? name : ""); }

    int addPass(const char* pass_name) { return m_internal.addPass(pass_name); } //returns existing if already present
    int getPassesCount() const { return (int)m_internal.m_passes.size(); }
    int getPassIdx(const char* pass_name) const { return m_internal.getPassIdx(pass_name); }
    const char* getPassName(int idx) const
    {
        if (idx < 0 || idx >= (int)m_internal.m_passes.size())
            return "";
        return m_internal.m_passes[idx].m_name.c_str();
    }
    Pass& getPass(const char* pass_name) { return m_internal.getPass(m_internal.getPassIdx(pass_name)); }
    const Pass& getPass(const char* pass_name) const { return m_internal.getPass(m_internal.getPassIdx(pass_name)); }
    Pass& getPass(int idx) { return m_internal.getPass(idx); }
    const Pass& getPass(int idx) const { return m_internal.getPass(idx); }
    Pass& getDefaultPass() { return getPass(addPass(default_pass)); } //adds the default pass if it is not present
    void removePass(const char* pass_name) { return m_internal.removePass(pass_name); }

    void setTexture(const char* semantics, const RoxTexture& tex);
    void setTexture(const char* semantics, const RoxTextureProxy& proxy);
    void setTexture(int idx, const RoxTexture& tex);
    void setTexture(int idx, const RoxTextureProxy& proxy);

    int getTexturesCount() const;
    const char* getTextureSemantics(int idx) const;
    int getTextureIdx(const char* semantics) const;
    const RoxTextureProxy& getTexture(int idx) const;
    const RoxTextureProxy& getTexture(const char* semantics) const;

    const char* getParamName(int idx) const;
    int getParamsCount() const;
    int getParamIdx(const char* name) const { return m_internal.getParamIdx(name); }

    void setParam(int idx, float f0, float f1 = 0.0f, float f2 = 0.0f, float f3 = 0.0f);
    void setParam(int idx, const RoxMath::Vector3& v, float w = 0.0f);
    void setParam(int idx, const Param& p);
    void setParam(int idx, const ParamProxy& p);
    void setParamArray(int idx, const ParamArray& a);
    void setParamArray(int idx, const ParamArrayProxy& p);

    void setParam(const char* name, float f0, float f1 = 0.0f, float f2 = 0.0f, float f3 = 0.0f);
    void setParam(const char* name, const RoxMath::Vector3& v, float w = 0.0f);
    void setParam(const char* name, const Param& p);
    void setParam(const char* name, const ParamProxy& p);
    void setParamArray(const char* name, const ParamArray& a);
    void setParamArray(const char* name, const ParamArrayProxy& p);

    const ParamProxy& getParam(int idx) const;
    const ParamArrayProxy& getParamArray(int idx) const;

    const ParamProxy& getParam(const char* name) const;
    const ParamArrayProxy& getParamArray(const char* name) const;

public:
    RoxMaterial() {}
    RoxMaterial(const char* name) { *this = RoxMaterial(); load(name); }

public:
    static void setResourcesPrefix(const char* prefix) { RoxMaterialInternal::setResourcesPrefix(prefix); }
    static void registerLoadFunction(RoxMaterialInternal::LoadFunction function, bool clear_default = true) { RoxMaterialInternal::registerLoadFunction(function, clear_default); }

    //debug purpose
public:
    static void highlightMissingTextures(bool enable);
    static void globalTextureReplace(const char* semantics, const RoxTextureProxy& tex);

public:
    static bool loadText(SharedMaterial& res, ResourceData& data, const char* name);

    const RoxMaterialInternal& internal() const { return m_internal; }

private:
    RoxMaterialInternal m_internal;
};

}
