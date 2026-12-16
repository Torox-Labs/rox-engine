#include "rox_test_framework.h"

#include "RoxMath/RoxConstants.h"
#include "RoxMath/RoxMatrix.h"
#include "RoxMath/RoxQuaternion.h"
#include "RoxMath/RoxRay.h"
#include "RoxRender/IRoxRenderAPI.h"
#include "RoxRender/RoxTransform.h"
#include "RoxScene/RoxAnimation.h"
#include "RoxScene/RoxCamera.h"
#include "RoxScene/RoxMesh.h"

#include <cmath>
#include <limits>
#include <utility>

namespace
{

struct AdditionalDataCounters
{
    int live = 0;
    int destroyed = 0;
    int cloned = 0;
};

struct TrackedAdditionalData final : public RoxScene::SharedMesh::AdditionalData
{
    AdditionalDataCounters* counters;
    int value;

    TrackedAdditionalData(AdditionalDataCounters* c, int v) : counters(c), value(v)
    {
        ++counters->live;
    }

    ~TrackedAdditionalData() override
    {
        --counters->live;
        ++counters->destroyed;
    }

    const char* type() override { return "tracked"; }

    RoxScene::SharedMesh::AdditionalData* clone() const override
    {
        ++counters->cloned;
        return new TrackedAdditionalData(counters, value);
    }
};

struct UnclonableAdditionalData final : public RoxScene::SharedMesh::AdditionalData
{
    AdditionalDataCounters* counters;

    explicit UnclonableAdditionalData(AdditionalDataCounters* c) : counters(c)
    {
        ++counters->live;
    }

    ~UnclonableAdditionalData() override
    {
        --counters->live;
        ++counters->destroyed;
    }
};

class RecordingRenderApi final : public RoxRender::IRoxRenderAPI
{
public:
    int drawCalls = 0;

    int createVertexBuffer(const void*, uint, uint, RoxRender::RoxVBO::USAGE_HINT) override
    {
        return 0;
    }

    void draw(const State&) override
    {
        ++drawCalls;
    }
};

class RenderApiGuard
{
public:
    explicit RenderApiGuard(RoxRender::IRoxRenderAPI* api)
        : m_prev(&RoxRender::getAPIInterface())
    {
        RoxRender::setRenderAPI(api);
    }

    ~RenderApiGuard()
    {
        RoxRender::setRenderAPI(m_prev);
    }

private:
    RoxRender::IRoxRenderAPI* m_prev;
};

class CameraAndCullGuard
{
public:
    CameraAndCullGuard(const RoxScene::RoxCameraProxy& cam, bool enableCull)
        : m_prevCam(RoxScene::getCameraProxy())
        , m_prevCull(RoxScene::RoxMesh::isFrustumCullEnabled())
    {
        RoxScene::setCamera(cam);
        RoxScene::RoxMesh::setFrustumCull(enableCull);
    }

    ~CameraAndCullGuard()
    {
        RoxScene::setCamera(m_prevCam);
        RoxScene::RoxMesh::setFrustumCull(m_prevCull);
    }

private:
    RoxScene::RoxCameraProxy m_prevCam;
    bool m_prevCull;
};

class OrientationMatrixGuard
{
public:
    OrientationMatrixGuard() = default;
    ~OrientationMatrixGuard()
    {
        RoxRender::RoxTransform::get().setOrientationMatrix(RoxMath::Matrix4());
    }
};

float quatNorm(const RoxMath::Quaternion& q)
{
    return std::sqrt(q.v.lengthSq() + q.w * q.w);
}

} // namespace

