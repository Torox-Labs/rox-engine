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

#include "RoxLocation.h"
#include "RoxFormats/RoxTextParser.h"
#include "RoxFormats/RoxStringConvert.h"
#include <cstring>

namespace RoxScene
{

bool RoxLocation::loadText(SharedLocation& res, ResourceData& data, const char* name)
{
    RoxFormats::RTextParser parser;
    if (!parser.loadFromData((char*)data.getData(), data.getSize()))
        return false;

    RoxTags local_tags;
    std::string local_mesh_path;
    for (int i = 0; i < parser.getSectionsCount(); ++i)
    {
        const char* type = parser.getSectionType(i);
        if (std::strcmp(type, "@object") == 0)
        {
            SharedLocation::LocationMesh m;
            m.tg = local_tags;
            for (int j = 0; j < parser.getSubsectionsCount(i); ++j)
            {
                const char* sub_type = parser.getSubsectionType(i, j);
                if (std::strcmp(sub_type, "mesh") == 0)
                    m.name = local_mesh_path + parser.getSubsectionValue(i, j);
                else if (std::strcmp(sub_type, "tags") == 0)
                    m.tg.add(RoxTags(parser.getSubsectionValue(i, j)));
                else if (std::strcmp(sub_type, "pos") == 0)
                {
                    const RoxMath::Vector4 v = RoxFormats::vec4FromString(parser.getSubsectionValue(i, j));
                    m.tr.setPos(v.xyz());
                }
                else if (std::strcmp(sub_type, "rot") == 0)
                {
                    const RoxMath::Vector4 v = RoxFormats::vec4FromString(parser.getSubsectionValue(i, j));
                    m.tr.setRot(v.x, v.y, v.z);
                }
                else if (std::strcmp(sub_type, "scale") == 0)
                {
                    const RoxMath::Vector4 v = RoxFormats::vec4FromString(parser.getSubsectionValue(i, j));
                    m.tr.setScale(v.x, v.y, v.z);
                }
            }

            res.meshes.push_back(m);
        }
        else if (std::strcmp(type, "@material_param") == 0)
        {
            RoxMath::Vector4 v = parser.getSectionValueVec4(i);
            const char* opt = parser.getSectionOption(i);
            if (opt && std::strcmp(opt, "normalize") == 0)
                v.normalize();

            res.material_params.push_back(std::make_pair(parser.getSectionName(i), v));
        }
        else if (std::strcmp(type, "@tags") == 0)
            local_tags = parser.getSectionValue(i);
        else if (std::strcmp(type, "@mesh_folder") == 0)
            local_mesh_path.assign(parser.getSectionValue(i));
    }

    return true;
}

bool RoxLocation::load(const char* name)
{
    defaultLoadFunction(loadText);
    unload();

    if (!RoxSceneShared::load(name))
        return false;

    if (!m_shared.isValid())
        return false;

    m_material_params.resize(m_shared->material_params.size());
    for (size_t j = 0; j < m_shared->material_params.size(); ++j)
    {
        m_material_params[j].first = m_shared->material_params[j].first;
        m_material_params[j].second = RoxMaterial::ParamProxy(m_shared->material_params[j].second);
    }

    for (size_t i = 0; i < m_shared->meshes.size(); ++i)
    {
        const SharedLocation::LocationMesh& m = m_shared->meshes[i];
        addMesh(m.name.c_str(), m.tg, m.tr);
    }

    return true;
}

void RoxLocation::unload()
{
    m_meshes.clear();
    m_material_params.clear();
    RoxSceneShared::unload();
}

int RoxLocation::addMesh(const char* mesh_name, const RoxTags& tg, const RoxTransform& tr)
{
    const int mesh_idx = m_meshes.getCount();

    std::vector<const char*> tp(tg.getCount());
    for (int i = 0; i < tg.getCount(); ++i)
        tp[i] = tg.get(i);
    LocationMesh& lm = m_meshes.add(tp.empty() ? 0 : &tp[0], tg.getCount());
    if (mesh_name)
        lm.m.load(mesh_name);
    lm.m.setTransform(tr);
    lm.visible = true;
    lm.need_apply = true;
    m_need_apply = true;

    return mesh_idx;
}

RoxMesh& RoxLocation::modifyMesh(int idx, bool need_apply)
{
    LocationMesh& m = m_meshes.get(idx);
    if (need_apply)
        m_need_apply = m.need_apply = true;
    return m.m;
}

RoxMesh& RoxLocation::modifyMesh(const char* tag, int idx, bool need_apply)
{
    return modifyMesh(m_meshes.getIdx(tag, idx), need_apply);
}

void RoxLocation::update(int dt)
{
    if (m_need_apply)
    {
        for (int i = 0; i < m_meshes.getCount(); ++i)
        {
            LocationMesh& lm = m_meshes.get(i);

            if (!lm.need_apply)
                continue;

            for (int g = 0; g < lm.m.getGroupsCount(); ++g)
            {
                for (size_t j = 0; j < m_material_params.size(); ++j)
                {
                    const int idx = lm.m.getMaterial(g).getParamIdx(m_material_params[j].first.c_str());
                    if (idx < 0)
                        continue;

                    lm.m.modifyMaterial(g).setParam(idx, m_material_params[j].second);
                }
            }

            lm.need_apply = false;
        }

        m_need_apply = false;
    }

    for (int i = 0; i < m_meshes.getCount(); ++i)
        m_meshes.get(i).m.update(dt);
}

void RoxLocation::draw(const char* pass, const RoxTags& t) const
{
    if (t.getCount() == 0)
    {
        for (int i = 0; i < m_meshes.getCount(); ++i)
        {
            const LocationMesh& lm = m_meshes.get(i);
            if (!lm.visible)
                continue;

            lm.m.draw(pass);
        }

        return;
    }

    if (t.getCount() == 1)
    {
        const char* tag = t.get(0);
        for (int i = 0; i < m_meshes.getCount(tag); ++i)
        {
            const LocationMesh& lm = m_meshes.get(tag, i);
            if (!lm.visible)
                continue;

            lm.m.draw(pass);
        }

        return;
    }

    m_draw_cache.clear();
    m_draw_cache.resize(m_meshes.getCount(), false);
    for (int i = 0; i < t.getCount(); ++i)
    {
        const char* tag = t.get(i);
        for (int j = 0; j < m_meshes.getCount(tag); ++j)
        {
            const int mesh_idx = m_meshes.getIdx(tag, j);
            if (m_draw_cache[mesh_idx])
                continue;

            const LocationMesh& lm = m_meshes.get(mesh_idx);
            if (!lm.visible)
                continue;

            lm.m.draw(pass);
            m_draw_cache[mesh_idx] = true;
        }
    }
}

const char* RoxLocation::getMaterialParamName(int idx) const
{
    if (idx < 0 || idx >= getMaterialParamsCount())
        return 0;

    return m_material_params[idx].first.c_str();
}

const RoxMaterial::ParamProxy& RoxLocation::getMaterialParam(int idx) const
{
    if (idx < 0 || idx >= getMaterialParamsCount())
        return RoxMemory::invalidObject<RoxMaterial::ParamProxy>();

    return m_material_params[idx].second;
}

void RoxLocation::setMaterialParam(int idx, const RoxMaterial::Param& p)
{
    if (idx < 0 || idx >= getMaterialParamsCount())
        return;

    m_material_params[idx].second.set(p);
}

bool RoxLocation::raycast(const RoxMath::Ray& ray, int& out_mesh_idx, RaycastHit& out_hit,
                          bool precise_triangles, float max_dist) const
{
    out_mesh_idx = -1;
    out_hit = RaycastHit();

    if (max_dist < 0.0f)
        return false;

    float best_dist = max_dist;
    bool hit_any = false;

    for (int i = 0; i < m_meshes.getCount(); ++i)
    {
        const LocationMesh& lm = m_meshes.get(i);
        if (!lm.visible)
            continue;

        RaycastHit candidate;
        if (lm.m.raycast(ray, candidate, precise_triangles, best_dist))
        {
            if (!hit_any || candidate.distance < best_dist)
            {
                hit_any = true;
                best_dist = candidate.distance;
                out_mesh_idx = i;
                out_hit = candidate;
            }
        }
    }

    return hit_any;
}

}
