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

#include "RoxParticles.h"
#include "RoxCamera.h"
#include "RoxFormats/RoxTextParser.h"
#include "RoxFormats/RoxStringConvert.h"
#include "RoxMath/RoxConstants.h"
#include "RoxMemory/RoxInvalidObject.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <list>
#include <map>

namespace RoxScene
{

bool RoxParticles::load(const char* name)
{
    defaultLoadFunction(loadText);
    if (!RoxSceneShared::load(name))
        return false;

    init();
    return true;
}

void RoxParticles::unload()
{
    RoxSceneShared::unload();
    m_emitters.clear();
    m_params.clear();
    m_textures.clear();
    m_particles.clear();
}

void RoxParticles::create(const SharedParticles& res)
{
    RoxSceneShared::create(res);
    init();
}

void RoxParticles::init()
{
    m_emitter_emitter_binds.clear();

    m_params.resize(m_shared->params.size());
    for (int i = 0; i < getParamsCount(); ++i)
        m_params[i] = m_shared->params[i].value;

    m_textures.resize(m_shared->textures.size());
    for (int i = 0; i < getTexturesCount(); ++i)
        m_textures[i] = m_shared->textures[i].value;

    m_particles.resize(m_shared->particles.size());
    for (int i = 0; i < (int)m_particles.size(); ++i)
    {
        const SharedParticles::Particle& p = m_shared->particles[i];
        m_particles[i].init_buf.resize(getFunction(p.init).in_out.size());
        m_particles[i].update_buf_size = (unsigned int)getFunction(p.update).in_out.size();
    }

    resetTime();
}

void RoxParticles::resetTime()
{
    m_time = 0;
    m_emitters.clear();

    for (int i = 0; i < (int)m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        p.count = 0;
        p.update_bufs.clear();
        if (!p.init_buf.empty())
            std::memset(&p.init_buf[0], 0, p.init_buf.size() * sizeof(p.init_buf[0]));
    }

    if (!m_shared.isValid())
        return;

    m_curr_particles = this;
    for (int i = 0; i < (int)m_shared->spawn.size(); ++i)
        spawn(m_shared->spawn[i], 1);
}

void RoxParticles::update(unsigned int dt)
{
    if (dt > 1000)
        dt = 1000;

    m_local_cam_pos = m_transform.inverseTransform(getCamera().getPos());

    m_curr_particles = this;
    m_time += dt;
    m_dt = dt * 0.001f;

    if (m_need_update_params)
    {
        for (m_curr_emitter_idx = 0; m_curr_emitter_idx < (int)m_emitters.size(); ++m_curr_emitter_idx)
        {
            Emitter& e = m_emitters[m_curr_emitter_idx];
            const SharedParticles::Emitter& se = m_shared->emitters[e.type];
            updateParams(&e.update_buf[0], getFunction(se.update).param_binds);
        }

        m_need_update_params = false;
    }

    for (int i = 0; i < (int)m_spawn_emitters.size(); ++i)
        spawn(m_spawn_emitters[i].type, m_spawn_emitters[i].count, m_spawn_emitters[i].parent);
    m_spawn_emitters.clear();

    for (m_curr_emitter_idx = 0; m_curr_emitter_idx < (int)m_emitters.size(); ++m_curr_emitter_idx)
    {
        Emitter& e = m_emitters[m_curr_emitter_idx];
        const SharedParticles::Emitter& se = m_shared->emitters[e.type];
        m_curr_want_die = false;
        float* update_buf = &e.update_buf[0];

        if (e.dead)
            continue;

        if (e.parent >= 0)
        {
            const Emitter& pe = m_emitters[e.parent];
            SharedParticles::Function::updateIn(&pe.update_buf[0], update_buf, m_emitter_emitter_binds[e.parent_bind].update_binds);
        }

        if (se.fixed_fps > 0)
        {
            unsigned int frame_time = 1000 / se.fixed_fps;
            int update_count = int((m_time - e.last_update_time) / frame_time);
            if (update_count > 0)
            {
                unsigned int restore_time = m_time;
                float restore_dt = m_dt;
                m_time = e.last_update_time;
                m_dt = frame_time * 0.001f;
                for (int u = 0; u < update_count && !e.dead; ++u)
                {
                    m_time += frame_time;
                    getFunction(se.update).calculate(update_buf);
                    e.dead = m_curr_want_die;
                }
                e.last_update_time = m_time;
                m_time = restore_time;
                m_dt = restore_dt;
            }
        }
        else
        {
            getFunction(se.update).calculate(update_buf);
            e.dead = m_curr_want_die;
        }
    }

    for (int i = 0; i < (int)m_particles.size(); ++i)
    {
        const SharedParticles::Particle& sp = m_shared->particles[i];
        Particle& p = m_particles[i];

        for (unsigned int j = 0; j < p.count;)
        {
            m_curr_want_die = false;

            Emitter& e = m_emitters[p.parent_emitters[j]];
            const SharedParticles::Emitter& se = m_shared->emitters[e.type];

            float* part_update_buf = &p.update_bufs[j * p.update_buf_size];
            SharedParticles::Function::updateIn(&e.update_buf[0], part_update_buf, se.particle_binds[i].update);
            getFunction(sp.update).calculate(part_update_buf);

            if (m_curr_want_die)
            {
                --p.count;
                --e.ref_count;
                if (j >= p.count)
                    break;

                std::memcpy(part_update_buf, &p.update_bufs[p.count * p.update_buf_size], p.update_buf_size * sizeof(float));
                p.parent_emitters[j] = p.parent_emitters[p.count];
            }
            else
                ++j;
        }

        if (sp.sort_key_offset >= 0 && p.count > 1)
        {
            float* part_update_buf = &p.update_bufs[0] + p.update_buf_size;
            for (unsigned int s_i = 1; s_i < p.count; ++s_i, part_update_buf += p.update_buf_size)
            {
                float* buf = part_update_buf;
                for (unsigned int s_j = s_i; s_j > 0; --s_j, buf -= p.update_buf_size)
                {
                    float* buf2 = buf - p.update_buf_size;
                    if ((buf[sp.sort_key_offset] <= buf2[sp.sort_key_offset]) ^ sp.sort_ascending)
                        break;

                    for (unsigned int k = 0; k < p.update_buf_size; ++k)
                        std::swap(buf[k], buf2[k]);
                    std::swap(p.parent_emitters[s_j], p.parent_emitters[s_j - 1]);
                }
            }
        }
    }

    for (int i = 0; i < (int)m_emitters.size();)
    {
        if (m_emitters[i].dead && m_emitters[i].ref_count == 0)
        {
            if (m_emitters[i].parent >= 0)
                --m_emitters[m_emitters[i].parent].ref_count;
            m_emitters.erase(m_emitters.begin() + i);
            for (int j = 0; j < (int)m_particles.size(); ++j)
            {
                Particle& p = m_particles[j];
                for (int k = 0; k < (int)m_particles[j].count; ++k)
                {
                    if (p.parent_emitters[k] > i)
                        --p.parent_emitters[k];
                }
            }

            for (int j = 0; j < (int)m_emitters.size(); ++j)
            {
                if (m_emitters[j].parent > i)
                    --m_emitters[j].parent;
            }
        }
        else
            ++i;
    }
}

void RoxParticles::draw(const char* pass_name) const
{
    for (int i = 0; i < (int)m_particles.size(); ++i)
    {
        const SharedParticles::Particle& sp = m_shared->particles[i];
        if (sp.mat.getPassIdx(pass_name) < 0)
            continue;

        const Particle& p = m_particles[i];
        if (!p.count)
            continue;

        const float* part_update_buf = &p.update_bufs[0];
        int current = 0;

        RoxTransform::set(m_transform);
        sp.mesh.bind();

        static std::vector<float*> params;
        params.resize(sp.params.size());
        for (size_t p_idx = 0; p_idx < sp.params.size(); ++p_idx)
            params[p_idx] = sp.params[p_idx]->getBuf();

        for (unsigned int j = 0; j < p.count; ++j, part_update_buf += p.update_buf_size)
        {
            const int current_pidx = current * 4;
            for (int k = 0; k < (int)sp.update_sh_binds.size(); ++k)
            {
                const SharedParticles::ShBind& b = sp.update_sh_binds[k];
                if (current >= sp.params[b.to_idx]->getCount()) //ToDo: separate update uniform param binds
                    continue;

                params[b.to_idx][current_pidx + b.to_swizzle] = part_update_buf[b.from];
            }

            if (++current >= sp.prim_count)
            {
                sp.mat.internal().set(pass_name);
                sp.mesh.draw(current * sp.element_per_prim);
                sp.mat.internal().unset();
                current = 0;

                if (sp.prim_looped)
                {
                    for (int k = 0; k < (int)sp.update_sh_binds.size(); ++k)
                    {
                        const SharedParticles::ShBind& b = sp.update_sh_binds[k];
                        if (current >= sp.params[b.to_idx]->getCount()) //ToDo: separate update uniform param binds
                            continue;

                        params[b.to_idx][b.to_swizzle] = part_update_buf[b.from];
                    }
                    ++current;
                }
            }
        }

        if (current > 0)
        {
            sp.mat.internal().set(pass_name);
            sp.mesh.draw(current * sp.element_per_prim);
            sp.mat.internal().unset();
        }

        sp.mesh.unbind();
    }
}

void RoxParticles::emitParticle(short emitter_idx, short particle_idx, int count)
{
    if (count < 1)
        return;

    if (emitter_idx < 0 || emitter_idx >= (short)m_emitters.size())
        return;

    if (particle_idx < 0 || particle_idx >= (short)m_particles.size())
        return;

    Emitter& e = m_emitters[emitter_idx];
    const SharedParticles::Emitter& se = m_shared->emitters[e.type];

    if (m_in_emitter_init && !e.init_buf.empty())
        SharedParticles::Function::updateIn(&e.init_buf[0], &e.update_buf[0], se.init_update_binds);

    Particle& p = m_particles[particle_idx];
    const SharedParticles::Particle& sp = m_shared->particles[particle_idx];
    if (!p.update_buf_size)
        return;

    p.update_bufs.resize((p.count + count) * p.update_buf_size, 0.0f);
    p.parent_emitters.resize(p.count + count);

    float* part_init_buf = p.init_buf.empty() ? 0 : &p.init_buf[0];
    float* part_update_buf = &p.update_bufs[p.count * p.update_buf_size];
    const float* update_buf = &e.update_buf[0];

    for (int i = 0; i < count; ++i, part_update_buf += p.update_buf_size)
    {
        updateParams(part_init_buf, getFunction(sp.init).param_binds);
        SharedParticles::Function::updateIn(update_buf, part_init_buf, se.particle_binds[particle_idx].init);
        getFunction(sp.init).calculate(part_init_buf);
        SharedParticles::Function::updateIn(part_init_buf, part_update_buf, sp.init_update_binds);
        p.parent_emitters[p.count + i] = emitter_idx;
    }

    p.count += count;
    e.ref_count += count;
}

void RoxParticles::spawn(short emitter_type, int count, short parent)
{
    if (count < 1)
        return;

    if (emitter_type < 0 || emitter_type >= (short)m_shared->emitters.size())
        return;

    const int curr_count = (short)m_emitters.size();
    m_emitters.resize(curr_count + count);

    const short curr = m_curr_emitter_idx;
    for (m_curr_emitter_idx = curr_count; m_curr_emitter_idx < (short)m_emitters.size(); ++m_curr_emitter_idx)
    {
        Emitter& e = m_emitters[m_curr_emitter_idx];
        e.type = emitter_type;
        e.last_update_time = m_time;
        const SharedParticles::Emitter& se = m_shared->emitters[e.type];

        e.init_buf.resize(getFunction(se.init).in_out.size());
        e.update_buf.resize(getFunction(se.update).in_out.size());
        if (e.update_buf.empty())
            e.update_buf.resize(1); //removes unnecessary checks

        float* init_buf = e.init_buf.empty() ? 0 : &e.init_buf[0];

        updateParams(init_buf, getFunction(se.init).param_binds);
        updateParams(&e.update_buf[0], getFunction(se.update).param_binds);

        if (parent >= 0)
        {
            ++m_emitters[parent].ref_count;
            e.parent = parent;
            const Emitter& pe = m_emitters[parent];
            e.parent_bind = findEmitterEmitterBind(pe.type, e.type);
            if (e.parent_bind < 0)
            {
                e.parent_bind = (short)m_emitter_emitter_binds.size();
                m_emitter_emitter_binds.resize(e.parent_bind + 1);
                m_emitter_emitter_binds.back().from = pe.type;
                m_emitter_emitter_binds.back().to = e.type;
                const SharedParticles::Function& f = getFunction(m_shared->emitters[pe.type].update);
                SharedParticles::Function::link(f, getFunction(se.init), m_emitter_emitter_binds.back().init_binds, "parent.");
                SharedParticles::Function::link(f, getFunction(se.update), m_emitter_emitter_binds.back().update_binds, "parent.");
            }

            SharedParticles::Function::updateIn(&pe.update_buf[0], init_buf, m_emitter_emitter_binds[e.parent_bind].init_binds);
        }

        m_in_emitter_init = true;
        getFunction(se.init).calculate(init_buf);
        m_in_emitter_init = false;
        SharedParticles::Function::updateIn(init_buf, &e.update_buf[0], se.init_update_binds);
    }

    m_curr_emitter_idx = curr;
}

void RoxParticles::spawn(const char* emitter_id)
{
    if (!emitter_id || !m_shared.isValid())
        return;

    for (int i = 0; i < (int)m_shared->emitters.size(); ++i)
    {
        if (m_shared->emitters[i].id != emitter_id)
            continue;

        spawn(i, 1, -1);
        return;
    }
}

void RoxParticles::setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll)
{
    m_transform.setRot(yaw, pitch, roll);
}

