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

#include "RoxProxy.h"
#include "RoxMath/RoxMatrix.h"
#include "RoxMath/RoxVector.h"
#include "RoxMath/RoxQuaternion.h"
#include "RoxMath/RoxFrustum.h"
#include "RoxMath/RoxRay.h"
#include <cstdint>

namespace RoxScene
{
    class RoxCamera
    {
    public:
        // Projection and Transformation Methods
        void setProj(RoxMath::AngleDeg fov, float aspect, float near, float far);
        void setProj(float left, float right, float bottom, float top, float near, float far);
        void setProj(const RoxMath::Matrix4& mat);

        void setPos(float x, float y, float z) { setPos(RoxMath::Vector3(x, y, z)); }
        void setPos(const RoxMath::Vector3& pos);
        void setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll);
        void setRot(const RoxMath::Quaternion& rot);
        void setRot(const RoxMath::Vector3& direction);

    public:
        // Getters for Matrices and Position
        const RoxMath::Matrix4& getProjMatrix() const { return m_proj; }
        const RoxMath::Matrix4& getViewMatrix() const;

        const RoxMath::RoxFrustum& getFrustum() const;

    public:
        const RoxMath::Vector3& getPos() const { return m_pos; }
        const RoxMath::Quaternion& getRot() const { return m_rot; }
        const RoxMath::Vector3 getDir() const;
        RoxMath::Ray screenToRay(float mouse_x, float mouse_y, float viewport_w, float viewport_h) const;

    public:
        RoxCamera() : m_recalc_view(true), m_recalc_frustum(true), m_orientation_revision(0)
        {
        }

    private:
        // Projection and view matrices
        RoxMath::Matrix4 m_proj;
        mutable RoxMath::Matrix4 m_view;

        // Position and rotation
        RoxMath::Vector3 m_pos;
        RoxMath::Quaternion m_rot;

        // Frustum
        mutable RoxMath::RoxFrustum m_frustum;

        // Flags for recalculation
        mutable bool m_recalc_view;
        mutable bool m_recalc_frustum;
        mutable uint64_t m_orientation_revision;
    };

    typedef RoxProxy<RoxCamera> RoxCameraProxy;

    // Global Camera Manager
    void setCamera(const RoxCameraProxy& cam);
    RoxCamera& getCamera();
    RoxCameraProxy& getCameraProxy();

}