ROX_TEST(B3_H27_SharedMeshRuleOf5AndMaterialBounds)
{
    AdditionalDataCounters counters;

    // Destructor frees add_data
    {
        RoxScene::SharedMesh m;
        m.add_data = new TrackedAdditionalData(&counters, 42);
        ROX_EXPECT_EQ(counters.live, 1);
    }
    ROX_EXPECT_EQ(counters.live, 0);
    ROX_EXPECT_EQ(counters.destroyed, 1);

    // release() followed by destructor does not double-free
    {
        RoxScene::SharedMesh m;
        m.add_data = new TrackedAdditionalData(&counters, 7);
        ROX_EXPECT_TRUE(m.release());
        ROX_EXPECT_TRUE(m.add_data == nullptr);
        ROX_EXPECT_EQ(counters.live, 0);
    }
    ROX_EXPECT_EQ(counters.live, 0);
    ROX_EXPECT_EQ(counters.destroyed, 2);

    // Copy ctor, copy assign (including overwrite and self-assign), move ctor, move assign
    {
        RoxScene::SharedMesh src;
        src.add_data = new TrackedAdditionalData(&counters, 99);

        RoxScene::SharedMesh copyConstructed(src);
        ROX_EXPECT_EQ(counters.live, 2);
        ROX_EXPECT_EQ(counters.cloned, 1);
        ROX_EXPECT_NE(copyConstructed.add_data, src.add_data);
        ROX_EXPECT_EQ(static_cast<TrackedAdditionalData*>(copyConstructed.add_data)->value, 99);

        RoxScene::SharedMesh copyAssigned;
        copyAssigned.add_data = new TrackedAdditionalData(&counters, 1);
        ROX_EXPECT_EQ(counters.live, 3);
        copyAssigned = src;
        ROX_EXPECT_EQ(counters.live, 3);
        ROX_EXPECT_EQ(counters.cloned, 2);
        ROX_EXPECT_EQ(static_cast<TrackedAdditionalData*>(copyAssigned.add_data)->value, 99);

        // Self copy-assignment (use reference alias to avoid compiler self-assign warning)
        RoxScene::SharedMesh& copyAlias = copyAssigned;
        copyAssigned = copyAlias;
        ROX_EXPECT_EQ(counters.live, 3);

        RoxScene::SharedMesh movedConstructed(std::move(copyConstructed));
        ROX_EXPECT_EQ(counters.live, 3);
        ROX_EXPECT_TRUE(copyConstructed.add_data == nullptr);
        ROX_EXPECT_EQ(static_cast<TrackedAdditionalData*>(movedConstructed.add_data)->value, 99);

        RoxScene::SharedMesh movedAssigned;
        movedAssigned.add_data = new TrackedAdditionalData(&counters, 5);
        ROX_EXPECT_EQ(counters.live, 4);
        movedAssigned = std::move(copyAssigned);
        ROX_EXPECT_EQ(counters.live, 3);
        ROX_EXPECT_TRUE(copyAssigned.add_data == nullptr);
        ROX_EXPECT_EQ(static_cast<TrackedAdditionalData*>(movedAssigned.add_data)->value, 99);

        // Fallback AdditionalData without clone() resets safely to nullptr on copy
        RoxScene::SharedMesh unclonable;
        unclonable.add_data = new UnclonableAdditionalData(&counters);
        RoxScene::SharedMesh unclonableCopy(unclonable);
        ROX_EXPECT_TRUE(unclonableCopy.add_data == nullptr);
    }
    ROX_EXPECT_EQ(counters.live, 0);

    // RoxMesh::create(SharedMesh) copy safety + unload
    {
        RoxScene::SharedMesh sm;
        sm.add_data = new TrackedAdditionalData(&counters, 123);

        RoxScene::RoxMesh mesh;
        mesh.create(sm);
        ROX_EXPECT_EQ(counters.live, 2);
        mesh.unload();
    }
    ROX_EXPECT_EQ(counters.live, 0);

    // OOB group material_idx safety in getMaterial and modifyMaterial
    {
        RoxScene::SharedMesh sm;
        RoxScene::RoxMaterial m0;
        m0.setName("mat0");
        sm.materials.push_back(m0);

        RoxScene::SharedMesh::Group gBadLarge;
        gBadLarge.material_idx = 999u;
        sm.groups.push_back(gBadLarge);

        RoxScene::SharedMesh::Group gBadMax;
        gBadMax.material_idx = 0xFFFFFFFFu;
        sm.groups.push_back(gBadMax);

        RoxScene::RoxMesh mesh;
        mesh.create(sm);
        ROX_EXPECT_EQ(std::string(mesh.getMaterial(0).getName()), std::string(""));
        ROX_EXPECT_EQ(std::string(mesh.getMaterial(1).getName()), std::string(""));

        mesh.modifyMaterial(0).setName("patched0");
        ROX_EXPECT_EQ(std::string(mesh.getMaterial(0).getName()), std::string("patched0"));
        ROX_EXPECT_EQ(std::string(mesh.getMaterial(1).getName()), std::string(""));
        mesh.unload();
    }

    // setMaterial checks group index against getGroupsCount() rather than getMaterialsCount()
    {
        RoxScene::SharedMesh sm1;
        sm1.materials.resize(3);
        RoxScene::SharedMesh::Group g0;
        g0.material_idx = 0;
        sm1.groups.push_back(g0);

        RoxScene::RoxMesh mesh1;
        mesh1.create(sm1);
        RoxScene::RoxMaterial replacement;
        replacement.setName("rep");
        ROX_EXPECT_FALSE(mesh1.setMaterial(2, replacement));
        ROX_EXPECT_TRUE(mesh1.setMaterial(0, replacement));
        ROX_EXPECT_EQ(std::string(mesh1.getMaterial(0).getName()), std::string("rep"));
        mesh1.unload();

        RoxScene::SharedMesh sm2;
        sm2.materials.resize(1);
        sm2.groups.resize(3);
        for (int i = 0; i < 3; ++i)
            sm2.groups[i].material_idx = 0;

        RoxScene::RoxMesh mesh2;
        mesh2.create(sm2);
        ROX_EXPECT_TRUE(mesh2.setMaterial(2, replacement));
        ROX_EXPECT_EQ(std::string(mesh2.getMaterial(2).getName()), std::string("rep"));
        mesh2.unload();
    }
}