template<typename t>
int getIdxById(const t& array, std::string id)
{
    for (int i = 0; i < (int)array.size(); ++i)
    {
        if (array[i].id == id)
            return i;
    }
    return -1;
}

template<typename t>
int addIdxById(t& array, std::string id)
{
    int idx = getIdxById(array, id);
    if (idx < 0)
    {
        idx = (int)array.size();
        array.resize(array.size() + 1);
        array.back().id = id;
    }
    return idx;
}

const char* RoxParticles::getParamName(int idx) const
{
    if (!m_shared.isValid())
        return 0;

    if (idx < 0 || idx >= getParamsCount())
        return 0;

    return m_shared->params[idx].name.c_str();
}

const char* RoxParticles::getParamId(int idx) const
{
    if (!m_shared.isValid())
        return 0;

    if (idx < 0 || idx >= getParamsCount())
        return 0;

    return m_shared->params[idx].id.c_str();
}

int RoxParticles::getParamsCount() const
{
    return (int)m_params.size();
}

int RoxParticles::getParamIdx(const char* name) const
{
    if (!name || !m_shared.isValid())
        return -1;

    const int idx = getIdxById(m_shared->params, name);
    if (idx >= 0)
        return idx;

    for (int i = 0; i < (int)m_shared->params.size(); ++i)
    {
        if (m_shared->params[i].name == name)
            return i;
    }

    return -1;
}

