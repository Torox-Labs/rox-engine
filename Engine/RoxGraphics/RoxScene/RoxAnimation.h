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

#include "RoxSharedResources.h"
#include "RoxProxy.h"
#include "RoxRender/RoxAnimation.h"
#include "RoxMemory/RoxOptional.h"

namespace RoxScene
{

struct SharedAnimation
{
    RoxRender::RoxAnimation anim;

    bool release()
    {
        anim.release();
        return true;
    }
};

class RoxAnimation : public RoxSceneShared<SharedAnimation>
{
    friend class RoxMeshInternal;

public:
    bool load(const char* name);
    void unload();

public:
    void create(const SharedAnimation& res);

public:
    void setRange(unsigned int from, unsigned int to);
    void setWeight(float weight) { m_weight = weight; }
    void setSpeed(float speed) { m_speed = speed; }
    void setLoop(bool looped) { m_looped = looped; }

    unsigned int getDuration() const;
    float getWeight() const { return m_weight; }
    float getSpeed() const { return m_speed; }
    bool getLoop() const { return m_looped; }

public:
    void maskAll(bool enabled);
    void addMask(const char* name, bool enabled);

private:
    void updateVersion();

public:
    RoxAnimation() : m_looped(true), m_range_from(0), m_range_to(0), m_speed(1.0f), m_weight(1.0f), m_version(0) {}
    RoxAnimation(const char* name) { *this = RoxAnimation(); load(name); }

public:
    static bool loadNan(SharedAnimation& res, ResourceData& data, const char* name);

private:
    bool m_looped;
    unsigned int m_range_from;
    unsigned int m_range_to;
    float m_speed;
    float m_weight;

    unsigned int m_version;

    struct MaskData { std::map<std::string, bool> data; };

    RoxMemory::RoxOptional<MaskData> m_mask;
};

typedef RoxProxy<RoxAnimation> RoxAnimationProxy;

}
