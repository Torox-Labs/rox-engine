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

#include "RoxTransform.h"
#include "RoxRender/RoxRender.h"
#include "RoxCamera.h"
#include "RoxMemory/RoxInvalidObject.h"
#include <cmath>

namespace RoxScene
{

namespace { const RoxTransform* active_transform = 0; }

void RoxTransform::set(const RoxTransform& tr)
{
    active_transform = &tr;
    tr.apply();
}

const RoxTransform& RoxTransform::get()
{
    if (!active_transform)
        return RoxMemory::invalidObject<RoxTransform>();

    return *active_transform;
}

RoxMath::Vector3 RoxTransform::transformVec(const RoxMath::Vector3& vec) const
{
    RoxMath::Vector3 out = vec;
    out.x *= m_scale.x;
    out.y *= m_scale.y;
    out.z *= m_scale.z;

    return m_pos + m_rot.rotate(out);
}

RoxMath::Quaternion RoxTransform::transformQuat(const RoxMath::Quaternion& quat) const
{
    return m_rot * quat;
}

RoxMath::Vector3 RoxTransform::inverseTransform(const RoxMath::Vector3& vec) const
{
    RoxMath::Vector3 out = m_rot.rotateInv(vec - m_pos);
    const float eps = 0.0001f;
    out.x = fabsf(m_scale.x) > eps ? out.x / m_scale.x : 0.0f;
    out.y = fabsf(m_scale.y) > eps ? out.y / m_scale.y : 0.0f;
    out.z = fabsf(m_scale.z) > eps ? out.z / m_scale.z : 0.0f;

    return out;
}

RoxMath::Quaternion RoxTransform::inverseTransform(const RoxMath::Quaternion& quat) const
{
    return RoxMath::Quaternion::invert(m_rot) * quat;
}

RoxMath::Vector3 RoxTransform::inverseRot(const RoxMath::Vector3& vec) const
{
    return m_rot.rotateInv(vec);
}

RoxMath::Vector3 RoxTransform::inverseRotScale(const RoxMath::Vector3& vec) const
{
    RoxMath::Vector3 out = m_rot.rotateInv(vec);
    const float eps = 0.0001f;
    out.x = fabsf(m_scale.x) > eps ? out.x / m_scale.x : 0.0f;
    out.y = fabsf(m_scale.y) > eps ? out.y / m_scale.y : 0.0f;
    out.z = fabsf(m_scale.z) > eps ? out.z / m_scale.z : 0.0f;

    return out;
}

RoxMath::Aabb RoxTransform::transformAabb(const RoxMath::Aabb& box) const
{
    return RoxMath::Aabb(box, m_pos, m_rot, m_scale);
}

void RoxTransform::apply() const
{
    RoxMath::Matrix4 mat = getCamera().getViewMatrix();
    mat.translate(m_pos).rotate(m_rot).scale(m_scale.x, m_scale.y, m_scale.z);

    RoxRender::setModelViewMatrix(mat);
}

void RoxTransform::setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll)
{
    m_rot = RoxMath::Quaternion(pitch, yaw, roll);
}

}