void RoxParticles::setParam(int idx, float f0, float f1, float f2, float f3)
{
    setParam(idx, RoxMath::Vector4(f0, f1, f2, f3));
}

void RoxParticles::setParam(int idx, const RoxMath::Vector3& v, float w)
{
    setParam(idx, RoxMath::Vector4(v, w));
}

void RoxParticles::setParam(int idx, const RoxMath::Vector4& p)
{
    if (idx < 0 || idx >= getParamsCount())
        return;

    if ((m_params[idx] - p).lengthSq() > 0.001f)
        m_need_update_params = true;

    m_params[idx] = p;
}

void RoxParticles::setParam(const char* name, float f0, float f1, float f2, float f3)
{
    setParam(getParamIdx(name), f0, f1, f2, f3);
}

void RoxParticles::setParam(const char* name, const RoxMath::Vector3& v, float w)
{
    setParam(getParamIdx(name), v, w);
}

void RoxParticles::setParam(const char* name, const RoxMath::Vector4& v)
{
    setParam(getParamIdx(name), v);
}

const RoxMath::Vector4& RoxParticles::getParam(int idx) const
{
    if (idx < 0 || idx >= getParamsCount())
        return RoxMemory::invalidObject<RoxMath::Vector4>();

    return m_params[idx];
}

const RoxMath::Vector4& RoxParticles::getParam(const char* name) const
{
    return getParam(getParamIdx(name));
}

unsigned int RoxParticles::getCount() const
{
    unsigned int count = 0;
    for (int i = 0; i < (int)m_particles.size(); ++i)
        count += m_particles[i].count;

    return count;
}

int RoxParticles::getTexturesCount() const
{
    return (int)m_textures.size();
}