ROX_TEST(B3_H38_AnimatedBoneExtendUpdatesGroupAabbAndRotatesScale)
{
    RecordingRenderApi api;
    RenderApiGuard apiGuard(&api);

    RoxScene::RoxCameraProxy camProxy(RoxScene::RoxCamera{});
    camProxy->setProj(RoxMath::AngleDeg(60.0f), 1.0f, 0.1f, 100.0f);
    camProxy->setPos(0.0f, 0.0f, -40.0f);
    camProxy->setRot(RoxMath::Vector3(0.0f, 0.0f, -1.0f));
    CameraAndCullGuard camGuard(camProxy, true);

    RoxScene::SharedMesh sm;
    sm.aabb = RoxMath::Aabb(RoxMath::Vector3(-1.0f, -1.0f, -1.0f), RoxMath::Vector3(1.0f, 1.0f, 1.0f));

    RoxScene::RoxMaterial mat;
    mat.getDefaultPass();
    sm.materials.push_back(mat);

    const float verts[9] = {
        0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f
    };
    sm.vbo.setVertexData(verts, sizeof(float) * 3, 3);

    RoxScene::SharedMesh::Group g;
    g.name = "body";
    g.aabb = RoxMath::Aabb(RoxMath::Vector3(-1.0f, -1.0f, -1.0f), RoxMath::Vector3(1.0f, 1.0f, 1.0f));
    g.material_idx = 0;
    g.offset = 0;
    g.count = 3;
    g.elem_type = RoxRender::RoxVBO::TRIANGLES;
    sm.groups.push_back(g);

    const int boneIdx = sm.skeleton.addBone("root", RoxMath::Vector3(0.0f, 0.0f, 0.0f));
    ROX_EXPECT_EQ(boneIdx, 0);
    sm.aabb_bone_extends.push_back(RoxScene::SharedMesh::AabbBoneExtend{ boneIdx, 1.0f });

    RoxScene::RoxMesh mesh;
    mesh.create(sm);
    mesh.setBonePos(0, RoxMath::Vector3(0.0f, 0.0f, -50.0f), false);

    // Camera is at z = -40 looking toward -Z; origin (0,0,0) is behind the camera,
    // so stale group AABB at origin would be culled unless updated from bone extends.
    mesh.drawGroup(0);
    ROX_EXPECT_EQ(api.drawCalls, 1);

    // Non-uniform scale (10, 1, 1) rotated by 90 deg around Z must rotate radius extents onto Y.
    mesh.setBonePos(0, RoxMath::Vector3(0.0f, 0.0f, 0.0f), false);
    mesh.setScale(10.0f, 1.0f, 1.0f);
    mesh.setRot(RoxMath::Quaternion(RoxMath::Vector3(0.0f, 0.0f, 1.0f), RoxMath::AngleDeg(90.0f)));
    const RoxMath::Aabb& rotatedAabb = mesh.getAabb();
    ROX_EXPECT_TRUE(rotatedAabb.delta.y >= 9.9f);
    ROX_EXPECT_NEAR(rotatedAabb.delta.x, 1.0f, 1e-4f);

    mesh.unload();
}

