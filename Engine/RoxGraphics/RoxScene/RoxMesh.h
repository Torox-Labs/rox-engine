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
#include "RoxAnimation.h"
#include "RoxMemory/RoxMemoryReader.h"
#include "RoxRender/RoxVBO.h"
#include "RoxRender/RoxSkeleton.h"
#include "RoxMath/RoxAabb.h"
#include "RoxMath/RoxRay.h"
#include "RoxTransform.h"
#include <cfloat>
#include <utility>

namespace RoxScene
{

struct RaycastHit
{
    float distance;
    RoxMath::Vector3 point;
    RoxMath::Vector3 normal;
    int group_idx;

    RaycastHit() : distance(0.0f), group_idx(-1) {}
};

struct SharedMesh
{
    RoxRender::RoxVBO vbo;

    RoxMath::Aabb aabb;

    struct AabbBoneExtend
    {
        int idx;
        float radius;
    };
    std::vector<AabbBoneExtend> aabb_bone_extends;

    struct Group
    {
        std::string name;
        RoxMath::Aabb aabb;
        unsigned int material_idx;
        unsigned int offset;
        unsigned int count;
        RoxRender::RoxVBO::ELEMENT_TYPE elem_type;

        Group() : material_idx(0), offset(0), count(0), elem_type(RoxRender::RoxVBO::TRIANGLES) {}
    };

    std::vector<Group> groups;
    std::vector<RoxMaterial> materials;
    RoxRender::RoxSkeleton skeleton;
    std::vector<RoxMath::Vector3> collision_positions;
    std::vector<unsigned int> collision_indices;

    struct MiscInfo
    {
        std::string name, type;
        std::vector<std::pair<std::string, std::string> > string_params;
        std::vector<std::pair<std::string, RoxMath::Vector4> > vec4_params;
    };
    std::vector<MiscInfo> misc;

    struct AdditionalData
    {
        virtual const char* type() { return 0; }
        virtual AdditionalData* clone() const { return 0; }
        virtual ~AdditionalData() {}
    };

    bool release()
    {
        aabb = RoxMath::Aabb();
        vbo.release();
        groups.clear();
        materials.clear();
        skeleton = RoxRender::RoxSkeleton();
        collision_positions.clear();
        collision_indices.clear();

        if (add_data)
        {
            delete add_data;
            add_data = 0;
        }
        return true;
    }

    SharedMesh() : add_data(0) {}

    ~SharedMesh()
    {
        delete add_data;
        add_data = 0;
    }

    SharedMesh(const SharedMesh& other)
        : vbo(other.vbo)
        , aabb(other.aabb)
        , aabb_bone_extends(other.aabb_bone_extends)
        , groups(other.groups)
        , materials(other.materials)
        , skeleton(other.skeleton)
        , collision_positions(other.collision_positions)
        , collision_indices(other.collision_indices)
        , misc(other.misc)
        , add_data(other.add_data ? other.add_data->clone() : 0)
    {
    }

    SharedMesh& operator=(const SharedMesh& other)
    {
        if (this == &other)
            return *this;

        AdditionalData* cloned = other.add_data ? other.add_data->clone() : 0;
        vbo = other.vbo;
        aabb = other.aabb;
        aabb_bone_extends = other.aabb_bone_extends;
        groups = other.groups;
        materials = other.materials;
        skeleton = other.skeleton;
        collision_positions = other.collision_positions;
        collision_indices = other.collision_indices;
        misc = other.misc;
        delete add_data;
        add_data = cloned;
        return *this;
    }

    SharedMesh(SharedMesh&& other)
        : vbo(std::move(other.vbo))
        , aabb(std::move(other.aabb))
        , aabb_bone_extends(std::move(other.aabb_bone_extends))
        , groups(std::move(other.groups))
        , materials(std::move(other.materials))
        , skeleton(std::move(other.skeleton))
        , collision_positions(std::move(other.collision_positions))
        , collision_indices(std::move(other.collision_indices))
        , misc(std::move(other.misc))
        , add_data(other.add_data)
    {
        other.add_data = 0;
    }