const char* RoxParticles::getTextureName(int idx) const
{
    if (!m_shared.isValid())
        return 0;

    if (idx < 0 || idx >= getTexturesCount())
        return 0;

    return m_shared->textures[idx].name.c_str();
}

const char* RoxParticles::getTextureId(int idx) const
{
    if (!m_shared.isValid())
        return 0;

    if (idx < 0 || idx >= getTexturesCount())
        return 0;

    return m_shared->textures[idx].id.c_str();
}

int RoxParticles::getTextureIdx(const char* name) const
{
    if (!name || !m_shared.isValid())
        return -1;

    const int idx = getIdxById(m_shared->textures, name);
    if (idx >= 0)
        return idx;

    for (int i = 0; i < (int)m_shared->textures.size(); ++i)
    {
        if (m_shared->textures[i].name == name)
            return i;
    }

    return -1;
}

int RoxParticles::findEmitterEmitterBind(int from, int to)
{
    for (int i = 0; i < (int)m_emitter_emitter_binds.size(); ++i)
    {
        if (m_emitter_emitter_binds[i].from == from && m_emitter_emitter_binds[i].to == to)
            return i;
    }

    return -1;
}

const SharedParticles::Function& RoxParticles::getFunction(int idx)
{
    if (!m_shared.isValid() || idx < 0)
        return RoxMemory::invalidObject<SharedParticles::Function>();

    return m_shared->functions[idx];
}

short SharedParticles::findFunction(const char* id) const
{
    if (!id || !id[0] || functions.empty())
        return -1;

    return getIdxById(functions, id);
}

void SharedParticles::Particle::initMeshPoints(int count)
{
    mesh.release();

    prim_count = count;
    element_per_prim = 1;
    prim_looped = false;

    if (count <= 0)
        return;

    //Note: 1-dimensional positions cause gl to crash

    std::vector<float> verts(prim_count * 2);
    for (int i = 0; i < prim_count; ++i)
        verts[i * 2] = float(i);

    mesh.setVertices(0, 2);
    mesh.setElementType(RoxRender::RoxVBO::POINTS);
    mesh.setVertexData(&verts[0], sizeof(float) * 2, (unsigned int)prim_count);
}

void SharedParticles::Particle::initMeshLine(int count)
{
    initMeshPoints(count);
    prim_looped = true;
    mesh.setElementType(RoxRender::RoxVBO::LINE_STRIP);
}

namespace { struct QuadVert { float x, y, i, u, v; }; }

void SharedParticles::Particle::initMeshQuads(int count)
{
    mesh.release();

    prim_count = count;
    element_per_prim = 6;
    prim_looped = false;

    if (count <= 0)
        return;

    std::vector<QuadVert> verts(prim_count * 4);
    std::vector<unsigned short> inds(prim_count * 6);

    for (int i = 0, v = 0, idx = 0; i < prim_count * 6; i += 6, v += 4, ++idx)
    {
        for (int j = 0; j < 4; ++j)
        {
            QuadVert& vert = verts[v + j];

            vert.x = j > 1 ? -1.0f : 1.0f;
            vert.y = j % 2 ? 1.0f : -1.0f;
            vert.u = 0.5f * (vert.x + 1.0f);
            vert.v = 0.5f * (vert.y + 1.0f);
            vert.i = float(idx);
        }

        const short quad_inds[] = {0, 1, 2, 2, 1, 3};
        for (int j = 0; j < 6; ++j)
            inds[i + j] = v + quad_inds[j];
    }

    mesh.setTexCoord(0, sizeof(float) * 3, 2);
    mesh.setVertexData(&verts[0], sizeof(QuadVert), (unsigned int)verts.size());
    mesh.setIndexData(&inds[0], RoxRender::RoxVBO::INDEX_2D, (unsigned int)inds.size());
}

void SharedParticles::Particle::initMeshQuadStrip(int count)
{
    mesh.release();

    prim_count = count;
    element_per_prim = 2;
    prim_looped = true;

    if (count <= 0)
        return;

    std::vector<RoxMath::Vector2> verts(count * 2);
    for (int i = 0; i < count * 2; ++i)
        verts[i].set(i % 2 ? -1.0f : 1.0f, float(i / 2));

    mesh.setVertices(0, 2);
    mesh.setElementType(RoxRender::RoxVBO::TRIANGLE_STRIP);
    mesh.setVertexData(&verts[0], sizeof(RoxMath::Vector2), (unsigned int)verts.size());
}

short SharedParticles::Function::getInoutIdx(const char* name) const
{
    if (!name)
        return -1;

    for (short i = 0; i < (short)in_out.size(); ++i)
    {
        if (in_out[i] == name)
            return i;
    }
    return -1;
}

int getSwizzle(const std::string& name, unsigned char (&swizzle_indices)[4])
{
    const size_t dot = name.rfind('.');
    const int count = int(name.length() - dot - 1);
    if (dot == std::string::npos || count > 4)
        return 0;

    std::memset(swizzle_indices, -1, 4);
    for (int i = 0; i < count; ++i)
    {
        switch (name[dot + 1 + i])
        {
        case 'x': case 'r': swizzle_indices[i] = 0; break;
        case 'y': case 'g': swizzle_indices[i] = 1; break;
        case 'z': case 'b': swizzle_indices[i] = 2; break;
        case 'w': case 'a': swizzle_indices[i] = 3; break;
        default:
            return 0;
        }
    }
    return count;
}

