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
#include "RoxMaterial.h"
#include "RoxFormats/RoxMathExprParser.h"
#include "RoxTransform.h"
#include "RoxRender/RoxVBO.h"

namespace RoxScene
{

struct SharedParticles
{
    struct Bind { short from, to; };
    typedef std::vector<Bind> VarBinds;
    typedef std::vector<float> Vars;

    struct ShBind { short from; unsigned char to_idx, to_swizzle; };
    typedef std::vector<ShBind> ShBinds;

    struct PrmBind { unsigned char from, from_swizzle; short to_idx; };
    typedef std::vector<PrmBind> PrmBinds;

    struct Param
    {
        std::string id, name;
        RoxMath::Vector4 value;
    };

    std::vector<Param> params;

    struct Tex
    {
        std::string id, name;
        RoxTextureProxy value;
    };

    std::vector<Tex> textures;

    typedef std::vector<std::pair<float, RoxMath::Vector4> > CurvePoints;

    struct Curve
    {
        std::string id, name;
        CurvePoints points;
        static const int samples_count = 128;
        RoxMath::Vector4 samples[samples_count];

        void sample(const CurvePoints& pts);
    };

    std::vector<Curve> curves;

    struct Expression
    {
        short inout_idx;
        short bind_offset, bind_count;
        mutable RoxFormats::RoxMathExprParser expr; //ToDo
    };

    struct Function
    {
        std::string id;
        std::vector<std::string> in_out;
        std::vector<Expression> expressions;
        VarBinds binds;
        PrmBinds param_binds;

        short getInoutIdx(const char* name) const;
        void updateBinds(const std::vector<Param>& prms);
        void calculate(float* inout_buf) const; //inout_buf size must be equal in_out.size()
        static void link(const Function& from, const Function& to, VarBinds& bnds, const char* prefix = "");
        static void link(const Function& from, const RoxMaterial& to, ShBinds& bnds);
        static void updateIn(const float* buf_from, float* buf_to, const VarBinds& bnds);
    };

    std::vector<Function> functions;

    short findFunction(const char* id) const;

    struct Particle
    {
        std::string name;
        RoxMaterial mat;
        mutable std::vector<RoxMaterial::ParamArrayProxy> params; //ToDo
        short init, update;
        short sort_key_offset;
        bool sort_ascending;

        RoxRender::RoxVBO mesh;
        short prim_count;
        short element_per_prim;
        bool prim_looped;

        VarBinds init_update_binds;
        ShBinds update_sh_binds;

        void initMeshPoints(int count);
        void initMeshQuads(int count);
        void initMeshQuadStrip(int count);
        void initMeshLine(int count);

        Particle() : init(-1), update(-1), sort_key_offset(-1), sort_ascending(false),
                     prim_count(0), element_per_prim(0), prim_looped(false) {}
    };

    std::vector<Particle> particles;

    struct EmitterParticleBind
    {
        VarBinds init;
        VarBinds update;
    };

    struct Emitter
    {
        std::string id;
        short init, update;
        unsigned short fixed_fps;

        VarBinds init_update_binds;
        std::vector<EmitterParticleBind> particle_binds;

        Emitter() : init(-1), update(-1), fixed_fps(0) {}
    };

    std::vector<Emitter> emitters;

    struct EmitterBind
    {
        short from, to;
        VarBinds init_binds;
        VarBinds update_binds;
    };

    std::vector<short> spawn;

