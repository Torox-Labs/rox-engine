#include "rox_test_framework.h"

#include "RoxFormats/RoxMathExprParser.h"
#include "RoxMath/RoxAabb.h"
#include "RoxMath/RoxAngle.h"
#include "RoxMath/RoxBezier.h"
#include "RoxMath/RoxConstants.h"
#include "RoxMath/RoxFrustum.h"
#include "RoxMath/RoxMatrix.h"
#include "RoxMath/RoxQuadtree.h"
#include "RoxMath/RoxQuaternion.h"
#include "RoxMath/RoxRay.h"
#include "RoxMath/RoxVector.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace
{

bool containsId(const std::vector<int>& ids, int target)
{
    return std::find(ids.begin(), ids.end(), target) != ids.end();
}

float quatNorm(const RoxMath::Quaternion& q)
{
    return std::sqrt(q.v.lengthSq() + q.w * q.w);
}

bool isFiniteQuat(const RoxMath::Quaternion& q)
{
    return std::isfinite(q.v.x) && std::isfinite(q.v.y) &&
           std::isfinite(q.v.z) && std::isfinite(q.w);
}

} // namespace

ROX_TEST(B2_C20_QuaternionFromToEdgeCases)
{
    {
        const RoxMath::Quaternion q(RoxMath::Vector3(1.0f, 0.0f, 0.0f), RoxMath::Vector3(-1.0f, 0.0f, 0.0f));
        ROX_EXPECT_TRUE(isFiniteQuat(q));
        ROX_EXPECT_NEAR(quatNorm(q), 1.0f, 1e-5f);
        const RoxMath::Vector3 r = q.rotate(RoxMath::Vector3(1.0f, 0.0f, 0.0f));
        ROX_EXPECT_NEAR(r.x, -1.0f, 1e-4f);
        ROX_EXPECT_NEAR(r.y, 0.0f, 1e-4f);
        ROX_EXPECT_NEAR(r.z, 0.0f, 1e-4f);
    }

    {
        const RoxMath::Vector3 a(1.0f, 2.0f, 3.0f);
        const RoxMath::Vector3 b(-1.1f, -2.2f, -3.3f);
        const RoxMath::Quaternion q(a, b);
        ROX_EXPECT_TRUE(isFiniteQuat(q));
        ROX_EXPECT_NEAR(quatNorm(q), 1.0f, 1e-5f);
        const RoxMath::Vector3 ua = RoxMath::Vector3::normalize(a);
        const RoxMath::Vector3 ra = q.rotate(ua);
        ROX_EXPECT_NEAR(ra.x, -ua.x, 1e-4f);
        ROX_EXPECT_NEAR(ra.y, -ua.y, 1e-4f);
        ROX_EXPECT_NEAR(ra.z, -ua.z, 1e-4f);
    }

    {
        const RoxMath::Quaternion qHuge1(RoxMath::Vector3(1e10f, 0.0f, 0.0f), RoxMath::Vector3(0.0f, 1e10f, 0.0f));
        ROX_EXPECT_TRUE(isFiniteQuat(qHuge1));
        ROX_EXPECT_NEAR(quatNorm(qHuge1), 1.0f, 1e-5f);
        const RoxMath::Vector3 r = qHuge1.rotate(RoxMath::Vector3(1.0f, 0.0f, 0.0f));
        ROX_EXPECT_NEAR(r.x, 0.0f, 1e-4f);
        ROX_EXPECT_NEAR(r.y, 1.0f, 1e-4f);
        ROX_EXPECT_NEAR(r.z, 0.0f, 1e-4f);

        const RoxMath::Quaternion qHuge2(RoxMath::Vector3(1e20f, 0.0f, 0.0f), RoxMath::Vector3(-1e20f, 0.0f, 0.0f));
        ROX_EXPECT_TRUE(isFiniteQuat(qHuge2));
        ROX_EXPECT_NEAR(quatNorm(qHuge2), 1.0f, 1e-5f);
        const RoxMath::Vector3 r2 = qHuge2.rotate(RoxMath::Vector3(1.0f, 0.0f, 0.0f));
        ROX_EXPECT_NEAR(r2.x, -1.0f, 1e-4f);
    }

    {
        const RoxMath::Quaternion qSame(RoxMath::Vector3(3.0f, 4.0f, 5.0f), RoxMath::Vector3(6.0f, 8.0f, 10.0f));
        ROX_EXPECT_TRUE(isFiniteQuat(qSame));
        ROX_EXPECT_NEAR(qSame.w, 1.0f, 1e-5f);

        const RoxMath::Quaternion qZero(RoxMath::Vector3::zero(), RoxMath::Vector3(1.0f, 0.0f, 0.0f));
        ROX_EXPECT_TRUE(isFiniteQuat(qZero));
        ROX_EXPECT_NEAR(qZero.w, 1.0f, 1e-5f);
    }
}