ROX_TEST(B3_M19_MeshUpdateSkeletonNormalizesBlendedQuaternion)
{
    RoxScene::SharedMesh sm;
    sm.skeleton.addBone("bone0", RoxMath::Vector3(0.0f, 0.0f, 0.0f));

    RoxScene::SharedAnimation sa;
    const int animBone = sa.anim.addBone("bone0");
    sa.anim.addBoneRotFrame(animBone, 0, RoxMath::Quaternion(0.0f, 0.0f, 0.0f, -1.0f));
    sa.anim.addBoneRotFrame(animBone, 1000, RoxMath::Quaternion(0.0f, 0.0f, 0.0f, -1.0f));

    RoxScene::RoxAnimation anim;
    anim.create(sa);
    anim.setWeight(0.5f);
    anim.setLoop(false);

    RoxScene::RoxMesh mesh;
    mesh.create(sm);
    mesh.setAnim(anim, 0, false);
    mesh.update(100);

    const RoxMath::Quaternion q = mesh.getBoneRot(0, true);
    ROX_EXPECT_TRUE(std::isfinite(q.v.x) && std::isfinite(q.v.y) &&
                  std::isfinite(q.v.z) && std::isfinite(q.w));
    ROX_EXPECT_NEAR(quatNorm(q), 1.0f, 1e-4f);

    mesh.unload();
    anim.unload();
}

ROX_TEST(B3_M20_AnimSetTimeLargeAndInfiniteLoop)
{
    RoxScene::SharedMesh sm;
    sm.skeleton.addBone("bone0", RoxMath::Vector3(0.0f, 0.0f, 0.0f));

    RoxScene::SharedAnimation sa;
    const int animBone = sa.anim.addBone("bone0");
    sa.anim.addBonePosFrame(animBone, 0, RoxMath::Vector3(0.0f, 0.0f, 0.0f));
    sa.anim.addBonePosFrame(animBone, 1000, RoxMath::Vector3(1.0f, 0.0f, 0.0f));

    RoxScene::RoxAnimation anim;
    anim.create(sa);
    anim.setLoop(true);
    RoxScene::RoxAnimationProxy animProxy(anim);

    RoxScene::RoxMesh mesh;
    mesh.create(sm);
    mesh.setAnim(animProxy, 0, false);

    animProxy->setSpeed(1.0e9f);
    mesh.update(100);
    ROX_EXPECT_TRUE(mesh.getAnimTime(0) < 1000u);

    animProxy->setSpeed(std::numeric_limits<float>::infinity());
    mesh.update(10);
    ROX_EXPECT_EQ(mesh.getAnimTime(0), 0u);

    animProxy->setSpeed(-1.0e-9f);
    mesh.update(1);
    ROX_EXPECT_TRUE(mesh.getAnimTime(0) < 1000u);

    mesh.unload();
    animProxy->unload();
    anim.unload();
}

