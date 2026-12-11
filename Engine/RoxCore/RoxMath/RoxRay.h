// Copyright (C) 2024 Torox Project
//
// This file is part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License (for non-commercial and commercial use under specific conditions)
// 2. Commercial License (for use on proprietary platforms)
// See the LICENSE file in the root directory for the full Rox-engine license terms.

#pragma once

#include <cfloat>
#include "RoxVector.h"
#include "RoxAabb.h"

namespace RoxMath
{

struct Ray
{
    Vector3 origin;
    Vector3 dir;

    Vector3 pointAt(float t) const { return origin + dir * t; }

    bool testIntersect(const Aabb& box, float& t_out, float max_dist = FLT_MAX) const;
    bool testIntersect(const Aabb& box) const
    {
        float t = 0.0f;
        return testIntersect(box, t);
    }

    bool testIntersectTriangle(const Vector3& v0, const Vector3& v1, const Vector3& v2,
                               float& t_out, Vector3* normal_out = 0,
                               bool cull_backface = false, float max_dist = FLT_MAX) const;

    bool testIntersectSphere(const Vector3& center, float radius,
                             float& t_out, float max_dist = FLT_MAX) const;

    bool testIntersectPlane(const Vector3& plane_point, const Vector3& plane_normal,
                            float& t_out, float max_dist = FLT_MAX) const;

    Ray() : origin(Vector3::zero()), dir(Vector3::forward()) {}
    Ray(const Vector3& origin, const Vector3& dir)
        : origin(origin), dir(Vector3::normalize(dir)) {}
};

}
