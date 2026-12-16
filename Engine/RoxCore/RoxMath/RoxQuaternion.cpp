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

#include "RoxQuaternion.h"
#include "RoxMatrix.h"
#include "RoxConstants.h"
#include <cmath>

namespace RoxMath
{

namespace
{
bool safeNormalizeVec3(const Vector3& in, Vector3& out)
{
    if (!std::isfinite(in.x) || !std::isfinite(in.y) || !std::isfinite(in.z))
        return false;

    const float max_c = RoxMath::max(fabsf(in.x), RoxMath::max(fabsf(in.y), fabsf(in.z)));
    if (max_c <= 1.0e-12f)
        return false;

    const Vector3 scaled(in.x / max_c, in.y / max_c, in.z / max_c);
    const float len = sqrtf(scaled.lengthSq());
    if (!std::isfinite(len) || len <= 0.0f)
        return false;

    out = scaled * (1.0f / len);
    return true;
}
} // namespace

Quaternion Quaternion::slerp(const Quaternion&q1,const Quaternion &q2,float t)
{
    const float eps=0.001f;
    float scale0,scale1;

    const float cosom=q1.v.dot(q2.v)+q1.w*q2.w;
    if(cosom<0.0f)
    {
        if(1.0f+cosom>eps)
        {
            const float omega=acosf(-cosom);
            const float sinom_inv=1.0f/sinf(omega);
            scale0=sinf((1.0f-t)*omega)*sinom_inv;
            scale1= -sinf(t*omega)*sinom_inv;
        }
        else
        {
            scale0=1.0f-t;
            scale1= -t;
        }
    }
    else
    {
        if(1.0f-cosom>eps)
        {
            const float omega=acosf(cosom);
            const float sinom_inv=1.0f/sinf(omega);
            scale0=sinf((1.0f-t)*omega)*sinom_inv;
            scale1=sinf(t*omega)*sinom_inv;
        }
        else
        {
            scale0=1.0f-t;
            scale1=t;
        }
    }

    return Quaternion(scale0*q1.v.x+scale1*q2.v.x,
                scale0*q1.v.y+scale1*q2.v.y,
                scale0*q1.v.z+scale1*q2.v.z,
                scale0*q1.w+scale1*q2.w);
}

Quaternion Quaternion::nlerp(const Quaternion &q1,const Quaternion &q2,float t)
{
    const float t2=1.0f-t;
    if(q1.v.dot(q2.v)+q1.w*q2.w<0)
        t=-t;

    return Quaternion(t2*q1.v.x+t*q2.v.x,
         t2*q1.v.y+t*q2.v.y,
         t2*q1.v.z+t*q2.v.z,
         t2*q1.w+t*q2.w).normalize();
}

Vector3 Quaternion::getEuler() const
{
    const float x2=v.x+v.x;
    const float y2=v.y+v.y;
    const float z2=v.z+v.z;
    const float yz2=v.y*z2;
    const float wx2=w*x2;
    
    float temp=wx2-yz2;
    if(temp>=1.0f)
        temp=1.0f;
    else if(temp<= -1.0f)
        temp= -1.0f;
    
    const float pitch=asinf(temp);
    
    const float yy2=v.y*y2;
    const float xy2=v.x*y2;
    const float zz2=v.z*z2;
    const float wz2=w*z2;
    
    if(pitch>=Constants::pi_2)
        return Vector3(pitch,atan2f(xy2-wz2,1.0f-yy2-zz2),0.0f);
    
    if(pitch> -Constants::pi_2)
    {
        const float xz2=v.x*z2;
        const float wy2=w*y2;
        const float xx2=v.x*x2;
        
        return Vector3(pitch,atan2f(xz2+wy2,1.0f-yy2-xx2),
                    atan2f(xy2+wz2,1.0f-xx2-zz2));
    }
    
    return Vector3(pitch,-atan2f(xy2-wz2,1.0f-yy2-zz2),0.0f);
}

Quaternion::Quaternion(AngleRad pitch, AngleRad yaw, AngleRad roll)
{
    pitch*=0.5f; yaw*=0.5f; roll*=0.5f;

    const float sin_x=sin(pitch);
    const float cos_x=cos(pitch);

    const float sin_y=sin(yaw);
    const float cos_y=cos(yaw);

    const float sin_z=sin(roll);
    const float cos_z=cos(roll);

    v.x=sin_x*cos_y*cos_z + cos_x*sin_y*sin_z;
    v.y=cos_x*sin_y*cos_z - sin_x*cos_y*sin_z;
    v.z=cos_x*cos_y*sin_z - sin_x*sin_y*cos_z;
    w  =cos_x*cos_y*cos_z + sin_x*sin_y*sin_z;
}

Quaternion::Quaternion(const Matrix4 &m)
{
    Vector3 r0(m[0][0], m[0][1], m[0][2]);
    Vector3 r1(m[1][0], m[1][1], m[1][2]);
    Vector3 r2(m[2][0], m[2][1], m[2][2]);

    const float sx = r0.length();
    const float sy = r1.length();
    const float sz = r2.length();

    if (!std::isfinite(sx) || !std::isfinite(sy) || !std::isfinite(sz) ||
        sx <= 1.0e-6f || sy <= 1.0e-6f || sz <= 1.0e-6f)
    {
        v = Vector3();
        w = 1.0f;
        return;
    }

    r0 *= (1.0f / sx);
    r1 *= (1.0f / sy);
    r2 *= (1.0f / sz);

    if (Vector3::dot(Vector3::cross(r0, r1), r2) < 0.0f)
    {
        r0 = -r0;
        r1 = -r1;
        r2 = -r2;
    }

    const float rm[3][3] = {
        { r0.x, r0.y, r0.z },
        { r1.x, r1.y, r1.z },
        { r2.x, r2.y, r2.z }
    };

    const float t = rm[0][0] + rm[1][1] + rm[2][2];
    if (t > 0.0f)
    {
        const float d = t + 1.0f;
        const float s = 0.5f / sqrtf(d);
        v.x = (rm[1][2] - rm[2][1]) * s;
        v.y = (rm[2][0] - rm[0][2]) * s;
        v.z = (rm[0][1] - rm[1][0]) * s;
        w = 0.25f / s;
    }
    else if (rm[0][0] > rm[1][1] && rm[0][0] > rm[2][2])
    {
        const float d = 1.0f + rm[0][0] - rm[1][1] - rm[2][2];
        if (d <= 0.0f)
        {
            v = Vector3();
            w = 1.0f;
            return;
        }
        const float s = 2.0f * sqrtf(d);
        const float is = 1.0f / s;
        v.x = 0.25f * s;
        v.y = (rm[1][0] + rm[0][1]) * is;
        v.z = (rm[2][0] + rm[0][2]) * is;
        w = (rm[1][2] - rm[2][1]) * is;
    }
    else if (rm[1][1] > rm[2][2])
    {
        const float d = 1.0f + rm[1][1] - rm[0][0] - rm[2][2];
        if (d <= 0.0f)
        {
            v = Vector3();
            w = 1.0f;
            return;
        }
        const float s = 2.0f * sqrtf(d);
        const float is = 1.0f / s;
        v.x = (rm[1][0] + rm[0][1]) * is;
        v.y = 0.25f * s;
        v.z = (rm[2][1] + rm[1][2]) * is;
        w = (rm[2][0] - rm[0][2]) * is;
    }
    else
    {
        const float d = 1.0f + rm[2][2] - rm[0][0] - rm[1][1];
        if (d <= 0.0f)
        {
            v = Vector3();
            w = 1.0f;
            return;
        }
        const float s = 2.0f * sqrtf(d);
        const float is = 1.0f / s;
        v.x = (rm[2][0] + rm[0][2]) * is;
        v.y = (rm[2][1] + rm[1][2]) * is;
        v.z = 0.25f * s;
        w = (rm[0][1] - rm[1][0]) * is;
    }

    normalize();
}

Quaternion::Quaternion(const Vector3 &axis, AngleRad angle)
{
    Vector3 unit_axis;
    if (!safeNormalizeVec3(axis, unit_axis) || !std::isfinite(angle.value))
    {
        v = Vector3();
        w = 1.0f;
        return;
    }

    angle *= 0.5f;
    v = unit_axis * sin(angle);
    w = cos(angle);
}

Quaternion::Quaternion(const Vector3 &from,const Vector3 &to)
{
    Vector3 u, t;
    if (!safeNormalizeVec3(from, u) || !safeNormalizeVec3(to, t))
    {
        v = Vector3();
        w = 1.0f;
        return;
    }

    const float dot = RoxMath::clamp(u.dot(t), -1.0f, 1.0f);
    if (dot >= 1.0f - 1.0e-6f)
    {
        v = Vector3();
        w = 1.0f;
        return;
    }

    if (dot <= -1.0f + 1.0e-6f)
    {
        const Vector3 ortho = (fabsf(u.x) < 0.9f) ? Vector3(1.0f, 0.0f, 0.0f) : Vector3(0.0f, 1.0f, 0.0f);
        v = Vector3::cross(u, ortho);
        v.normalize();
        w = 0.0f;
        return;
    }

    v = Vector3::cross(u, t);
    w = 1.0f + dot;
    normalize();
}

Quaternion &Quaternion::normalize()
{
    const float len = sqrtf(v.lengthSq() + w * w);
    if (std::isfinite(len) && len > 0.00001f)
    {
        const float len_inv = 1.0f / len;
        v *= len_inv;
        w *= len_inv;
    }
    else
    {
        v = Vector3();
        w = 1.0f;
    }

    return *this;
}

Quaternion &Quaternion::invert()
{
    const float len_sq = v.lengthSq() + w * w;
    if (!std::isfinite(len_sq) || len_sq <= 1.0e-10f)
    {
        v = Vector3();
        w = 1.0f;
        return *this;
    }

    const float inv_len_sq = 1.0f / len_sq;
    v = -v * inv_len_sq;
    w *= inv_len_sq;
    return *this;
}

Quaternion &Quaternion::applyWeight(float weight)
{
    if (w < 0.0f)
    {
        v = -v;
        w = -w;
    }

    v *= weight;
    w = w * weight + (1.0f - weight);

    return normalize();
}

Quaternion Quaternion::operator * (const Quaternion&q) const
{
    return Quaternion(w*q.v.x + v.x*q.w   + v.y*q.v.z - v.z*q.v.y,
                w*q.v.y - v.x*q.v.z + v.y*q.w   + v.z*q.v.x,
                w*q.v.z + v.x*q.v.y - v.y*q.v.x + v.z*q.w,
                w*q.w   - v.x*q.v.x - v.y*q.v.y - v.z*q.v.z);
}

Vector3 Quaternion::rotate(const Vector3 &vec) const
{
    return vec+Vector3::cross(v,Vector3::cross(v,vec)+vec*w)*2.0f;
}

Vector3 Quaternion::rotateInv(const Vector3 &vec) const
{
    return vec+Vector3::cross(Vector3::cross(vec,v)+vec*w,v)*2.0f;
}

}
