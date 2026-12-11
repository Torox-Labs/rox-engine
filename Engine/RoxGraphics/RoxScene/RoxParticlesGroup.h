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

#include "RoxParticles.h"

namespace RoxScene
{

struct SharedParticlesGroup
{
    std::vector<RoxScene::RoxParticles> particles;
    std::vector<std::pair<std::string, RoxMath::Vector4> > params;

    bool release()
    {
        particles.clear();
        return true;
    }
};

class RoxParticlesGroup : public RoxSceneShared<SharedParticlesGroup>
{
public:
    bool load(const char* name);
    void unload();

public:
    void resetTime();
    void update(unsigned int dt);
    void draw(const char* pass_name = RoxMaterial::default_pass) const;

public:
    void setPos(const RoxMath::Vector3& pos);
    void setRot(const RoxMath::Quaternion& rot);
    void setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll);
    void setScale(float s);
    void setScale(const RoxMath::Vector3& s);

public:
    const RoxMath::Vector3& getPos() const { return m_transform.getPos(); }
    const RoxMath::Quaternion& getRot() const { return m_transform.getRot(); }
    const RoxMath::Vector3& getScale() const { return m_transform.getScale(); }

public:
    int getCount() const;
    const RoxParticles& get(int idx) const;

public:
    RoxParticlesGroup() {}
    RoxParticlesGroup(const char* name) { load(name); }

public:
    static bool loadText(SharedParticlesGroup& res, ResourceData& data, const char* name);

private:
    std::vector<RoxParticles> m_particles;
    RoxTransform m_transform;
};

}
