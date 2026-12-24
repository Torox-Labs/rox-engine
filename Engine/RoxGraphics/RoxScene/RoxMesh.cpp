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

#include "RoxCamera.h"
#include "RoxMath/RoxConstants.h"
#include "RoxMemory/RoxInvalidObject.h"
#include "RoxMemory/RoxMemoryReader.h"
#include "RoxMemory/RoxTmpBuffers.h"
#include "RoxFormats/RoxStringConvert.h"
#include "RoxFormats/RoxMesh.h"
#include "RoxRender/RoxRender.h"
#include "RoxScene.h"
#include "RoxShader.h"
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "RoxMaterial.h"
#include "RoxMesh.h"
#include "RoxResourcePathHelper.h"

namespace RoxScene
{

namespace
{

inline bool isValidAabb(const RoxMath::Aabb& box)
{
    return box.delta.x >= 0.0f && box.delta.y >= 0.0f && box.delta.z >= 0.0f &&
           box.delta.lengthSq() > 1.0e-6f;
}

RoxMaterial::Pass& materialDefaultPass(RoxMaterial& m)
{
    int idx = m.getPassIdx(RoxMaterial::default_pass);
    if (idx < 0)
        idx = m.addPass(RoxMaterial::default_pass);

    return m.getPass(idx);
}

bool frustum_cull_enabled = true;

}

bool RoxMesh::loadRmsMeshSection(SharedMesh& res, const void* data, size_t size, int version)
{
    RoxFormats::RmsMeshChunk c;
    if (!c.readHeader(data, size, version))
    {
        log() << "rms load warning: invalid mesh chunk\n";
        return false;
    }

    res.collision_positions.clear();
    res.collision_indices.clear();
    res.aabb = RoxMath::Aabb(c.aabb_min, c.aabb_max);

    int pos_offset = -1;
    for (size_t i = 0; i < c.elements.size(); ++i)
    {
        const RoxFormats::RmsMeshChunk::Element& e = c.elements[i];
        RoxLogger::log() << "rms mesh elements " << e.type << " :\noffset: " << e.offset
                         << "\ndimension: " << e.dimension << "\ntype: " << e.type
                         << "\ndata_type: " << e.data_type << "\nsemantics: " << e.semantics << "\n";
        const RoxRender::RoxVBO::VERTEX_ATRIB_TYPE type = RoxRender::RoxVBO::VERTEX_ATRIB_TYPE(e.data_type);
        switch (e.type)
        {
        case RoxFormats::RmsMeshChunk::pos:
            res.vbo.setVertices(e.offset, e.dimension, type);
            if (pos_offset < 0 &&
                e.data_type == RoxFormats::RmsMeshChunk::float32 &&
                e.dimension >= 3)
            {
                pos_offset = static_cast<int>(e.offset);
            }
            break;
        case RoxFormats::RmsMeshChunk::normal: res.vbo.setNormals(e.offset, type); break;
        case RoxFormats::RmsMeshChunk::color: res.vbo.setColors(e.offset, e.dimension, type); break;
        default: res.vbo.setTexCoord(e.type - RoxFormats::RmsMeshChunk::tc0, e.offset, e.dimension, type); break;
        }
    }

    res.vbo.setVertexData(c.vertices_data, c.vertex_stride, c.verts_count);

    switch (c.index_size)
    {
    case 0: break; //to indices
    case 2: res.vbo.setIndexData(c.indices_data, RoxRender::RoxVBO::INDEX_2D, c.indices_count); break;
    case 4: res.vbo.setIndexData(c.indices_data, RoxRender::RoxVBO::INDEX_4D, c.indices_count); break;
    default: log() << "rms load warning: invalid index size\n"; return false;
    }

    if (pos_offset >= 0 && c.vertices_data && c.verts_count > 0 &&
        c.vertex_stride >= static_cast<unsigned int>(pos_offset) + sizeof(float) * 3)
    {
        res.collision_positions.resize(c.verts_count);
        const unsigned char* vert_base = static_cast<const unsigned char*>(c.vertices_data);
        for (unsigned int v = 0; v < c.verts_count; ++v)
        {
            float p[3];
            std::memcpy(p, vert_base + static_cast<size_t>(v) * c.vertex_stride + pos_offset, sizeof(p));
            res.collision_positions[v] = RoxMath::Vector3(p[0], p[1], p[2]);
        }
    }

    if (c.indices_data && c.indices_count > 0)
    {
        if (c.index_size == RoxFormats::RmsMeshChunk::index2b)
        {
            res.collision_indices.resize(c.indices_count);
            const unsigned char* idx_base = static_cast<const unsigned char*>(c.indices_data);
            for (unsigned int k = 0; k < c.indices_count; ++k)
            {
                uint16_t val = 0;
                std::memcpy(&val, idx_base + static_cast<size_t>(k) * sizeof(uint16_t), sizeof(uint16_t));
                res.collision_indices[k] = static_cast<unsigned int>(val);
            }
        }
        else if (c.index_size == RoxFormats::RmsMeshChunk::index4b)
        {
            res.collision_indices.resize(c.indices_count);
            const unsigned char* idx_base = static_cast<const unsigned char*>(c.indices_data);
            for (unsigned int k = 0; k < c.indices_count; ++k)
            {
                uint32_t val = 0;
                std::memcpy(&val, idx_base + static_cast<size_t>(k) * sizeof(uint32_t), sizeof(uint32_t));
                res.collision_indices[k] = static_cast<unsigned int>(val);
            }
        }
    }

    if ((res.aabb.delta.x < 0.0f || res.aabb.delta.y < 0.0f || res.aabb.delta.z < 0.0f ||
         res.aabb.delta.lengthSq() <= 1.0e-6f) &&
        !res.collision_positions.empty())
    {
        RoxMath::Vector3 min_pt(FLT_MAX, FLT_MAX, FLT_MAX);
        RoxMath::Vector3 max_pt(-FLT_MAX, -FLT_MAX, -FLT_MAX);
        for (size_t v = 0; v < res.collision_positions.size(); ++v)
        {
            min_pt = RoxMath::Vector3::min(min_pt, res.collision_positions[v]);
            max_pt = RoxMath::Vector3::max(max_pt, res.collision_positions[v]);
        }
        res.aabb = RoxMath::Aabb(min_pt, max_pt);
    }

    for (size_t i = 0; i < c.lods.size(); ++i)
    {
        res.groups.resize(c.lods[i].groups.size());
        for (size_t j = 0; j < res.groups.size(); ++j)
        {
            const RoxFormats::RmsMeshChunk::Group& from = c.lods[i].groups[j];
            SharedMesh::Group& to = res.groups[j];

            to.name = from.name;

            to.aabb = RoxMath::Aabb(from.aabb_min, from.aabb_max);

            to.material_idx = from.material_idx;
            to.offset = from.offset;
            to.count = from.count;

            to.elem_type = RoxRender::RoxVBO::ELEMENT_TYPE(from.element_type);

            if ((to.aabb.delta.x < 0.0f || to.aabb.delta.y < 0.0f || to.aabb.delta.z < 0.0f ||
                 to.aabb.delta.lengthSq() <= 1.0e-6f) &&
                !res.collision_positions.empty() && to.count > 0)
            {
                RoxMath::Vector3 min_pt(FLT_MAX, FLT_MAX, FLT_MAX);
                RoxMath::Vector3 max_pt(-FLT_MAX, -FLT_MAX, -FLT_MAX);
                bool any_valid = false;
                const size_t start_idx = static_cast<size_t>(to.offset);
                const size_t end_idx = start_idx + static_cast<size_t>(to.count);

                if (!res.collision_indices.empty())
                {
                    const size_t limit = (end_idx <= res.collision_indices.size())
                        ? end_idx
                        : res.collision_indices.size();
                    for (size_t k = start_idx; k < limit; ++k)
                    {
                        const unsigned int v_idx = res.collision_indices[k];
                        if (v_idx >= res.collision_positions.size())
                            continue;
                        min_pt = RoxMath::Vector3::min(min_pt, res.collision_positions[v_idx]);
                        max_pt = RoxMath::Vector3::max(max_pt, res.collision_positions[v_idx]);
                        any_valid = true;
                    }
                }
                else
                {
                    const size_t limit = (end_idx <= res.collision_positions.size())
                        ? end_idx
                        : res.collision_positions.size();
                    for (size_t k = start_idx; k < limit; ++k)
                    {
                        min_pt = RoxMath::Vector3::min(min_pt, res.collision_positions[k]);
                        max_pt = RoxMath::Vector3::max(max_pt, res.collision_positions[k]);
                        any_valid = true;
                    }
                }

                if (any_valid)
                    to.aabb = RoxMath::Aabb(min_pt, max_pt);
            }
        }

        break; //ToDo: load all lods
    }

    return true;
}

bool RoxMesh::loadRmsSkeletonSection(SharedMesh& res, const void* data, size_t size, int version)
{
    RoxFormats::RmsSkeletonChunk c;
    if (!c.read(data, size, version))
    {
        log() << "rms load warning: invalid skeleton chunk\n";
        return false;
    }

    for (size_t i = 0; i < c.bones.size(); ++i)
    {
        RoxFormats::RmsSkeletonChunk::Bone& b = c.bones[i];
        res.skeleton.addBone(b.name.c_str(), b.pos, b.rot, b.parent);
    }

    return true;
}

bool RoxMesh::loadRmsMaterialSection(SharedMesh& res, const void* data, size_t size, int version)
{
    return loadRmsMaterialSection(res, data, size, version, 0);
}

bool RoxMesh::loadRmsMaterialSection(SharedMesh& res, const void* data, size_t size, int version, const char* base_path)
{
    RoxFormats::RmsMaterialChunk c;
    if (!c.read(data, size, version))
    {
        log() << "rms load warning: invalid materials chunk\n";
        return false;
    }

    size_t mat_idx_off = res.materials.size();
    res.materials.resize(mat_idx_off + c.materials.size());
    for (size_t i = 0; i < c.materials.size(); ++i)
    {
        const RoxFormats::RmsMaterialChunk::MaterialInfo& from = c.materials[i];
        RoxMaterial& to = res.materials[i + mat_idx_off];

        for (size_t j = 0; j < from.strings.size(); ++j)
        {
            const std::string& name = from.strings[j].name;
            const std::string& value = from.strings[j].value;

            if (name == "rox_material")
            {
                const std::string resolved = detail::resolveRelativeResourcePath(
                    base_path, value.c_str(), RoxMaterialInternal::getResourcesPrefix());
                if (resolved.empty())
                    continue;

                if (!to.load(resolved.c_str()))
                {
                    log() << "rms load warning: unable to load material '" << value
                          << "' (resolved '" << resolved
                          << "') for material '" << from.name
                          << "' in mesh '" << (base_path ? base_path : "") << "'\n";
                }
            }
            else if (name == "rox_shader")
            {
                const std::string resolved = detail::resolveRelativeResourcePath(
                    base_path, value.c_str(), RoxShaderInternal::getResourcesPrefix());
                if (resolved.empty())
                    continue;

                RoxShader sh;
                if (!sh.load(resolved.c_str()))
                {
                    log() << "rms load warning: unable to load shader '" << value
                          << "' (resolved '" << resolved
                          << "') for material '" << from.name
                          << "' in mesh '" << (base_path ? base_path : "") << "'\n";
                }
                materialDefaultPass(to).setShader(sh);
            }
            else if (name == "rox_blend")
            {
                RoxRender::State& st = materialDefaultPass(to).getState();
                st.blend = RoxFormats::blendModeFromString(value.c_str(), st.blend_src, st.blend_dst);
            }
            else if (name == "rox_cull")
            {
                RoxRender::State& st = materialDefaultPass(to).getState();
                st.cull_face = RoxFormats::cullFaceFromString(value.c_str(), st.cull_order);
            }
            else if (name == "rox_zwrite")
            {
                materialDefaultPass(to).getState().zwrite = RoxFormats::boolFromString(value.c_str());
            }
        }

        for (size_t j = 0; j < from.textures.size(); ++j)
        {
            const std::string resolved_tex = detail::resolveRelativeResourcePath(
                base_path, from.textures[j].filename.c_str(), RoxTextureInternal::getResourcesPrefix());
            if (resolved_tex.empty())
                continue;

            RoxTexture tex;
            tex.load(resolved_tex.c_str());
            to.setTexture(from.textures[j].semantics.c_str(), tex);
        }

        for (size_t j = 0; j < from.vectors.size(); ++j)
        {
            const int param_idx = to.getParamIdx(from.vectors[j].name.c_str());
            if (param_idx < 0)
                continue;

            to.setParam(param_idx, from.vectors[j].value);
        }

        to.setName(from.name.c_str());
    }

    return true;
}

bool RoxMesh::loadRmsGeneralSection(SharedMesh& res, const void* data, size_t size, int version)
{
    RoxFormats::RmsGeneralChunk c;
    if (!c.read(data, size, version))
    {
        log() << "rms load warning: invalid general chunk\n";
        return false;
    }

    size_t idx_off = res.misc.size();
    res.misc.resize(idx_off + c.objects.size());
    for (size_t i = 0; i < c.objects.size(); ++i)
    {
        const RoxFormats::RmsGeneralChunk::Object& from = c.objects[i];
        SharedMesh::MiscInfo& to = res.misc[i + idx_off];
        to.name = from.name;
        to.type = from.type;

        to.string_params.resize(from.strings.size());
        for (size_t j = 0; j < from.strings.size(); ++j)
        {
            to.string_params[j].first = from.strings[j].name;
            to.string_params[j].second = from.strings[j].value;
        }

        to.vec4_params.resize(from.vectors.size());
        for (size_t j = 0; j < from.vectors.size(); ++j)
        {
            to.vec4_params[j].first = from.vectors[j].name;
            to.vec4_params[j].second = from.vectors[j].value;
        }
    }

    return true;
}

bool RoxMesh::loadRms(SharedMesh& res, ResourceData& data, const char* name)
{
    if (!data.getSize() || data.getSize() < 8 || std::memcmp(data.getData(), "rox mesh", 8) != 0)
        return false;

    RoxFormats::Rms m;
    if (!m.readChunksInfo(data.getData(), data.getSize()))
    {
        log() << "rms load error: invalid rms\n";
        return false;
    }

    if (m.version != 1 && m.version != 2)
    {
        log() << "rms load error: unsupported version: " << m.version << "\n";
        return false;
    }

    for (size_t i = 0; i < m.chunks.size(); ++i)
    {
        const RoxFormats::Rms::ChunkInfo c = m.chunks[i];
        switch (c.type)
        {
        case RoxFormats::Rms::mesh_data: if (!loadRmsMeshSection(res, c.data, c.size, m.version)) return false; break;
        case RoxFormats::Rms::skeleton: if (!loadRmsSkeletonSection(res, c.data, c.size, m.version)) return false; break;
        case RoxFormats::Rms::materials: if (!loadRmsMaterialSection(res, c.data, c.size, m.version, name)) return false; break;
        case RoxFormats::Rms::general: if (!loadRmsGeneralSection(res, c.data, c.size, m.version)) return false; break;
            //default: log()<<"rms load warning: unknown chunk type\n"; //not an error
        }
    }

    return true;
}

bool RoxMeshInternal::initFromShared()
{
    if (!m_shared.isValid())
        return false;

    m_replaced_materials.clear();
    m_replaced_materials_idx.clear();
    m_anims.clear();

    m_skeleton = m_shared->skeleton;
    m_bone_controls.clear();

    for (int i = 0; i < int(m_shared->materials.size()); ++i)
        m_shared->materials[i].internal().skeletonChanged(&m_skeleton);

    m_recalc_aabb = true;
    m_has_aabb = isValidAabb(m_shared->aabb);

    m_groups.resize(m_shared->groups.size());
    for (int i = 0; i < (int)m_groups.size(); ++i)
        m_groups[i].has_aabb = isValidAabb(m_shared->groups[i].aabb);

    return true;
}

bool RoxMesh::load(const char* name)
{
    RoxMeshInternal::defaultLoadFunction(loadRms);

    if (!m_internal.load(name))
        return false;

    return m_internal.initFromShared();
}

void RoxMesh::create(const SharedMesh& res)
{
    m_internal.create(res);
    m_internal.initFromShared();
}

void RoxMesh::unload()
{
    m_internal.unload();

    for (size_t i = 0; i < internal().m_replaced_materials.size(); ++i)
        m_internal.m_replaced_materials[i].unload();

    m_internal.m_replaced_materials.clear();
    m_internal.m_replaced_materials_idx.clear();
    m_internal.m_anims.clear();
    m_internal.m_skeleton = RoxRender::RoxSkeleton();
    m_internal.m_aabb = RoxMath::Aabb();
    m_internal.m_has_aabb = false;
    m_internal.m_recalc_aabb = true;
    m_internal.m_groups.clear();
}

int RoxMeshInternal::getMaterialsCount() const
{
    if (!m_shared.isValid())
        return 0;

    return int(m_shared->materials.size() + m_replaced_materials.size());
}

const RoxMaterial& RoxMeshInternal::mat(int idx) const
{
    if (!m_shared.isValid() || idx < 0)
        return RoxMemory::invalidObject<RoxMaterial>();

    const int shared_mat_count = (int)m_shared->materials.size();
    if (idx < shared_mat_count)
        return m_shared->materials[idx];

    const int local_idx = idx - shared_mat_count;
    if (local_idx >= (int)m_replaced_materials.size())
        return RoxMemory::invalidObject<RoxMaterial>();

    return m_replaced_materials[local_idx];
}

int RoxMeshInternal::getMatIdx(int group_idx) const
{
    if (!m_shared.isValid())
        return -1;

    if (group_idx < 0)
        return -1;

    if (group_idx < (int)m_replaced_materials_idx.size())
    {
        const int mat_idx = m_replaced_materials_idx[group_idx];
        if (mat_idx < 0 || mat_idx >= getMaterialsCount())
            return -1;
        return mat_idx;
    }

    if (group_idx >= (int)m_shared->groups.size())
        return -1;

    const SharedMesh::Group& g = m_shared->groups[group_idx];
    if (g.material_idx >= m_shared->materials.size())
        return -1;

    return (int)g.material_idx;
}

void RoxMeshInternal::drawGroup(int idx, const char* pass_name) const
{
    if (!m_shared.isValid())
        return;

    if (idx < 0 || idx >= (int)m_shared->groups.size())
        return;

    updateSkeleton();

    int mat_idx = getMatIdx(idx);
    if (mat_idx < 0)
    {
        RoxLogger::warning() << "invalid material for group'" << idx << "in mesh" << getName() << "\n";
        return;
    }

    const SharedMesh::Group& g = m_shared->groups[idx];

    RoxTransform::set(m_transform);
    RoxShaderInternal::setSkeleton(&m_skeleton);

    const RoxMaterial& m = mat(mat_idx);
    m.internal().set(pass_name);
    m_shared->vbo.bind();
    m_shared->vbo.draw(g.offset, g.count, g.elem_type);
    m_shared->vbo.unbind();
    m.internal().unset();

    RoxShaderInternal::setSkeleton(0);
}

void RoxMesh::draw(const char* pass_name) const
{
    if (!pass_name)
        return;

    if (internal().m_has_aabb && frustum_cull_enabled && !getCamera().getFrustum().testIntersect(getAabb()))
        return;

    for (int i = 0; i < getGroupsCount(); ++i)
        drawGroup(i, pass_name);
}

void RoxMesh::drawGroup(int idx, const char* pass_name) const
{
    if (!pass_name)
        return;

    int mat_idx = internal().getMatIdx(idx);
    if (mat_idx < 0)
        return;

    if (internal().mat(mat_idx).getPassIdx(pass_name) < 0)
        return;

    if (frustum_cull_enabled)
    {
        internal().updateAabbTransform();
        if (internal().m_groups[idx].has_aabb)
        {
            if (!getCamera().getFrustum().testIntersect(internal().m_groups[idx].aabb))
                return;
        }
        else if (internal().m_has_aabb && !getCamera().getFrustum().testIntersect(getAabb()))
            return;
    }

    internal().drawGroup(idx, pass_name);
}

bool RoxMesh::hasPass(const char* pass_name) const
{
    if (!pass_name)
        return false;

    for (int i = 0; i < getGroupsCount(); ++i)
    {
        int mat_idx = internal().getMatIdx(i);
        if (mat_idx < 0)
            continue;

        if (internal().mat(mat_idx).getPassIdx(pass_name) >= 0)
            return true;
    }

    return false;
}

int RoxMesh::getGroupsCount() const
{
    if (!internal().m_shared.isValid())
        return 0;

    return int(internal().m_shared->groups.size());
}

const char* RoxMesh::getGroupName(int group_idx) const
{
    if (group_idx < 0 || group_idx >= getGroupsCount())
        return 0;

    return internal().m_shared->groups[group_idx].name.c_str();
}

const RoxMaterial& RoxMesh::getMaterial(int group_idx) const
{
    int mat_idx = internal().getMatIdx(group_idx);
    if (mat_idx < 0)
        return RoxMemory::invalidObject<RoxMaterial>();

    return internal().mat(mat_idx);
}

RoxMaterial& RoxMesh::modifyMaterial(int idx)
{
    if (!internal().m_shared.isValid())
        return RoxMemory::invalidObject<RoxMaterial>();

    if (idx < 0 || idx >= (int)internal().m_shared->groups.size())
        return RoxMemory::invalidObject<RoxMaterial>();

    const int shared_mat_count = (int)internal().m_shared->materials.size();

    if (internal().m_replaced_materials_idx.empty())
    {
        m_internal.m_replaced_materials_idx.resize(internal().m_shared->groups.size());
        for (int i = 0; i < (int)internal().m_shared->groups.size(); ++i)
        {
            const unsigned int g_mat = internal().m_shared->groups[i].material_idx;
            m_internal.m_replaced_materials_idx[i] =
                (g_mat < internal().m_shared->materials.size()) ? static_cast<int>(g_mat) : -1;
        }

        //preallocate because modifyMaterial shouldn't ruin getMaterial
        m_internal.m_replaced_materials.resize(m_internal.m_replaced_materials_idx.size());
    }
    else
    {
        const int replaced_idx = internal().m_replaced_materials_idx[idx];
        if (replaced_idx >= shared_mat_count)
        {
            const int local_idx = replaced_idx - shared_mat_count;
            if (local_idx < 0 || local_idx >= (int)m_internal.m_replaced_materials.size())
                return RoxMemory::invalidObject<RoxMaterial>();

            return m_internal.m_replaced_materials[local_idx];
        }
    }

    m_internal.m_replaced_materials_idx[idx] = shared_mat_count + idx;
    const unsigned int orig_mat_idx = internal().m_shared->groups[idx].material_idx;
    if (orig_mat_idx >= internal().m_shared->materials.size())
        return m_internal.m_replaced_materials[idx];

    m_internal.m_replaced_materials[idx] = internal().m_shared->materials[orig_mat_idx];
    return m_internal.m_replaced_materials[idx];
}

bool RoxMesh::setMaterial(int idx, const RoxMaterial& mat)
{
    if (idx < 0 || idx >= getGroupsCount())
        return false;

    modifyMaterial(idx) = mat;
    return true;
}

void RoxMesh::setAnim(const RoxAnimationProxy& anim, int layer, bool lerp)
{
    if (!internal().m_shared.isValid() || layer < 0)
        return;

    int idx = -1;
    for (int i = 0; i < int(internal().m_anims.size()); ++i)
    {
        if (m_internal.m_anims[i].layer == layer)
        {
            idx = i;
            break;
        }
    }

    if (!anim.isValid())
    {
        if (idx >= 0)
        {
            m_internal.m_anims.erase(m_internal.m_anims.begin() + idx);
            m_internal.m_need_update_skeleton = true;
            m_internal.m_recalc_aabb = true;
        }

        return;
    }

    if (idx < 0)
    {
        idx = int(internal().m_anims.size());
        m_internal.m_anims.resize(internal().m_anims.size() + 1);
    }

    RoxMeshInternal::AppliedAnim& a = m_internal.m_anims[idx];
    a.layer = layer;
    a.anim = anim;
    a.time = 0;
    a.version = 0;
    a.lerp = lerp;
    a.bones_map.clear();
    m_internal.m_need_update_skeleton = true;
    m_internal.m_recalc_aabb = true;
}

void RoxMeshInternal::animSetTime(AppliedAnim& a, float t)
{
    if (!a.anim.isValid() || a.anim->m_range_to <= a.anim->m_range_from || !std::isfinite(t))
    {
        a.time = 0.0f;
        return;
    }

    const unsigned int anim_len = a.anim->m_range_to - a.anim->m_range_from;
    const float anim_len_f = float(anim_len);
    if (anim_len_f <= 0.0f)
    {
        a.time = 0.0f;
        return;
    }

    if (!a.anim->getLoop())
    {
        if (t > anim_len_f)
            a.time = anim_len_f;
        else if (t < 0.0f)
            a.time = 0.0f;
        else
            a.time = t;

        return;
    }

    float wrapped = std::fmod(t, anim_len_f);
    if (wrapped < 0.0f)
        wrapped += anim_len_f;
    if (wrapped >= anim_len_f || !std::isfinite(wrapped))
        wrapped = 0.0f;
    a.time = wrapped;
}

void RoxMeshInternal::animUpdateMapping(AppliedAnim& a)
{
    a.bones_map.clear();

    if (!a.anim.isValid() || !a.anim->m_shared.isValid())
        return;

    const RoxRender::RoxAnimation& ra = a.anim->m_shared->anim;
    a.bones_map.resize(getBonesCount(), -1);

    if (a.anim->m_mask.isValid())
    {
        for (int j = 0; j < getBonesCount(); ++j)
        {
            const char* bone_name = m_skeleton.getBoneName(j);
            if (a.anim->m_mask->data.find(bone_name) != a.anim->m_mask->data.end())
                a.bones_map[j] = ra.getBoneIdx(bone_name);
        }
    }
    else
    {
        for (int j = 0; j < getBonesCount(); ++j)
            a.bones_map[j] = ra.getBoneIdx(m_skeleton.getBoneName(j));
    }
}

void RoxMeshInternal::updateAabbTransform() const
{
    if (!m_shared.isValid())
        return;

    if (!m_recalc_aabb)
        return;

    if (m_shared->aabb_bone_extends.empty() || (m_bone_controls.empty() && m_anims.empty()))
    {
        m_aabb = m_transform.transformAabb(m_shared->aabb);
        for (int i = 0; i < (int)m_groups.size(); ++i)
        {
            if (!m_groups[i].has_aabb)
                continue;

            m_groups[i].aabb = m_transform.transformAabb(m_shared->groups[i].aabb);
        }
    }
    else
    {
        const RoxRender::RoxSkeleton& sk = getSkeleton();
        RoxMath::Vector3 aabb_min(FLT_MAX, FLT_MAX, FLT_MAX);
        RoxMath::Vector3 aabb_max(-FLT_MAX, -FLT_MAX, -FLT_MAX);
        for (int i = 0, size = (int)m_shared->aabb_bone_extends.size(); i < size; ++i)
        {
            const SharedMesh::AabbBoneExtend& ext = m_shared->aabb_bone_extends[i];
            RoxMath::Aabb bone_aabb;
            bone_aabb.origin = sk.getBonePos(ext.idx);
            const float r = std::fabs(ext.radius);
            bone_aabb.delta = RoxMath::Vector3(r, r, r);
            const RoxMath::Aabb world_bone = m_transform.transformAabb(bone_aabb);
            aabb_min = RoxMath::Vector3::min(aabb_min, world_bone.origin - world_bone.delta);
            aabb_max = RoxMath::Vector3::max(aabb_max, world_bone.origin + world_bone.delta);
        }
        m_aabb = RoxMath::Aabb(aabb_min, aabb_max);

        for (int i = 0; i < (int)m_groups.size(); ++i)
        {
            if (!m_groups[i].has_aabb)
                continue;

            m_groups[i].aabb = m_aabb;
        }
    }

    m_recalc_aabb = false;
}

const RoxAnimationProxy& RoxMesh::getAnim(int layer) const
{
    for (int i = 0; i < int(internal().m_anims.size()); ++i)
    {
        if (internal().m_anims[i].layer == layer)
            return internal().m_anims[i].anim;
    }

    return RoxMemory::invalidObject<RoxAnimationProxy>();
}

void RoxMesh::setAnimTime(unsigned int time, int layer)
{
    for (int i = 0; i < int(internal().m_anims.size()); ++i)
    {
        if (internal().m_anims[i].layer == layer)
        {
            m_internal.animSetTime(m_internal.m_anims[i], float(time));
            m_internal.m_need_update_skeleton = true;
            m_internal.m_recalc_aabb = true;
            return;
        }
    }
}

unsigned int RoxMesh::getAnimTime(int layer) const
{
    for (int i = 0; i < int(internal().m_anims.size()); ++i)
    {
        if (internal().m_anims[i].layer == layer)
            return (unsigned int)(internal().m_anims[i].time);
    }

    return 0;
}

bool RoxMeshInternal::isAnimFinished(int layer) const
{
    for (int i = 0; i < int(m_anims.size()); ++i)
    {
        if (m_anims[i].layer == layer)
        {
            if (!m_anims[i].anim.isValid())
                return true;

            if (m_anims[i].anim->getLoop())
                return false;

            const float eps = 0.001f;
            if (m_anims[i].anim->m_speed >= 0.0f)
                return std::fabs(m_anims[i].anim->m_range_to - m_anims[i].anim->m_range_from - m_anims[i].time) < eps;
            else
                return std::fabs(m_anims[i].time) < eps;
        }
    }

    return true;
}

bool RoxMesh::isAnimFinished(int layer) const { return internal().isAnimFinished(layer); }

RoxMath::Vector3 RoxMesh::getBonePos(int bone_idx, bool local, bool ignore_animations) const
{
    const RoxMath::Vector3 pos = ignore_animations ? internal().getSkeleton().getBoneOriginalPos(bone_idx) :
        internal().getSkeleton().getBonePos(bone_idx);
    if (local)
        return pos;

    return internal().getTransform().transformVec(pos);
}

RoxMath::Quaternion RoxMesh::getBoneRot(int bone_idx, bool local) const
{
    const RoxMath::Quaternion rot = internal().getSkeleton().getBoneRot(bone_idx);
    if (local)
        return rot;

    return internal().getTransform().transformQuat(rot);
}

void RoxMesh::setBonePos(int bone_idx, const RoxMath::Vector3& pos, bool additive)
{
    if (bone_idx < 0 || bone_idx >= getBonesCount())
        return;

    RoxMeshInternal::BoneControl& b = m_internal.m_bone_controls[bone_idx];
    b.pos = pos;
    b.pos_ctrl = additive ? RoxMeshInternal::BONE_ADDITIVE : RoxMeshInternal::BONE_OVERRIDE;
    m_internal.m_need_update_skeleton = true;
    m_internal.m_recalc_aabb = true;
}

void RoxMesh::setBoneRot(int bone_idx, const RoxMath::Quaternion& rot, bool additive)
{
    if (bone_idx < 0 || bone_idx >= getBonesCount())
        return;

    RoxMeshInternal::BoneControl& b = m_internal.m_bone_controls[bone_idx];
    b.rot = rot;
    b.rot_ctrl = additive ? RoxMeshInternal::BONE_ADDITIVE : RoxMeshInternal::BONE_OVERRIDE;
    m_internal.m_need_update_skeleton = true;
    m_internal.m_recalc_aabb = true;
}

void RoxMesh::update(unsigned int dt) { m_internal.update(dt); }

void RoxMeshInternal::update(unsigned int dt)
{
    if (!m_shared.isValid())
        return;

    if (m_anims.empty() && m_bone_controls.empty())
        return;

    for (int i = 0; i < (int)m_anims.size(); ++i)
    {
        AppliedAnim& a = m_anims[i];
        animSetTime(a, a.time + dt * a.anim->m_speed);
        if (a.version != a.anim->m_version)
        {
            animUpdateMapping(a);
            a.version = a.anim->m_version;
        }

        const float eps = 0.0001f;
        a.full_weight = (std::fabs(1.0f - a.anim->m_weight) < eps);
    }

    m_need_update_skeleton = true;
    m_recalc_aabb = true;
}

void RoxMeshInternal::updateSkeleton() const
{
    if (!m_need_update_skeleton)
        return;

    m_need_update_skeleton = false;
    m_recalc_aabb = true;

    for (int i = 0; i < getBonesCount(); ++i)
    {
        RoxMath::Vector3 pos;
        RoxMath::Quaternion rot;

        float slerp_weight = 0.0f;
        bool has_slerp = false;

        for (int j = 0; j < (int)m_anims.size(); ++j)
        {
            const AppliedAnim& a = m_anims[j];
            if (i >= (int)a.bones_map.size() || a.bones_map[i] < 0)
                continue;

            const unsigned int time = (unsigned int)a.time + a.anim->m_range_from;
            RoxMath::Vector3 bone_pos = a.anim->m_shared->anim.getBonePos(a.bones_map[i], time, a.anim->getLoop());
            RoxMath::Quaternion bone_rot = a.anim->m_shared->anim.getBoneRot(a.bones_map[i], time, a.anim->getLoop());

            if (a.lerp)
            {
                slerp_weight += a.anim->m_weight;
                has_slerp = true;

                if (j == 0)
                {
                    pos = bone_pos;
                    rot = bone_rot;
                }
                else if (slerp_weight > 0.0001f && a.anim->m_weight > 0.0001f)
                {
                    const float k = a.anim->m_weight / slerp_weight;
                    pos = RoxMath::Vector3::lerp(pos, bone_pos, k);
                    rot = RoxMath::Quaternion::slerp(rot, bone_rot, k);
                }
            }
            else
            {
                if (!a.full_weight)
                    bone_pos *= a.anim->m_weight, bone_rot.applyWeight(a.anim->m_weight);

                if (j == 0)
                    pos = bone_pos, rot = bone_rot;
                else
                    pos += bone_pos, rot = rot * bone_rot;
            }
        }

        if (has_slerp && slerp_weight < 0.9999f)
        {
            pos *= slerp_weight;
            rot = RoxMath::Quaternion::slerp(RoxMath::Quaternion(), rot, slerp_weight);
        }

        BoneControlMap::const_iterator it = m_bone_controls.find(i);
        if (it != m_bone_controls.end())
        {
            const BoneControl& b = it->second;

            switch (b.pos_ctrl)
            {
            case BONE_OVERRIDE: pos = b.pos; break;
            case BONE_ADDITIVE: pos += b.pos; break;
            case BONE_FREE: break;
            }

            switch (b.rot_ctrl)
            {
            case BONE_OVERRIDE: rot = b.rot; break;
            case BONE_ADDITIVE: rot = rot * b.rot; break;
            case BONE_FREE: break;
            }
        }

        rot.normalize();
        m_skeleton.setBoneTransform(i, pos, rot);
    }

    m_skeleton.update();

    const int mat_count = getMaterialsCount();
    for (int i = 0; i < mat_count; ++i)
        mat(i).internal().skeletonChanged(&m_skeleton);
}

const RoxMath::Aabb& RoxMesh::getAabb() const
{
    internal().updateAabbTransform();
    return internal().m_aabb;
}

const RoxMath::Aabb& RoxMesh::getLocalAabb() const
{
    if (!internal().m_shared.isValid())
        return RoxMemory::invalidObject<RoxMath::Aabb>();

    return internal().m_shared->aabb;
}

bool RoxMesh::raycast(const RoxMath::Ray& ray, RaycastHit& out_hit, bool precise_triangles, float max_dist) const
{
    out_hit = RaycastHit();

    if (!internal().m_shared.isValid() || max_dist < 0.0f)
        return false;

    const SharedMesh& sm = *internal().m_shared.operator->();

    float aabb_t = 0.0f;
    if (internal().m_has_aabb)
    {
        if (!ray.testIntersect(getAabb(), aabb_t, max_dist))
            return false;
    }

    if (!precise_triangles || sm.collision_positions.empty())
    {
        if (!internal().m_has_aabb)
            return false;

        out_hit.distance = aabb_t;
        out_hit.point = ray.pointAt(aabb_t);
        out_hit.normal = -ray.dir;
        out_hit.group_idx = -1;
        return true;
    }

    const RoxTransform& tr = internal().getTransform();
    const RoxMath::Vector3& scale = tr.getScale();
    if (std::fabs(scale.x) < 1.0e-6f || std::fabs(scale.y) < 1.0e-6f || std::fabs(scale.z) < 1.0e-6f)
        return false;

    const RoxMath::Vector3 inv_scale(1.0f / scale.x, 1.0f / scale.y, 1.0f / scale.z);
    const RoxMath::Vector3 local_origin = tr.getRot().rotateInv(ray.origin - tr.getPos()) * inv_scale;
    const RoxMath::Vector3 local_dir_unnorm = tr.getRot().rotateInv(ray.dir) * inv_scale;
    const float local_dir_len = local_dir_unnorm.length();
    if (local_dir_len < 1.0e-6f)
        return false;

    const RoxMath::Ray local_ray(local_origin, local_dir_unnorm);
    float best_local_t = (max_dist < FLT_MAX * 0.5f) ? (max_dist * local_dir_len) : FLT_MAX;
    bool found = false;
    RoxMath::Vector3 best_local_normal;
    int best_group = -1;

    const bool has_indices = !sm.collision_indices.empty();
    const size_t pos_count = sm.collision_positions.size();
    const size_t ind_count = sm.collision_indices.size();

    auto test_tri = [&](size_t idx0, size_t idx1, size_t idx2, int g_idx)
    {
        unsigned int v0_idx = static_cast<unsigned int>(idx0);
        unsigned int v1_idx = static_cast<unsigned int>(idx1);
        unsigned int v2_idx = static_cast<unsigned int>(idx2);
        if (has_indices)
        {
            if (idx0 >= ind_count || idx1 >= ind_count || idx2 >= ind_count)
                return;
            v0_idx = sm.collision_indices[idx0];
            v1_idx = sm.collision_indices[idx1];
            v2_idx = sm.collision_indices[idx2];
        }
        if (v0_idx >= pos_count || v1_idx >= pos_count || v2_idx >= pos_count)
            return;

        float tri_t = 0.0f;
        RoxMath::Vector3 tri_normal;
        if (local_ray.testIntersectTriangle(
                sm.collision_positions[v0_idx],
                sm.collision_positions[v1_idx],
                sm.collision_positions[v2_idx],
                tri_t, &tri_normal, false, best_local_t))
        {
            if (!found || tri_t < best_local_t)
            {
                found = true;
                best_local_t = tri_t;
                best_local_normal = tri_normal;
                best_group = g_idx;
            }
        }
    };

    if (!sm.groups.empty())
    {
        const size_t elem_limit = has_indices ? ind_count : pos_count;
        for (size_t g_idx = 0; g_idx < sm.groups.size(); ++g_idx)
        {
            const SharedMesh::Group& g = sm.groups[g_idx];
            if (g.count < 3)
                continue;

            if (isValidAabb(g.aabb))
            {
                float group_t = 0.0f;
                if (!local_ray.testIntersect(g.aabb, group_t, best_local_t))
                    continue;
            }

            const size_t start = static_cast<size_t>(g.offset);
            const size_t end = start + static_cast<size_t>(g.count);
            const size_t clamped_end = (end <= elem_limit) ? end : elem_limit;
            if (start + 3 > clamped_end)
                continue;

            if (g.elem_type == RoxRender::RoxVBO::TRIANGLES)
            {
                for (size_t k = start; k + 2 < clamped_end; k += 3)
                    test_tri(k, k + 1, k + 2, static_cast<int>(g_idx));
            }
            else if (g.elem_type == RoxRender::RoxVBO::TRIANGLE_STRIP)
            {
                for (size_t k = start; k + 2 < clamped_end; ++k)
                {
                    if (((k - start) & 1) == 0)
                        test_tri(k, k + 1, k + 2, static_cast<int>(g_idx));
                    else
                        test_tri(k + 1, k, k + 2, static_cast<int>(g_idx));
                }
            }
        }
    }
    else
    {
        const size_t elem_limit = has_indices ? ind_count : pos_count;
        for (size_t k = 0; k + 2 < elem_limit; k += 3)
            test_tri(k, k + 1, k + 2, 0);
    }

    if (!found)
        return false;

    const float world_t = best_local_t / local_dir_len;
    if (world_t > max_dist)
        return false;

    out_hit.distance = world_t;
    out_hit.point = ray.pointAt(world_t);

    RoxMath::Vector3 wn = tr.getRot().rotate(best_local_normal * inv_scale);
    if (wn.lengthSq() > 1.0e-12f)
        wn.normalize();
    else
        wn = -ray.dir;

    if (wn.dot(ray.dir) > 0.0f)
        wn = -wn;

    out_hit.normal = wn;
    out_hit.group_idx = best_group;
    return true;
}

void RoxMesh::setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll)
{
    m_internal.m_transform.setRot(yaw, pitch, roll);
    m_internal.m_recalc_aabb = true;
}

bool RoxMesh::isFrustumCullEnabled() { return frustum_cull_enabled; }
void RoxMesh::setFrustumCull(bool enable) { frustum_cull_enabled = enable; }

}