ROX_TEST(B2_H33_Vector4MinusEquals)
{
    RoxMath::Vector4 v(1.0f, 2.0f, 3.0f, 4.0f);
    v -= RoxMath::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
    ROX_EXPECT_NEAR(v.x, 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(v.y, 1.0f, 1e-6f);
    ROX_EXPECT_NEAR(v.z, 2.0f, 1e-6f);
    ROX_EXPECT_NEAR(v.w, 3.0f, 1e-6f);

    RoxFormats::RoxMathExprParser p("vec4(1, 2, 3, 4) - vec4(1, 1, 1, 1)");
    const RoxMath::Vector4 pv = p.calculateVec4();
    ROX_EXPECT_NEAR(pv.x, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(pv.y, 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(pv.z, 2.0f, 1e-5f);
    ROX_EXPECT_NEAR(pv.w, 3.0f, 1e-5f);
}

ROX_TEST(B2_H34_AabbSqDistZeroClamping)
{
    RoxMath::Aabb box;
    box.origin = RoxMath::Vector3(0.0f, 0.0f, 0.0f);
    box.delta = RoxMath::Vector3(10.0f, 10.0f, 10.0f);

    ROX_EXPECT_NEAR(box.sqDist(RoxMath::Vector3(0.0f, 0.0f, 0.0f)), 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(box.sqDist(RoxMath::Vector3(10.0f, 0.0f, 0.0f)), 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(box.sqDist(RoxMath::Vector3(15.0f, 0.0f, 0.0f)), 25.0f, 1e-5f);
    ROX_EXPECT_NEAR(box.sqDist(RoxMath::Vector3(13.0f, 14.0f, 0.0f)), 25.0f, 1e-5f);
}

ROX_TEST(B2_H35_RayNaNRejectionsAndValidHits)
{
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const RoxMath::Vector3 nanVec(qnan, 0.0f, 0.0f);

    const RoxMath::Aabb unitBox(RoxMath::Vector3(-1.0f, -1.0f, -1.0f), RoxMath::Vector3(1.0f, 1.0f, 1.0f));
    const RoxMath::Vector3 tri0(-1.0f, -1.0f, 0.0f);
    const RoxMath::Vector3 tri1(1.0f, -1.0f, 0.0f);
    const RoxMath::Vector3 tri2(0.0f, 1.0f, 0.0f);
    const RoxMath::Vector3 sphereCenter(0.0f, 0.0f, 0.0f);
    const RoxMath::Vector3 planePoint(0.0f, 0.0f, 0.0f);
    const RoxMath::Vector3 planeNormal(0.0f, 0.0f, 1.0f);

    RoxMath::Ray nanOriginRay;
    nanOriginRay.origin = nanVec;
    nanOriginRay.dir = RoxMath::Vector3(0.0f, 0.0f, -1.0f);

    RoxMath::Ray nanDirRay;
    nanDirRay.origin = RoxMath::Vector3(0.0f, 0.0f, 5.0f);
    nanDirRay.dir = nanVec;

    float t = -1.0f;
    ROX_EXPECT_FALSE(nanOriginRay.testIntersect(unitBox));
    ROX_EXPECT_FALSE(nanOriginRay.testIntersect(unitBox, t));
    ROX_EXPECT_FALSE(nanDirRay.testIntersect(unitBox, t));
    ROX_EXPECT_FALSE(nanOriginRay.testIntersectTriangle(tri0, tri1, tri2, t));
    ROX_EXPECT_FALSE(nanDirRay.testIntersectTriangle(tri0, tri1, tri2, t));
    ROX_EXPECT_FALSE(nanOriginRay.testIntersectSphere(sphereCenter, 2.0f, t));
    ROX_EXPECT_FALSE(nanDirRay.testIntersectSphere(sphereCenter, 2.0f, t));
    ROX_EXPECT_FALSE(nanOriginRay.testIntersectPlane(planePoint, planeNormal, t));
    ROX_EXPECT_FALSE(nanDirRay.testIntersectPlane(planePoint, planeNormal, t));

    const RoxMath::Ray validRay(RoxMath::Vector3(0.0f, 0.0f, 5.0f), RoxMath::Vector3(0.0f, 0.0f, -1.0f));
    RoxMath::Aabb nanBox = unitBox;
    nanBox.origin.x = qnan;
    ROX_EXPECT_FALSE(validRay.testIntersect(nanBox, t));
    ROX_EXPECT_FALSE(validRay.testIntersect(unitBox, t, qnan));
    ROX_EXPECT_FALSE(validRay.testIntersectTriangle(nanVec, tri1, tri2, t));
    ROX_EXPECT_FALSE(validRay.testIntersectTriangle(tri0, tri1, tri2, t, nullptr, false, qnan));
    ROX_EXPECT_FALSE(validRay.testIntersectSphere(nanVec, 1.0f, t));
    ROX_EXPECT_FALSE(validRay.testIntersectSphere(sphereCenter, qnan, t));
    ROX_EXPECT_FALSE(validRay.testIntersectSphere(sphereCenter, 1.0f, t, qnan));
    ROX_EXPECT_FALSE(validRay.testIntersectPlane(nanVec, planeNormal, t));
    ROX_EXPECT_FALSE(validRay.testIntersectPlane(planePoint, nanVec, t));
    ROX_EXPECT_FALSE(validRay.testIntersectPlane(planePoint, planeNormal, t, qnan));

    ROX_EXPECT_TRUE(validRay.testIntersect(unitBox, t));
    ROX_EXPECT_NEAR(t, 4.0f, 1e-5f);
    ROX_EXPECT_TRUE(validRay.testIntersectTriangle(tri0, tri1, tri2, t));
    ROX_EXPECT_NEAR(t, 5.0f, 1e-5f);
    ROX_EXPECT_TRUE(validRay.testIntersectSphere(sphereCenter, 1.0f, t));
    ROX_EXPECT_NEAR(t, 4.0f, 1e-5f);
    ROX_EXPECT_TRUE(validRay.testIntersectPlane(planePoint, planeNormal, t));
    ROX_EXPECT_NEAR(t, 5.0f, 1e-5f);
}

ROX_TEST(B2_H37_QuadtreeFractionalAndNegativeQueries)
{
    RoxMath::Quadtree qt(-16, -16, 32, 32, 4);

    // 1) Object with delta < 1.0f
    const RoxMath::Aabb smallBox(RoxMath::Vector3(2.2f, -1.0f, 2.2f), RoxMath::Vector3(2.8f, 1.0f, 2.8f));
    qt.addObject(smallBox, 101);

    // 2) Object on [0.8, 4.6] crossing split plane at 4
    const RoxMath::Aabb spanBox(RoxMath::Vector3(0.8f, -1.0f, 0.8f), RoxMath::Vector3(4.6f, 1.0f, 4.6f));
    qt.addObject(spanBox, 102);

    // 3) Negative fractional box on [-2.2, -1.4]
    const RoxMath::Aabb negBox(RoxMath::Vector3(-2.2f, -1.0f, -2.2f), RoxMath::Vector3(-1.4f, 1.0f, -1.4f));
    qt.addObject(negBox, 103);

    std::vector<int> out;

    // Query with delta < 1.0f inside smallBox
    const RoxMath::Aabb qSmall(RoxMath::Vector3(2.3f, -0.5f, 2.3f), RoxMath::Vector3(2.7f, 0.5f, 2.7f));
    ROX_EXPECT_TRUE(qt.getObjects(qSmall, out));
    ROX_EXPECT_TRUE(containsId(out, 101));
    ROX_EXPECT_TRUE(containsId(out, 102));

    // Query near right tail of [0.8, 4.6]
    const RoxMath::Aabb qTail(RoxMath::Vector3(4.2f, -0.5f, 4.2f), RoxMath::Vector3(4.5f, 0.5f, 4.5f));
    ROX_EXPECT_TRUE(qt.getObjects(qTail, out));
    ROX_EXPECT_TRUE(containsId(out, 102));

    // Point query in negative coordinates: -1.5f must resolve to cell -2, not -1
    ROX_EXPECT_TRUE(qt.getObjects(RoxMath::Vector3(-1.5f, 0.0f, -1.5f), out));
    ROX_EXPECT_TRUE(containsId(out, 103));

    // Integer query overlapping negative fractional box [-2.2, -1.4]
    ROX_EXPECT_TRUE(qt.getObjects(-3, -3, 1, 1, out));
    ROX_EXPECT_TRUE(containsId(out, 103));
}

ROX_TEST(B2_H39_VectorAngleClamping)
{
    const RoxMath::Vector3 v3(3.0f, 4.0f, 5.0f);
    const float a3 = v3.angle(v3).getRad();
    ROX_EXPECT_TRUE(std::isfinite(a3));
    ROX_EXPECT_NEAR(a3, 0.0f, 1e-5f);

    const float a3Anti = v3.angle(-v3).getRad();
    ROX_EXPECT_TRUE(std::isfinite(a3Anti));
    ROX_EXPECT_NEAR(a3Anti, RoxMath::Constants::pi, 1e-4f);

    const RoxMath::Vector2 v2(2.0f, 3.0f);
    const float a2 = v2.angle(v2).getRad();
    ROX_EXPECT_TRUE(std::isfinite(a2));
    ROX_EXPECT_NEAR(a2, 0.0f, 1e-5f);

    const float a2Anti = v2.angle(-v2).getRad();
    ROX_EXPECT_TRUE(std::isfinite(a2Anti));
    ROX_EXPECT_NEAR(a2Anti, RoxMath::Constants::pi, 1e-4f);
}

ROX_TEST(B2_M17_AngleIsBetweenWrapAroundAndUnnormalized)
{
    ROX_EXPECT_FALSE(RoxMath::AngleDeg::is_between(-100.0f, 350.0f, 10.0f));
    ROX_EXPECT_TRUE(RoxMath::AngleDeg::is_between(0.0f, 350.0f, 10.0f));
    ROX_EXPECT_TRUE(RoxMath::AngleDeg::is_between(370.0f, 355.0f, 25.0f));
    ROX_EXPECT_TRUE(RoxMath::AngleDeg::is_between(0.0f, 10.0f, 350.0f));
    ROX_EXPECT_TRUE(RoxMath::AngleDeg::is_between(179.0f, 170.0f, -170.0f));
    ROX_EXPECT_FALSE(RoxMath::AngleDeg::is_between(0.0f, 170.0f, -170.0f));

    const float pi = RoxMath::Constants::pi;
    const float degToRad = pi / 180.0f;
    ROX_EXPECT_FALSE(RoxMath::AngleRad::is_between(-100.0f * degToRad, 350.0f * degToRad, 10.0f * degToRad));
    ROX_EXPECT_TRUE(RoxMath::AngleRad::is_between(0.0f, 350.0f * degToRad, 10.0f * degToRad));
    ROX_EXPECT_TRUE(RoxMath::AngleRad::is_between(179.0f * degToRad, 170.0f * degToRad, -170.0f * degToRad));
}

ROX_TEST(B2_M18_RoxBezierClampingAndNaN)
{
    const RoxMath::RoxBezier curved(0.25f, 0.1f, 0.25f, 1.0f);
    const RoxMath::RoxBezier linear;

    const float qnan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    ROX_EXPECT_NEAR(curved.get(-0.03f), 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(curved.get(-1.0f / 16.0f), 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(curved.get(0.0f), 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(curved.get(1.0f), 1.0f, 1e-6f);
    ROX_EXPECT_NEAR(curved.get(1e20f), 1.0f, 1e-6f);
    ROX_EXPECT_NEAR(curved.get(inf), 1.0f, 1e-6f);
    ROX_EXPECT_NEAR(curved.get(-inf), 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(curved.get(qnan), 0.0f, 1e-6f);

    ROX_EXPECT_NEAR(linear.get(-0.03f), 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(linear.get(0.5f), 0.5f, 1e-6f);
    ROX_EXPECT_NEAR(linear.get(1.5f), 1.0f, 1e-6f);
    ROX_EXPECT_NEAR(linear.get(inf), 1.0f, 1e-6f);
    ROX_EXPECT_NEAR(linear.get(-inf), 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(linear.get(qnan), 0.0f, 1e-6f);
}

ROX_TEST(B2_M19_QuaternionApplyWeightShortestArcAndUnit)
{
    RoxMath::Quaternion qNegId(0.0f, 0.0f, 0.0f, -1.0f);
    qNegId.applyWeight(0.5f);
    ROX_EXPECT_TRUE(isFiniteQuat(qNegId));
    ROX_EXPECT_NEAR(quatNorm(qNegId), 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(qNegId.w, 1.0f, 1e-5f);

    RoxMath::Quaternion qFlip = -RoxMath::Quaternion(RoxMath::Vector3(0.0f, 1.0f, 0.0f), RoxMath::AngleDeg(60.0f));
    qFlip.applyWeight(0.5f);
    ROX_EXPECT_TRUE(isFiniteQuat(qFlip));
    ROX_EXPECT_NEAR(quatNorm(qFlip), 1.0f, 1e-5f);
    ROX_EXPECT_TRUE(qFlip.w > 0.8f);
}

ROX_TEST(B2_M22_MatrixGetRotOnScaledAndZeroScale)
{
    const RoxMath::Matrix4 zeroScale = RoxMath::Matrix4().scale(0.0f, 0.0f, 0.0f);
    const RoxMath::Quaternion qZero = zeroScale.get_rot();
    ROX_EXPECT_TRUE(isFiniteQuat(qZero));
    ROX_EXPECT_NEAR(quatNorm(qZero), 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(qZero.w, 1.0f, 1e-5f);

    const RoxMath::Quaternion expected(RoxMath::Vector3(0.0f, 1.0f, 0.0f), RoxMath::AngleDeg(45.0f));
    const RoxMath::Matrix4 scaledUniform = RoxMath::Matrix4().scale(2.0f, 2.0f, 2.0f) * RoxMath::Matrix4(expected);
    const RoxMath::Quaternion qUniform = scaledUniform.get_rot();
    ROX_EXPECT_NEAR(quatNorm(qUniform), 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(std::fabs(qUniform.v.dot(expected.v) + qUniform.w * expected.w), 1.0f, 1e-5f);

    RoxMath::Matrix4 nonUniform;
    nonUniform.set(RoxMath::Vector3(10.0f, -5.0f, 2.0f), expected, RoxMath::Vector3(2.0f, 3.0f, 5.0f));
    const RoxMath::Quaternion qNonUniform = nonUniform.get_rot();
    ROX_EXPECT_NEAR(quatNorm(qNonUniform), 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(std::fabs(qNonUniform.v.dot(expected.v) + qNonUniform.w * expected.w), 1.0f, 1e-5f);
}

ROX_TEST(B2_L11_SmallOrthoAndQuaternionEdgeCases)
{
    RoxMath::Matrix4 orthoMat;
    orthoMat.ortho(-0.004f, 0.004f, -0.004f, 0.004f, -1.0f, 1.0f);
    ROX_EXPECT_NEAR(orthoMat[0][0], 250.0f, 1e-3f);
    ROX_EXPECT_NEAR(orthoMat[1][1], 250.0f, 1e-3f);

    const RoxMath::Quaternion qAxis(RoxMath::Vector3(0.0f, 10.0f, 0.0f), RoxMath::AngleDeg(90.0f));
    ROX_EXPECT_NEAR(quatNorm(qAxis), 1.0f, 1e-5f);
    const RoxMath::Vector3 rotX = qAxis.rotate(RoxMath::Vector3(1.0f, 0.0f, 0.0f));
    ROX_EXPECT_NEAR(rotX.z, -1.0f, 1e-4f);

    const RoxMath::Quaternion qZeroAxis(RoxMath::Vector3::zero(), RoxMath::AngleDeg(90.0f));
    ROX_EXPECT_NEAR(qZeroAxis.w, 1.0f, 1e-5f);

    RoxMath::Quaternion qTiny(1e-7f, 0.0f, 0.0f, 0.0f);
    qTiny.normalize();
    ROX_EXPECT_NEAR(qTiny.w, 1.0f, 1e-5f);

    RoxMath::Quaternion qNonUnit(0.0f, 2.0f, 0.0f, 0.0f);
    const RoxMath::Quaternion qInv = RoxMath::Quaternion::invert(qNonUnit);
    const RoxMath::Quaternion prod = qNonUnit * qInv;
    ROX_EXPECT_NEAR(prod.v.x, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(prod.v.y, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(prod.v.z, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(prod.w, 1.0f, 1e-5f);

    RoxMath::Quaternion qZeroInv(0.0f, 0.0f, 0.0f, 0.0f);
    qZeroInv.invert();
    ROX_EXPECT_NEAR(qZeroInv.w, 1.0f, 1e-5f);
}

ROX_TEST(B2_L12_FrustumPointDegeneratePlane)
{
    // Scale projection by 1e-5f so plane normals have |n| <= 1e-4 (skipping normalization in ctor)
    // and plane.d < 0, putting all points outside.
    RoxMath::Matrix4 m;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            m[i][j] = 0.0f;

    m[0][0] = 1.0e-5f;
    m[1][1] = 1.0e-5f;
    m[2][2] = 1.0e-5f;
    m[3][3] = -1.0f;

    const RoxMath::RoxFrustum f(m);
    const RoxMath::Vector3 pt(0.0f, 0.0f, 0.0f);
    RoxMath::Aabb tinyBox;
    tinyBox.origin = pt;
    tinyBox.delta = RoxMath::Vector3(0.01f, 0.01f, 0.01f);

    ROX_EXPECT_FALSE(f.testIntersect(tinyBox));
    ROX_EXPECT_FALSE(f.testIntersect(pt));
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