ROX_TEST(B3_M24_InvertedAabbRejectedInMeshAndRaycast)
{
    RoxScene::SharedMesh sm;
    sm.aabb.origin = RoxMath::Vector3(0.0f, 0.0f, 0.0f);
    sm.aabb.delta = RoxMath::Vector3(-5.0f, -5.0f, -5.0f);

    RoxScene::SharedMesh::Group g;
    g.aabb.origin = RoxMath::Vector3(0.0f, 0.0f, 0.0f);
    g.aabb.delta = RoxMath::Vector3(-5.0f, -5.0f, -5.0f);
    g.offset = 0;
    g.count = 3;
    g.elem_type = RoxRender::RoxVBO::TRIANGLES;
    sm.groups.push_back(g);

    sm.collision_positions.push_back(RoxMath::Vector3(-1.0f, -1.0f, 0.0f));
    sm.collision_positions.push_back(RoxMath::Vector3(1.0f, -1.0f, 0.0f));
    sm.collision_positions.push_back(RoxMath::Vector3(0.0f, 1.0f, 0.0f));

    RoxScene::RoxMesh mesh;
    mesh.create(sm);

    ROX_EXPECT_FALSE(mesh.hasAabb());

    const RoxMath::Ray ray(RoxMath::Vector3(0.0f, 0.0f, 5.0f), RoxMath::Vector3(0.0f, 0.0f, -1.0f));
    RoxScene::RaycastHit hit;
    ROX_EXPECT_TRUE(mesh.raycast(ray, hit, true));
    ROX_EXPECT_NEAR(hit.distance, 5.0f, 1e-4f);
    ROX_EXPECT_EQ(hit.group_idx, 0);

    mesh.unload();
}

ROX_TEST(B3_M25_CameraFrustumInvalidatedOnOrientationMatrixChange)
{
    OrientationMatrixGuard orientGuard;
    RoxRender::RoxTransform::get().setOrientationMatrix(RoxMath::Matrix4());

    RoxScene::RoxCamera cam;
    cam.setProj(RoxMath::AngleDeg(90.0f), 1.0f, 0.1f, 100.0f);
    cam.setPos(0.0f, 0.0f, 0.0f);
    cam.setRot(RoxMath::Vector3(0.0f, 0.0f, -1.0f));

    const RoxMath::Vector3 cornerInIdentity(9.0f, 9.0f, -10.0f);
    const RoxMath::Vector3 axisOutIdentity(12.0f, 0.0f, -10.0f);

    // Prime frustum cache under identity orientation
    ROX_EXPECT_TRUE(cam.getFrustum().testIntersect(cornerInIdentity));
    ROX_EXPECT_FALSE(cam.getFrustum().testIntersect(axisOutIdentity));

    // Rotate global orientation matrix by 45 degrees around Z without touching camera
    const RoxMath::Matrix4 rot45 = RoxMath::Matrix4().rotate(RoxMath::AngleDeg(45.0f), 0.0f, 0.0f, 1.0f);
    RoxRender::RoxTransform::get().setOrientationMatrix(rot45);

    ROX_EXPECT_FALSE(cam.getFrustum().testIntersect(cornerInIdentity));
    ROX_EXPECT_TRUE(cam.getFrustum().testIntersect(axisOutIdentity));
}

ROX_TEST(B3_L12_CameraSetRotZeroPreservesOrientation)
{
    RoxScene::RoxCamera cam;
    cam.setRot(RoxMath::Vector3(0.0f, 0.0f, -1.0f));
    const RoxMath::Vector3 initialDir = cam.getDir();

    cam.setRot(RoxMath::Vector3(0.0f, 0.0f, 0.0f));
    const RoxMath::Vector3 afterZero = cam.getDir();
    ROX_EXPECT_NEAR(afterZero.x, initialDir.x, 1e-4f);
    ROX_EXPECT_NEAR(afterZero.y, initialDir.y, 1e-4f);
    ROX_EXPECT_NEAR(afterZero.z, initialDir.z, 1e-4f);

    cam.setRot(RoxMath::Vector3(1.0e-8f, 0.0f, 0.0f));
    const RoxMath::Vector3 afterTiny = cam.getDir();
    ROX_EXPECT_NEAR(afterTiny.x, initialDir.x, 1e-4f);
    ROX_EXPECT_NEAR(afterTiny.y, initialDir.y, 1e-4f);
    ROX_EXPECT_NEAR(afterTiny.z, initialDir.z, 1e-4f);

    const float qnan = std::numeric_limits<float>::quiet_NaN();
    cam.setRot(RoxMath::Vector3(qnan, 0.0f, 0.0f));
    const RoxMath::Vector3 afterNan = cam.getDir();
    ROX_EXPECT_NEAR(afterNan.x, initialDir.x, 1e-4f);
    ROX_EXPECT_NEAR(afterNan.y, initialDir.y, 1e-4f);
    ROX_EXPECT_NEAR(afterNan.z, initialDir.z, 1e-4f);
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
