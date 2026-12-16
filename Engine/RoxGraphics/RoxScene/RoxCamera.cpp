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

#include "RoxCamera.h"
#include "RoxRender/RoxRender.h"
#include "RoxMath/RoxQuaternion.h"
#include "RoxMath/RoxConstants.h"
#include "RoxRender/RoxTransform.h"
#include "RoxMemory/RoxInvalidObject.h"
#include <cmath>

namespace RoxScene
{

namespace { RoxCameraProxy active_camera = RoxCameraProxy(RoxCamera()); }

void RoxCamera::setProj(RoxMath::AngleDeg fov, float aspect, float near, float far)
{
    m_proj.identity();
    m_proj.perspective(fov, aspect, near, far);
    if (this == active_camera.operator->())
        RoxRender::setProjectionMatrix(m_proj);

    m_recalc_frustum = true;
}

void RoxCamera::setProj(float left, float right, float bottom, float top, float near, float far)
{
    m_proj.identity();
    m_proj.ortho(left, right, bottom, top, near, far);
    if (this == active_camera.operator->())
        RoxRender::setProjectionMatrix(m_proj);

    m_recalc_frustum = true;
}

void RoxCamera::setProj(const RoxMath::Matrix4& mat)
{
    m_proj = mat;
    if (this == active_camera.operator->())
        RoxRender::setProjectionMatrix(m_proj);

    m_recalc_frustum = true;
}

void RoxCamera::setPos(const RoxMath::Vector3& pos)
{
    m_pos = pos;
    m_recalc_view = true;
    m_recalc_frustum = true;
}

void RoxCamera::setRot(const RoxMath::Quaternion& rot)
{
    m_rot = rot;
    m_recalc_view = true;
    m_recalc_frustum = true;
}

void RoxCamera::setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll)
{
    setRot(RoxMath::Quaternion(pitch, yaw, roll));
}

void RoxCamera::setRot(const RoxMath::Vector3& dir)
{
    const float eps = 1.0e-6f;
    const float len_sq = dir.lengthSq();
    if (!std::isfinite(len_sq) || len_sq <= eps * eps)
        return;

    const RoxMath::Vector3 v = RoxMath::Vector3::normalize(dir);
    const float xz_sqdist = v.x * v.x + v.z * v.z;

    const float new_yaw = (xz_sqdist > eps * eps) ? (std::atan2(v.x, v.z) + RoxMath::Constants::pi) : m_rot.getEuler().y;
    const float new_pitch = (fabsf(v.y) > eps) ? (std::atan2(v.y, sqrtf(xz_sqdist))) : 0.0f;
    setRot(RoxMath::Quaternion(new_pitch, new_yaw, 0));
}

const RoxMath::Matrix4& RoxCamera::getViewMatrix() const
{
    if (m_recalc_view)
    {
        m_recalc_view = false;
        m_view = RoxMath::Matrix4(m_rot);
        m_view.transpose();
        m_view.translate(-m_pos);
    }

    return m_view;
}

const RoxMath::RoxFrustum& RoxCamera::getFrustum() const
{
    const RoxRender::RoxTransform& tr = RoxRender::RoxTransform::get();
    const uint64_t orientation_rev = tr.getOrientationRevision();
    if (m_recalc_frustum || m_orientation_revision != orientation_rev)
    {
        m_recalc_frustum = false;
        m_orientation_revision = orientation_rev;

        if (tr.hasOrientationMatrix())
            m_frustum = RoxMath::RoxFrustum(getViewMatrix() * getProjMatrix() * tr.getOrientationMatrix());
        else
            m_frustum = RoxMath::RoxFrustum(getViewMatrix() * getProjMatrix());
    }

    return m_frustum;
}

const RoxMath::Vector3 RoxCamera::getDir() const
{
    return m_rot.rotate(RoxMath::Vector3::forward());
}

RoxMath::Ray RoxCamera::screenToRay(float mouse_x, float mouse_y, float viewport_w, float viewport_h) const
{
    if (viewport_w <= 0.0f || viewport_h <= 0.0f)
        return RoxMath::Ray(m_pos, getDir());

    const float ndc_x = (2.0f * mouse_x) / viewport_w - 1.0f;
    const float ndc_y = 1.0f - (2.0f * mouse_y) / viewport_h;

    RoxMath::Matrix4 inv_vp = getViewMatrix() * getProjMatrix();
    if (RoxRender::RoxTransform::get().hasOrientationMatrix())
        inv_vp = inv_vp * RoxRender::RoxTransform::get().getOrientationMatrix();
    inv_vp.invert();

    const RoxMath::Vector4 near_h = inv_vp * RoxMath::Vector4(ndc_x, ndc_y, -1.0f, 1.0f);
    const RoxMath::Vector4 far_h = inv_vp * RoxMath::Vector4(ndc_x, ndc_y, 1.0f, 1.0f);
    if (fabsf(near_h.w) < 1.0e-6f || fabsf(far_h.w) < 1.0e-6f)
        return RoxMath::Ray(m_pos, getDir());

    const RoxMath::Vector3 near_p = near_h.xyz() / near_h.w;
    const RoxMath::Vector3 far_p = far_h.xyz() / far_h.w;
    const RoxMath::Vector3 dir = far_p - near_p;
    if (dir.lengthSq() < 1.0e-12f)
        return RoxMath::Ray(near_p, getDir());

    return RoxMath::Ray(near_p, dir);
}

void setCamera(const RoxCameraProxy& cam)
{
    active_camera = cam;
    if (cam.isValid())
        RoxRender::setProjectionMatrix(cam->getProjMatrix());
}

RoxCameraProxy& getCameraProxy() { return active_camera; }

RoxCamera& getCamera()
{
    if (!active_camera.isValid())
        return RoxMemory::invalidObject<RoxCamera>();

    return active_camera.get();
}

}