    SharedMesh& operator=(SharedMesh&& other)
    {
        if (this == &other)
            return *this;

        delete add_data;
        add_data = other.add_data;
        other.add_data = 0;
        vbo = std::move(other.vbo);
        aabb = std::move(other.aabb);
        aabb_bone_extends = std::move(other.aabb_bone_extends);
        groups = std::move(other.groups);
        materials = std::move(other.materials);
        skeleton = std::move(other.skeleton);
        collision_positions = std::move(other.collision_positions);
        collision_indices = std::move(other.collision_indices);
        misc = std::move(other.misc);
        return *this;
    }

    AdditionalData* add_data;
};

class RoxMeshInternal : public RoxSceneShared<SharedMesh>
{
    friend class RoxMesh;

public:
    const RoxTransform& getTransform() const { return m_transform; }
    const RoxRender::RoxSkeleton& getSkeleton() const { updateSkeleton(); return m_skeleton; }
    int getBonesCount() const { return m_skeleton.getBonesCount(); }
    const char* getBoneName(int idx) const { return m_skeleton.getBoneName(idx); }
    int getBoneIdx(const char* name) const { return m_skeleton.getBoneIdx(name); }

private:
    RoxMeshInternal() : m_need_update_skeleton(true), m_recalc_aabb(true), m_has_aabb(false) {}

    void drawGroup(int idx, const char* pass_name) const;
    bool initFromShared();

    int getMaterialsCount() const;
    const RoxMaterial& mat(int idx) const; //idx must be valid
    int getMatIdx(int group_idx) const;

    struct AppliedAnim
    {
        int layer;
        float time;
        std::vector<int> bones_map;
        RoxAnimationProxy anim;
        unsigned int version;
        bool full_weight;
        bool lerp;

        AppliedAnim() : layer(0), time(0), version(0), full_weight(false), lerp(false) {}
    };

    void animUpdateMapping(AppliedAnim& anim);
    void animSetTime(AppliedAnim& anim, float time);
    bool isAnimFinished(int layer = 0) const;

    void update(unsigned int dt);
    void updateSkeleton() const;

    void updateAabbTransform() const;

private:
    enum BoneControlMode
    {
        BONE_FREE,
        BONE_ADDITIVE,
        BONE_OVERRIDE
    };

    struct BoneControl
    {
        RoxMath::Vector3 pos;
        BoneControlMode pos_ctrl;
        RoxMath::Quaternion rot;
        BoneControlMode rot_ctrl;

        BoneControl() : pos_ctrl(BONE_FREE), rot_ctrl(BONE_FREE) {}
    };

    RoxTransform m_transform;

    mutable bool m_need_update_skeleton;
    mutable RoxRender::RoxSkeleton m_skeleton;
    std::vector<AppliedAnim> m_anims;
    typedef std::map<int, BoneControl> BoneControlMap;
    BoneControlMap m_bone_controls;

    std::vector<int> m_replaced_materials_idx;
    std::vector<RoxMaterial> m_replaced_materials;

    mutable bool m_recalc_aabb;
    mutable RoxMath::Aabb m_aabb;
    bool m_has_aabb;

    struct Group
    {
        mutable RoxMath::Aabb aabb;
        bool has_aabb;

        Group() : has_aabb(false) {}
    };

    std::vector<Group> m_groups;
};

class RoxMesh
{
public:
    bool load(const char* name);
    void unload();

    void create(const SharedMesh& res);

    const char* getName() const { return internal().getName(); }

    void update(unsigned int dt);
    void draw(const char* pass_name = RoxMaterial::default_pass) const;
    void drawGroup(int group_idx, const char* pass_name = RoxMaterial::default_pass) const;
    bool hasPass(const char* pass_name) const;

    const RoxMath::Aabb& getAabb() const;
    bool hasAabb() const { return internal().m_has_aabb; }
    const RoxMath::Aabb& getLocalAabb() const;
    bool raycast(const RoxMath::Ray& ray, RaycastHit& out_hit,
                 bool precise_triangles = true, float max_dist = FLT_MAX) const;

