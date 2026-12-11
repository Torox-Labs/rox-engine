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

#include "RoxMath/RoxMatrix.h"
#include "RoxMath/RoxVector.h"
#include "RoxMath/RoxQuaternion.h"
#include "RoxMath/RoxConstants.h"
#include "RoxMath/RoxFrustum.h"

namespace RoxScene
{

class RoxTransform
{
public:
    static void set(const RoxTransform& tr);
    static const RoxTransform& get();

public:
    void setPos(float x, float y, float z) { m_pos.x = x; m_pos.y = y; m_pos.z = z; }
    void setPos(const RoxMath::Vector3& p) { m_pos = p; }
    void setRot(const RoxMath::Quaternion& q) { m_rot = q; }
    void setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll);
    void setScale(float sx, float sy, float sz) { m_scale.x = sx; m_scale.y = sy; m_scale.z = sz; }
    void setScale(const RoxMath::Vector3& s) { m_scale = s; }
    void setScale(float s) { setScale(s, s, s); }

public:
    const RoxMath::Vector3& getPos() const { return m_pos; }
    const RoxMath::Quaternion& getRot() const { return m_rot; }
    const RoxMath::Vector3& getScale() const { return m_scale; }

public:
    RoxMath::Vector3 inverseTransform(const RoxMath::Vector3& vec) const;
    RoxMath::Quaternion inverseTransform(const RoxMath::Quaternion& quat) const;
    RoxMath::Vector3 inverseRot(const RoxMath::Vector3& vec) const;
    RoxMath::Vector3 inverseRotScale(const RoxMath::Vector3& vec) const;
    RoxMath::Vector3 transformVec(const RoxMath::Vector3& vec) const;
    RoxMath::Quaternion transformQuat(const RoxMath::Quaternion& quat) const;
    RoxMath::Aabb transformAabb(const RoxMath::Aabb& box) const;

public:
    RoxTransform() : m_scale(RoxMath::Vector3(1.0f, 1.0f, 1.0f)) {}

private:
    void apply() const;

private:
    RoxMath::Vector3 m_pos;
    RoxMath::Quaternion m_rot;
    RoxMath::Vector3 m_scale;
};

}
