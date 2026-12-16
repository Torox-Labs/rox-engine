// Copyright (C) 2024 Torox Project
//
// This file is part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License (for non-commercial and commercial use under specific conditions)
// 2. Commercial License (for use on proprietary platforms)
// See the LICENSE file in the root directory for the full Rox-engine license terms.

#include "RoxRay.h"
#include <cmath>

namespace RoxMath
{

namespace
{
inline bool isFiniteVec3(const RoxMath::Vector3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
} // namespace

bool Ray::testIntersect(const Aabb& box, float& t_out, float max_dist) const
{
    if (!isFiniteVec3(origin) || !isFiniteVec3(dir) || !isFiniteVec3(box.origin) || !isFiniteVec3(box.delta))
        return false;

    if (std::isnan(max_dist) || !(max_dist >= 0.0f) ||
        !(box.delta.x >= 0.0f && box.delta.y >= 0.0f && box.delta.z >= 0.0f))
        return false;

    const Vector3 box_min = box.origin - box.delta;
    const Vector3 box_max = box.origin + box.delta;
    if (!isFiniteVec3(box_min) || !isFiniteVec3(box_max))
        return false;

    float tmin = 0.0f;
    float tmax = max_dist;

    const float origins[3] = { origin.x, origin.y, origin.z };
    const float dirs[3] = { dir.x, dir.y, dir.z };
    const float bmins[3] = { box_min.x, box_min.y, box_min.z };
    const float bmaxs[3] = { box_max.x, box_max.y, box_max.z };

    for (int i = 0; i < 3; ++i)
    {
        if (fabsf(dirs[i]) < 1e-8f)
        {
            if (!(origins[i] >= bmins[i] && origins[i] <= bmaxs[i]))
                return false;
        }
        else
        {
            const float inv_d = 1.0f / dirs[i];
            float t1 = (bmins[i] - origins[i]) * inv_d;
            float t2 = (bmaxs[i] - origins[i]) * inv_d;
            if (std::isnan(t1) || std::isnan(t2))
                return false;
            if (t1 > t2)
            {
                const float tmp = t1;
                t1 = t2;
                t2 = tmp;
            }
            if (t1 > tmin)
                tmin = t1;
            if (t2 < tmax)
                tmax = t2;
            if (!(tmin <= tmax))
                return false;
        }
    }

    if (!std::isfinite(tmin))
        return false;

    t_out = tmin;
    return true;
}

bool Ray::testIntersectTriangle(const Vector3& v0, const Vector3& v1, const Vector3& v2,
                                float& t_out, Vector3* normal_out,
                                bool cull_backface, float max_dist) const
{
    if (!isFiniteVec3(origin) || !isFiniteVec3(dir) ||
        !isFiniteVec3(v0) || !isFiniteVec3(v1) || !isFiniteVec3(v2))
        return false;

    if (std::isnan(max_dist) || !(max_dist >= 0.0f))
        return false;

    const float eps = 1e-7f;
    const Vector3 e1 = v1 - v0;
    const Vector3 e2 = v2 - v0;
    const Vector3 pvec = Vector3::cross(dir, e2);
    const float det = Vector3::dot(e1, pvec);

    if (cull_backface)
    {
        if (!(det >= eps))
            return false;
    }
    else
    {
        if (!(fabsf(det) >= eps))
            return false;
    }

    const float inv_det = 1.0f / det;
    const Vector3 tvec = origin - v0;
    const float u = Vector3::dot(tvec, pvec) * inv_det;
    if (!(u >= -1e-6f && u <= 1.0f + 1e-6f))
        return false;

    const Vector3 qvec = Vector3::cross(tvec, e1);
    const float v = Vector3::dot(dir, qvec) * inv_det;
    if (!(v >= -1e-6f && u + v <= 1.0f + 1e-6f))
        return false;

    const float t = Vector3::dot(e2, qvec) * inv_det;
    if (!(t >= 0.0f && t <= max_dist) || !std::isfinite(t))
        return false;

    t_out = t;

    if (normal_out)
    {
        Vector3 n = Vector3::cross(e1, e2);
        if (n.lengthSq() > 1e-12f)
            n.normalize();
        else
            n = -dir;

        if (!cull_backface && Vector3::dot(n, dir) > 0.0f)
            n = -n;

        *normal_out = n;
    }

    return true;
}

bool Ray::testIntersectSphere(const Vector3& center, float radius, float& t_out, float max_dist) const
{
    if (!isFiniteVec3(origin) || !isFiniteVec3(dir) || !isFiniteVec3(center))
        return false;

    if (!std::isfinite(radius) || !(radius >= 0.0f) || std::isnan(max_dist) || !(max_dist >= 0.0f))
        return false;

    const float a = dir.lengthSq();
    if (!std::isfinite(a) || !(a >= 1e-12f))
        return false;

    const Vector3 oc = origin - center;
    const float half_b = Vector3::dot(oc, dir);
    const float c = oc.lengthSq() - radius * radius;
    const float disc = half_b * half_b - a * c;
    if (!std::isfinite(disc) || !(disc >= 0.0f))
        return false;

    const float sqrt_d = sqrtf(disc);
    float t = (-half_b - sqrt_d) / a;
    if (std::isnan(t))
        return false;

    if (t < 0.0f)
    {
        const float t_far = (-half_b + sqrt_d) / a;
        if (!(t_far >= 0.0f))
            return false;
        t = 0.0f;
    }

    if (!(t <= max_dist) || !std::isfinite(t))
        return false;

    t_out = t;
    return true;
}

bool Ray::testIntersectPlane(const Vector3& plane_point, const Vector3& plane_normal,
                             float& t_out, float max_dist) const
{
    if (!isFiniteVec3(origin) || !isFiniteVec3(dir) ||
        !isFiniteVec3(plane_point) || !isFiniteVec3(plane_normal))
        return false;

    if (std::isnan(max_dist) || !(max_dist >= 0.0f))
        return false;

    const float denom = Vector3::dot(plane_normal, dir);
    if (!std::isfinite(denom) || !(fabsf(denom) >= 1e-7f))
        return false;

    const float t = Vector3::dot(plane_point - origin, plane_normal) / denom;
    if (!(t >= 0.0f && t <= max_dist) || !std::isfinite(t))
        return false;

    t_out = t;
    return true;
}

}