void SharedParticles::Function::updateBinds(const std::vector<Param>& params)
{
    binds.clear();
    for (int i = 0; i < (int)expressions.size(); ++i)
    {
        SharedParticles::Expression& e = expressions[i];
        e.bind_offset = (short)binds.size();

        for (int j = 0; j < e.expr.getVarsCount(); ++j)
        {
            const char* name = e.expr.getVarName(j);
            short idx = getInoutIdx(name);
            if (idx < 0)
            {
                idx = (short)in_out.size();
                in_out.push_back(name);
            }

            Bind b;
            b.to = (short)j;
            b.from = idx;
            binds.push_back(b);
        }

        e.bind_count = (short)binds.size() - e.bind_offset;
    }

    param_binds.clear();
    for (int i = 0; i < (int)in_out.size(); ++i)
    {
        PrmBind b;
        b.to_idx = i;

        unsigned char sw[4];
        const int sw_count = getSwizzle(in_out[i], sw);
        if (!sw_count)
        {
            for (unsigned char j = 0; j < (unsigned char)params.size(); ++j)
            {
                if (in_out[i] == params[j].id)
                {
                    b.from = j;
                    b.from_swizzle = 0;
                    param_binds.push_back(b);
                    break;
                }
            }
            continue;
        }

        std::string name = in_out[i].substr(0, in_out[i].length() - sw_count - 1);
        for (unsigned char j = 0; j < (unsigned char)params.size(); ++j)
        {
            if (name == params[j].id)
            {
                for (int k = 0; k < sw_count; ++k)
                {
                    b.from = j;
                    b.from_swizzle = sw[k];
                    param_binds.push_back(b);
                }
                break;
            }
        }
    }
}

void SharedParticles::Function::calculate(float* inout_buf) const
{
    for (size_t i = 0; i < expressions.size(); ++i)
    {
        const Expression& e = expressions[i];
        float* vars = e.expr.getVars();
        for (int j = e.bind_offset; j < e.bind_offset + e.bind_count; ++j)
            vars[binds[j].to] = inout_buf[binds[j].from];

        inout_buf[e.inout_idx] = e.expr.calculate();
    }
}

void SharedParticles::Function::link(const Function& from, const Function& to, VarBinds& binds, const char* prefix)
{
    binds.clear();

    std::string p(prefix ? prefix : "");

    for (short i = 0; i < (short)to.in_out.size(); ++i) //ToDo: bind 'in' only?
    {
        if (to.in_out[i].empty())
            continue;

        for (short j = 0; j < (short)from.in_out.size(); ++j)
        {
            if (to.in_out[i] == p + from.in_out[j])
            {
                Bind b;
                b.from = j;
                b.to = i;
                binds.push_back(b);
                break;
            }
        }
    }
}

void SharedParticles::Function::link(const Function& from, const RoxMaterial& to, ShBinds& binds)
{
    binds.clear();

    for (short i = 0; i < (short)from.in_out.size(); ++i)
    {
        ShBind b;
        b.from = i;

        unsigned char sw[4];
        const int sw_count = getSwizzle(from.in_out[i], sw);
        if (!sw_count)
        {
            const int pidx = to.getParamIdx(from.in_out[i].c_str());
            if (pidx < 0)
                continue;

            b.to_idx = (unsigned char)pidx;
            b.to_swizzle = 0;
            binds.push_back(b);
            continue;
        }

        std::string name = from.in_out[i].substr(0, from.in_out[i].length() - sw_count - 1);
        const int pidx = to.getParamIdx(name.c_str());
        if (pidx < 0)
            continue;

        for (int k = 0; k < sw_count; ++k)
        {
            b.to_idx = (unsigned char)(pidx);
            b.to_swizzle = sw[k];
            binds.push_back(b);
        }
    }
}

void SharedParticles::Function::updateIn(const float* buf_from, float* buf_to, const VarBinds& binds)
{
    for (size_t i = 0; i < binds.size(); ++i)
    {
        const Bind& b = binds[i];
        buf_to[b.to] = buf_from[b.from];
    }
}

void RoxParticles::updateParams(float* buf_to, const SharedParticles::PrmBinds& binds) const
{
    for (int i = 0; i < (int)binds.size(); ++i)
        buf_to[binds[i].to_idx] = (&m_params[binds[i].from].x)[binds[i].from_swizzle];
}

static bool compareCurvePoints(SharedParticles::CurvePoints::const_reference a,
                               SharedParticles::CurvePoints::const_reference b)
{
    return a.first < b.first;
}

void SharedParticles::Curve::sample(const CurvePoints& p)
{
    points = p;

    if (points.empty())
    {
        for (int i = 0; i < samples_count; ++i)
            samples[i] = RoxMath::Vector4();
        return;
    }

    if (points.size() == 1)
    {
        for (int i = 0; i < samples_count; ++i)
            samples[i] = points.front().second;
        return;
    }

    std::sort(points.begin(), points.end(), compareCurvePoints);

    for (int i = 1; i < (int)points.size(); ++i)
    {
        const int idx0 = int(points[i - 1].first * (samples_count - 1));
        const int idx1 = int(points[i].first * (samples_count - 1));

        for (int j = idx0 < 0 ? 0 : idx0; j < idx1 && j < samples_count; ++j)
        {
            const float k = (j / float(samples_count - 1) - points[i - 1].first) / (points[i].first - points[i - 1].first);
            samples[j] = RoxMath::Vector4::lerp(points[i - 1].second, points[i].second, k);
        }
    }

    const int idxf = int(points.front().first * (samples_count - 1));
    for (int i = 0; i < idxf; ++i)
        samples[i] = points.front().second;

    const int idxl = int(points.back().first * (samples_count - 1));
    for (int i = idxl; i < samples_count; ++i)
        samples[i] = points.back().second;
}

namespace { typedef std::list<RoxFormats::RTextParser> ParsersList; }