    // transform
    const RoxMath::Vector3& getPos() const { return internal().m_transform.getPos(); }
    const RoxMath::Quaternion& getRot() const { return internal().m_transform.getRot(); }
    const RoxMath::Vector3& getScale() const { return internal().m_transform.getScale(); }
    void setPos(float x, float y, float z) { m_internal.m_transform.setPos(x, y, z); m_internal.m_recalc_aabb = true; }
    void setPos(const RoxMath::Vector3& pos) { m_internal.m_transform.setPos(pos); m_internal.m_recalc_aabb = true; }
    void setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll);
    void setRot(const RoxMath::Quaternion& rot) { m_internal.m_transform.setRot(rot); m_internal.m_recalc_aabb = true; }
    void setScale(float sx, float sy, float sz) { m_internal.m_transform.setScale(sx, sy, sz); m_internal.m_recalc_aabb = true; }
    void setScale(const RoxMath::Vector3& s) { m_internal.m_transform.setScale(s.x, s.y, s.z); m_internal.m_recalc_aabb = true; }
    void setScale(float s) { setScale(s, s, s); }
    void setTransform(const RoxTransform& t) { m_internal.m_transform = t; m_internal.m_recalc_aabb = true; }

    // groups
    int getGroupsCount() const;
    const char* getGroupName(int group_idx) const;
    const RoxMaterial& getMaterial(int group_idx) const;
    RoxMaterial& modifyMaterial(int group_idx);
    bool setMaterial(int group_idx, const RoxMaterial& mat);

    // skeleton
    const RoxRender::RoxSkeleton& getSkeleton() const { return internal().getSkeleton(); }
    int getBonesCount() const { return internal().getBonesCount(); }
    const char* getBoneName(int idx) const { return internal().getBoneName(idx); }
    int getBoneIdx(const char* name) const { return internal().getBoneIdx(name); }
    RoxMath::Vector3 getBonePos(int bone_idx, bool local = false, bool ignore_animations = false) const;
    RoxMath::Quaternion getBoneRot(int bone_idx, bool local = false) const;
    RoxMath::Vector3 getBonePos(const char* name, bool local = false, bool ignore_animations = false) const
    {
        return getBonePos(getBoneIdx(name), local, ignore_animations);
    }
    RoxMath::Quaternion getBoneRot(const char* name, bool local = false) const { return getBoneRot(getBoneIdx(name), local); }
    void setBonePos(int bone_idx, const RoxMath::Vector3& pos, bool additive);
    void setBoneRot(int bone_idx, const RoxMath::Quaternion& rot, bool additive);

    // animation
    void setAnim(const RoxAnimation& anim, int layer = 0, bool lerp = false) { setAnim(RoxAnimationProxy(anim), layer, lerp); }
    void setAnim(const RoxAnimationProxy& anim, int layer = 0, bool lerp = false);
    void removeAnim(int layer = 0) { setAnim(RoxAnimationProxy(), layer); }
    const RoxAnimationProxy& getAnim(int layer = 0) const;
    unsigned int getAnimTime(int layer = 0) const;
    bool isAnimFinished(int layer = 0) const;
    void setAnimTime(unsigned int time, int layer = 0);

public:
    RoxMesh() {}
    RoxMesh(const char* name) { *this = RoxMesh(); load(name); }

public:
    static void setResourcesPrefix(const char* prefix) { RoxMeshInternal::setResourcesPrefix(prefix); }
    static void registerLoadFunction(RoxMeshInternal::LoadFunction function, bool clear_default = true) { RoxMeshInternal::registerLoadFunction(function, clear_default); }
public:
    static bool isFrustumCullEnabled();
    static void setFrustumCull(bool enable);

public:
    static bool loadRms(SharedMesh& res, ResourceData& data, const char* name);
    static bool loadRmsMeshSection(SharedMesh& res, const void* data, size_t size, int version);
    static bool loadRmsSkeletonSection(SharedMesh& res, const void* data, size_t size, int version);
    static bool loadRmsMaterialSection(SharedMesh& res, const void* data, size_t size, int version);
    static bool loadRmsMaterialSection(SharedMesh& res, const void* data, size_t size, int version, const char* base_path);
    static bool loadRmsGeneralSection(SharedMesh& res, const void* data, size_t size, int version);

    const RoxMeshInternal& internal() const { return m_internal; }

private:
    RoxMeshInternal m_internal;
};

}
