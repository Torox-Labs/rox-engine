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

#include "RoxMemory/RoxTagList.h"
#include "RoxMesh.h"
#include "RoxTags.h"

namespace RoxScene
{

struct SharedLocation
{
    struct LocationMesh
    {
        std::string name;
        RoxTags tg;
        RoxTransform tr;
    };

    std::vector<LocationMesh> meshes;

    std::vector<std::pair<std::string, RoxMath::Vector4> > material_params;
    std::vector<std::pair<std::string, RoxMath::Vector4> > vec_params;
    std::vector<std::pair<std::string, std::string> > string_params;

    bool release() { *this = SharedLocation(); return true; }
};

class RoxLocation : public RoxSceneShared<SharedLocation>
{
public:
    bool load(const char* name);
    void unload();

public:
    int addMesh(const RoxTags& tg, const RoxTransform& tr) { return addMesh(0, tg, tr); }
    int addMesh(const char* mesh_name, const RoxTags& tg, const RoxTransform& tr);
    void removeMesh(int idx) { m_meshes.remove(idx); }

    int getMeshesCount() const { return m_meshes.getCount(); }
    const RoxMesh& getMesh(int idx) const { return m_meshes.get(idx).m; }
    RoxMesh& modifyMesh(int idx, bool need_apply = true);

    int getMeshesCount(const char* tag) const { return m_meshes.getCount(tag); }
    const RoxMesh& getMesh(const char* tag, int idx) const { return m_meshes.get(tag, idx).m; }
    RoxMesh& modifyMesh(const char* tag, int idx, bool need_apply = true);

    void setMeshVisible(int idx, bool visible) { m_meshes.get(idx).visible = visible; }
    bool isMeshVisible(int idx) const { return m_meshes.get(idx).visible; }

public:
    int getMaterialParamsCount() const { return (int)m_material_params.size(); }
    const char* getMaterialParamName(int idx) const;
    const RoxMaterial::ParamProxy& getMaterialParam(int idx) const;
    void setMaterialParam(int idx, const RoxMaterial::Param& p);

public:
    void update(int dt);
    void draw(const char* pass = RoxMaterial::default_pass, const RoxTags& t = 0) const;
    bool raycast(const RoxMath::Ray& ray, int& out_mesh_idx, RaycastHit& out_hit,
                 bool precise_triangles = true, float max_dist = FLT_MAX) const;

public:
    RoxLocation() : m_need_apply(false) {}
    RoxLocation(const char* name) : m_need_apply(false) { load(name); }

public:
    static bool loadText(SharedLocation& res, ResourceData& data, const char* name);

private:
    struct LocationMesh
    {
        RoxMesh m;
        bool visible;
        bool need_apply;

        LocationMesh() : visible(false), need_apply(false) {}
    };

    RoxMemory::RoxTagList<LocationMesh> m_meshes;
    mutable std::vector<bool> m_draw_cache;
    std::vector<std::pair<std::string, RoxMaterial::ParamProxy> > m_material_params;
    bool m_need_apply;
};

}