static bool loadIncludes(ParsersList& list, ParsersList::iterator current, const char* name)
{
    RoxFormats::RTextParser& parser = *current;
    for (int i = 0; i < parser.getSectionsCount(); ++i)
    {
        if (parser.isSectionType(i, "include"))
        {
            const char* sname = parser.getSectionName(i);
            if (!sname || !sname[0])
            {
                log() << "unable to load include in particles " << name << ": invalid filename\n";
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

            path.append(sname);

            RoxResources::IRoxResourceData* file_data = RoxResources::getResourcesProvider().access(path.c_str());
            if (!file_data)
            {
                log() << "unable to load include resource in particles " << name << ": unable to access resource " << path.c_str() << "\n";
                return false;
            }

            const size_t data_size = file_data->getSize();
            RoxMemory::RoxTmpBufferScoped include_data(data_size);
            file_data->readAll(include_data.getData());
            file_data->release();

            ParsersList::iterator it = current;
            ++it;
            it = list.insert(it, RoxFormats::RTextParser());

            if (!it->loadFromData((char*)include_data.getData(), include_data.getSize()))
            {
                log() << "unable to load include in particles " << name << ": unknown format or invalid data in " << path.c_str() << "\n";
                return false;
            }

            loadIncludes(list, it, name);
        }
    }

    return true;
}

bool RoxParticles::loadText(SharedParticles& res, ResourceData& data, const char* name)
{
    ParsersList parsers(1);

    if (!parsers.back().loadFromData((char*)data.getData(), data.getSize()))
        return false;

    if (!loadIncludes(parsers, parsers.begin(), name))
        return false;

    typedef std::map<std::string, std::string> TexturesMap;
    TexturesMap textures;
    TexturesMap texture_names;

    for (ParsersList::reverse_iterator it = parsers.rbegin(); it != parsers.rend(); ++it)
    {
        const RoxFormats::RTextParser& parser = *it;
        for (int i = 0; i < parser.getSectionsCount(); ++i)
        {
            if (parser.isSectionType(i, "emitter"))
            {
                const char* sname = parser.getSectionName(i);
                if (!sname || !sname[0])
                    continue;

                addIdxById(res.emitters, sname);
                continue;
            }

            if (parser.isSectionType(i, "param"))
            {
                const char* sname = parser.getSectionName(i);
                if (!sname || !sname[0])
                    continue;

                const int idx = addIdxById(res.params, sname);
                res.params[idx].value = parser.getSectionValueVec4(i);

                const char* pname = parser.getSectionName(i, 1);
                if (pname && pname[0])
                    res.params[idx].name = pname;
                continue;
            }

            if (parser.isSectionType(i, "curve"))
            {
                const char* sname = parser.getSectionName(i);
                if (!sname || !sname[0])
                    continue;

                SharedParticles::CurvePoints points;
                for (int j = 0; j < parser.getSubsectionsCount(i); ++j)
                {
                    const float a = (float)std::atof(parser.getSubsectionType(i, j));
                    points.push_back(std::make_pair(a, parser.getSubsectionValueVec4(i, j)));
                }

                const int idx = addIdxById(res.curves, sname);
                res.curves[idx].sample(points);

                const char* pname = parser.getSectionName(i, 1);
                if (pname && pname[0])
                    res.curves[idx].name = pname;
                continue;
            }

            if (parser.isSectionType(i, "texture"))
            {
                const char* sname = parser.getSectionName(i);
                if (!sname || !sname[0])
                    continue;

                textures[sname] = parser.getSectionValue(i);

                const char* pname = parser.getSectionName(i, 1);
                if (pname && pname[0])
                    texture_names[sname] = pname;
                continue;
            }
        }
    }

    for (TexturesMap::const_iterator it = textures.begin(); it != textures.end(); ++it)
    {
        res.textures.resize(res.textures.size() + 1);
        res.textures.back().id = it->first;
        res.textures.back().name = texture_names[it->first];
        res.textures.back().value = RoxTextureProxy(it->second.c_str());
    }

    for (ParsersList::reverse_iterator it = parsers.rbegin(); it != parsers.rend(); ++it)
    {
        const RoxFormats::RTextParser& parser = *it;
        for (int i = 0; i < parser.getSectionsCount(); ++i)
        {
            const char* sname = parser.getSectionName(i);

            if (parser.isSectionType(i, "function"))
            {
                if (!sname || !sname[0])
                    continue;

                if (res.findFunction(sname) >= 0)
                {
                    log() << "already defined function '" << sname << "' when loading particles '" << name << "'\n";
                    continue;
                }

                SharedParticles::Function f;
                f.id.assign(sname);

                f.expressions.resize(parser.getSubsectionsCount(i));
                for (int j = 0; j < (int)f.expressions.size(); ++j)
                {
                    const char* fname = parser.getSubsectionType(i, j);
                    const char* fvalue = parser.getSubsectionValue(i, j);
                    if (!fvalue || !fvalue[0])
                        fvalue = fname, fname = "";

                    int idx = f.getInoutIdx(fname);
                    if (idx < 0)
                    {
                        idx = (int)f.in_out.size();
                        f.in_out.push_back(fname);
                    }

                    f.expressions[j].inout_idx = idx;
                    RoxFormats::RoxMathExprParser& e = f.expressions[j].expr;

                    e.setFunction("time", 1, 1, timeFunc);
                    e.setFunction("get_dt", 0, 1, getDtFunc);
                    e.setFunction("print", 1, 1, printFunc);
                    e.setFunction("die_if", 1, 1, dieIfFunc);
                    e.setFunction("dist_to_cam", 3, 1, distToCamFunc);
                    e.setFunction("fade", 4, 1, fadeFunc);

                    //ToDo: warn on var name collisions

                    if (std::strstr(fvalue, "spawn"))
                    {
                        e.setFunction("spawn", 2, 1, spawnFunc);
                        for (int k = 0; k < (int)res.emitters.size(); ++k)
                            e.setConstant(res.emitters[k].id.c_str(), float(k));
                    }

                    if (std::strstr(fvalue, "emit"))
                    {
                        e.setFunction("emit", 2, 1, emitFunc);
                        for (int k = 0; k < (int)res.particles.size(); ++k)
                            e.setConstant(res.particles[k].name.c_str(), float(k));
                    }

                    if (std::strstr(fvalue, "curve"))
                    {
                        e.setFunction("curve", 2, 1, curveFunc);
                        for (int k = 0; k < (int)res.curves.size(); ++k)
                        {
                            e.setConstant(res.curves[k].id.c_str(), float(k * 4));
                            char rgba[] = "rgba", xyzw[] = "xyzw";
                            for (int c = 0; c < 4; ++c)
                            {
                                e.setConstant((res.curves[k].id + '.' + rgba[c]).c_str(), float(k * 4 + c));
                                e.setConstant((res.curves[k].id + '.' + xyzw[c]).c_str(), float(k * 4 + c));
                            }
                        }
                    }

                    if (!e.parse(fvalue))
                    {
                        log() << "invalid expression '" << fvalue << "' in function '" << sname << "' when loading particles '" << name << "'\n";
                        return false;
                    }
                }

                f.updateBinds(res.params);
                res.functions.push_back(f);
                continue;
            }

            if (parser.isSectionType(i, "particle"))
            {
                SharedParticles::Particle p;

                const char* mat = parser.getSubsectionValue(i, "material");
                if (mat && mat[0] && !p.mat.load(mat))
                {
                    log() << "invalid material when loading particles '" << name << "'\n";
                    return false;
                }

                const char* sh = parser.getSubsectionValue(i, "shader");
                if (sh && sh[0])
                {
                    RoxShader s;
                    if (!s.load(sh))
                    {
                        log() << "invalid shader when loading particles '" << name << "'\n";
                        return false;
                    }

                    p.mat.getDefaultPass().setShader(s);
                }

                p.name.assign(sname ? sname : "");
                for (int j = 0; j < parser.getSubsectionsCount(i); ++j)
                {
                    const std::string type(parser.getSubsectionType(i, j));
                    const char* value = parser.getSubsectionValue(i, j);

                    if (type == "init")
                    {
                        p.init = res.findFunction(value);
                        if (p.init < 0)
                        {
                            log() << "unable to find init function " << value << " in particle " << sname << "\n";
                            return false;
                        }
                        continue;
                    }

                    if (type == "update")
                    {
                        p.update = res.findFunction(value);
                        if (p.update < 0)
                        {
                            log() << "unable to find update function " << value << " in particle " << sname << "\n";
                            return false;
                        }
                        continue;
                    }

                    if (type == "material" || type == "shader")
                        continue;

                    if (type == "blend")
                    {
                        RoxRender::State& s = p.mat.getDefaultPass().getState();
                        s.blend = RoxFormats::blendModeFromString(value, s.blend_src, s.blend_dst);
                    }

                    if (type == "zwrite")
                    {
                        RoxRender::State& s = p.mat.getDefaultPass().getState();
                        s.zwrite = parser.getSubsectionValueBool(i, j);
                    }

                    if (type == "depth_test")
                    {
                        RoxRender::State& s = p.mat.getDefaultPass().getState();
                        s.depth_test = parser.getSubsectionValueBool(i, j);
                    }

                    if (type == "quads.count")
                    {
                        p.initMeshQuads(parser.getSubsectionValueInt(i, j));
                        continue;
                    }

                    if (type == "quad_strip.count")
                    {
                        p.initMeshQuadStrip(parser.getSubsectionValueInt(i, j));
                        continue;
                    }

                    if (type == "points.count")
                    {
                        p.initMeshPoints(parser.getSubsectionValueInt(i, j));
                        continue;
                    }

                    if (type == "line.count")
                    {
                        p.initMeshLine(parser.getSubsectionValueInt(i, j));
                        continue;
                    }

                    int idx = p.mat.getTextureIdx(type.c_str());
                    if (idx >= 0)
                    {
                        const int tidx = getIdxById(res.textures, value);
                        if (tidx >= 0)
                            p.mat.setTexture(idx, res.textures[tidx].value);
                        else
                            p.mat.setTexture(idx, RoxTexture(value));
                        continue;
                    }

                    idx = p.mat.getParamIdx(type.c_str());
                    if (idx >= 0)
                    {
                        p.mat.setParam(idx, parser.getSubsectionValueVec4(i, j));
                        continue;
                    }
                }

                if (p.init >= 0 && p.update >= 0)
                    SharedParticles::Function::link(res.functions[p.init], res.functions[p.update], p.init_update_binds);

                if (p.update >= 0)
                {
                    SharedParticles::Function::link(res.functions[p.update], p.mat, p.update_sh_binds);

                    const char* sort = parser.getSubsectionValue(i, "sort_asc");
                    if (sort && sort[0])
                    {
                        p.sort_key_offset = res.functions[p.update].getInoutIdx(sort);
                        p.sort_ascending = true;
                    }
                    else if ((sort = parser.getSubsectionValue(i, "sort_desc")) && sort[0])
                    {
                        p.sort_key_offset = res.functions[p.update].getInoutIdx(sort);
                        p.sort_ascending = false;
                    }
                }

                p.params.resize(p.mat.getParamsCount());
                for (int j = 0; j < p.mat.getParamsCount(); ++j)
                {
                    p.params[j] = p.mat.getParamArray(j);
                    if (p.params[j].isValid())
                        continue;

                    p.params[j].create();
                    p.params[j]->setCount(1);
                    const RoxMaterial::ParamProxy& pp = p.mat.getParam(j);
                    if (pp.isValid())
                        p.params[j]->set(0, pp.get());

                    p.mat.setParamArray(j, p.params[j]);
                }

                res.particles.push_back(p);
                continue;
            }

            if (parser.isSectionType(i, "emitter"))
            {
                if (!sname || !sname[0])
                    continue;

                int idx = addIdxById(res.emitters, sname);
                SharedParticles::Emitter& e = res.emitters[idx];

                for (int j = 0; j < parser.getSubsectionsCount(i); ++j)
                {
                    const std::string type(parser.getSubsectionType(i, j));
                    const char* value = parser.getSubsectionValue(i, j);

                    if (type == "init")
                    {
                        e.init = res.findFunction(value);
                        if (e.init < 0)
                        {
                            log() << "unable to find init function " << value << " in emitter " << sname << "\n";
                            return false;
                        }
                        continue;
                    }

                    if (type == "update")
                    {
                        e.update = res.findFunction(value);
                        if (e.update < 0)
                        {
                            log() << "unable to find update function " << value << " in emitter " << sname << "\n";
                            return false;
                        }
                        continue;
                    }

                    if (type == "fixed_fps")
                    {
                        e.fixed_fps = parser.getSubsectionValueInt(i, j);
                        continue;
                    }
                }

                if (e.init >= 0 && e.update >= 0)
                {
                    //pass all init inout to update //ToDo?
                    for (int k = 0; k < (int)res.functions[e.init].in_out.size(); ++k)
                    {
                        const char* var_name = res.functions[e.init].in_out[k].c_str();
                        const int var_idx = res.functions[e.update].getInoutIdx(var_name);
                        if (var_idx < 0)
                            res.functions[e.update].in_out.push_back(var_name);
                    }

                    SharedParticles::Function::link(res.functions[e.init], res.functions[e.update], e.init_update_binds);
                }

                e.particle_binds.resize(res.particles.size());
                for (int k = 0; k < (int)res.particles.size(); ++k)
                {
                    SharedParticles::EmitterParticleBind& b = e.particle_binds[k];
                    const SharedParticles::Particle& p = res.particles[k];
                    if (p.init >= 0 && e.update >= 0)
                        SharedParticles::Function::link(res.functions[e.update], res.functions[p.init], b.init, "parent.");

                    if (p.update >= 0 && e.update >= 0)
                        SharedParticles::Function::link(res.functions[e.update], res.functions[p.update], b.update, "parent.");
                }

                continue;
            }

            if (parser.isSectionType(i, "spawn"))
            {
                if (!sname || !sname[0])
                {
                    log() << "invalid emitter in spawn when loading particles '" << name << "'\n";
                    return false;
                }

                int idx = getIdxById(res.emitters, sname);
                if (idx < 0)
                {
                    log() << "invalid emitter '" << sname << "' in spawn when loading particles '" << name << "'\n";
                    return false;
                }

                res.spawn.push_back(idx);
                continue;
            }
        }
    }

    return true;
}

RoxParticles* RoxParticles::m_curr_particles = 0;
bool RoxParticles::m_curr_want_die = false;
bool RoxParticles::m_in_emitter_init = false;
short RoxParticles::m_curr_emitter_idx = -1;
float RoxParticles::m_dt = 0.0f;

void RoxParticles::timeFunc(float* a, float* r) { r[0] = (m_curr_particles->m_time % int(1000 / a[0])) * (0.001f * a[0]); }
void RoxParticles::getDtFunc(float* a, float* r) { r[0] = m_dt; }

void RoxParticles::emitFunc(float* a, float* r)
{
    const int count = (int)std::lround(a[1]);
    if (count < 1)
    {
        r[0] = 0.0f;
        return;
    }

    m_curr_particles->emitParticle(m_curr_emitter_idx, short(a[0]), count);
    r[0] = float(count);
}

void RoxParticles::spawnFunc(float* a, float* r)
{
    const int count = (int)std::lround(a[1]);
    if (count < 1)
    {
        r[0] = 0.0f;
        return;
    }

    SpawnEmitter e;
    e.type = int(a[0]);
    e.count = count;
    e.parent = m_curr_emitter_idx;
    m_curr_particles->m_spawn_emitters.push_back(e);
    r[0] = float(count);
}

void RoxParticles::curveFunc(float* a, float* r)
{
    int sidx = int(a[1] * SharedParticles::Curve::samples_count);
    if (sidx >= SharedParticles::Curve::samples_count)
        sidx = SharedParticles::Curve::samples_count - 1;
    else if (sidx < 0)
        sidx = 0;

    const unsigned int a0 = (unsigned int)(a[0]);
    const unsigned int idx = a0 / 4;
    const std::vector<SharedParticles::Curve>& curves = m_curr_particles->getSharedData()->curves;
    r[0] = idx >= curves.size() ? 0.0f : (&curves[idx].samples[sidx].x)[a0 % 4];
}

void RoxParticles::printFunc(float* a, float* r) { log() << "particle print: " << a[0] << "\n"; r[0] = a[0]; }
void RoxParticles::dieIfFunc(float* a, float* r) { r[0] = float(m_curr_want_die || (m_curr_want_die = a[0] > 0.0f)); }
void RoxParticles::distToCamFunc(float* a, float* r) { r[0] = (m_curr_particles->m_local_cam_pos - RoxMath::Vector3(a[0], a[1], a[2])).length(); }
void RoxParticles::fadeFunc(float* a, float* r) { r[0] = RoxMath::fade(a[0], a[1], a[2], a[3]); }

}