    bool release()
    {
        for (size_t i = 0; i < particles.size(); ++i)
            particles[i].mesh.release();

        params.clear();
        textures.clear();
        curves.clear();
        functions.clear();
        particles.clear();
        emitters.clear();
        spawn.clear();

        return true;
    }
};

class RoxParticles : public RoxSceneShared<SharedParticles>
{
public:
    bool load(const char* name);
    void unload();

public:
    void create(const SharedParticles& res);

public:
    void resetTime();
    void update(unsigned int dt);
    void draw(const char* pass_name = RoxMaterial::default_pass) const;

public:
    void setPos(const RoxMath::Vector3& pos) { m_transform.setPos(pos); }
    void setRot(const RoxMath::Quaternion& rot) { m_transform.setRot(rot); }
    void setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll);
    void setScale(float s) { m_transform.setScale(s, s, s); }
    void setScale(const RoxMath::Vector3& s) { m_transform.setScale(s.x, s.y, s.z); }

public:
    const RoxMath::Vector3& getPos() const { return m_transform.getPos(); }
    const RoxMath::Quaternion& getRot() const { return m_transform.getRot(); }
    const RoxMath::Vector3& getScale() const { return m_transform.getScale(); }

public:
    void spawn(const char* emitter_id);

public:
    int getParamsCount() const;
    const char* getParamName(int idx) const;
    const char* getParamId(int idx) const;
    int getParamIdx(const char* name) const;

    void setParam(int idx, float f0, float f1 = 0.0f, float f2 = 0.0f, float f3 = 0.0f);
    void setParam(int idx, const RoxMath::Vector3& v, float w = 0.0f);
    void setParam(int idx, const RoxMath::Vector4& v);

    void setParam(const char* name, float f0, float f1 = 0.0f, float f2 = 0.0f, float f3 = 0.0f);
    void setParam(const char* name, const RoxMath::Vector3& v, float w = 0.0f);
    void setParam(const char* name, const RoxMath::Vector4& v);

    const RoxMath::Vector4& getParam(int idx) const;
    const RoxMath::Vector4& getParam(const char* name) const;

public:
    int getTexturesCount() const;
    const char* getTextureName(int idx) const;
    const char* getTextureId(int idx) const;
    int getTextureIdx(const char* name) const;

public:
    unsigned int getCount() const;

public:
    RoxParticles() : m_time(0), m_need_update_params(false) {}
    RoxParticles(const char* name) : m_time(0), m_need_update_params(false) { *this = RoxParticles(); load(name); }

public:
    static bool loadText(SharedParticles& res, ResourceData& data, const char* name);

private:
    void init();
    const SharedParticles::Function& getFunction(int idx);
    int findEmitterEmitterBind(int from, int to);
    void updateParams(float* buf_to, const SharedParticles::PrmBinds& binds) const;

    void emitParticle(short emitter_idx, short particle_idx, int count);
    void spawn(short emitter_type, int count, short parent = -1);

private:
    unsigned int m_time;
    RoxTransform m_transform;

    struct Emitter
    {
        bool dead;
        short type;
        short parent, parent_bind;
        std::vector<float> init_buf;
        std::vector<float> update_buf;

        unsigned int ref_count;
        unsigned int last_update_time;

        Emitter() : dead(false), type(0), parent(-1), parent_bind(-1), ref_count(0), last_update_time(0) {}
    };

    std::vector<Emitter> m_emitters;

    struct Particle
    {
        std::vector<float> init_buf;
        unsigned int update_buf_size;
        unsigned int count;
        std::vector<float> update_bufs;
        std::vector<short> parent_emitters;
    };

    std::vector<Particle> m_particles;

    struct SpawnEmitter { short type, count, parent; };
    std::vector<SpawnEmitter> m_spawn_emitters;

    std::vector<SharedParticles::EmitterBind> m_emitter_emitter_binds;

    std::vector<RoxMath::Vector4> m_params;
    std::vector<RoxTextureProxy> m_textures;
    bool m_need_update_params;

    RoxMath::Vector3 m_local_cam_pos;

private:
    static void timeFunc(float* a, float* r);
    static void getDtFunc(float* a, float* r);
    static void emitFunc(float* a, float* r);
    static void spawnFunc(float* a, float* r);
    static void curveFunc(float* a, float* r);
    static void printFunc(float* a, float* r);
    static void dieIfFunc(float* a, float* r);
    static void distToCamFunc(float* a, float* r);
    static void fadeFunc(float* a, float* r);

private:
    static RoxParticles* m_curr_particles;
    static bool m_curr_want_die;
    static bool m_in_emitter_init;
    static short m_curr_emitter_idx;
    static float m_dt;
};

}
