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

#include "RoxAnimation.h"
#include "RoxMemory/RoxMemoryReader.h"
#include "RoxFormats/RoxAnim.h"

namespace RoxScene
{

bool RoxAnimation::load(const char* name)
{
    defaultLoadFunction(loadNan);

    if (!RoxSceneShared<SharedAnimation>::load(name))
        return false;

    if (!m_shared.isValid())
        return false;

    m_range_from = 0;
    m_range_to = m_shared->anim.getDuration();
    m_speed = m_weight = 1.0f;
    updateVersion();
    m_mask.free();

    return true;
}

void RoxAnimation::unload()
{
    RoxSceneShared<SharedAnimation>::unload();

    m_range_from = m_range_to = 0;
    m_speed = m_weight = 1.0f;

    m_mask.free();
}

void RoxAnimation::create(const SharedAnimation& res)
{
    RoxSceneShared::create(res);

    m_range_from = 0;
    m_range_to = m_shared->anim.getDuration();
    m_speed = m_weight = 1.0f;
    updateVersion();
    m_mask.free();
}

bool RoxAnimation::loadNan(SharedAnimation& res, ResourceData& data, const char* name)
{
    RoxFormats::RoxAnim ran;
    if (!ran.read(data.getData(), data.getSize()))
        return false;

    res.anim.release();
    for (size_t i = 0; i < ran.posVec3LinearCurves.size(); ++i)
    {
        const int bone_idx = res.anim.addBone(ran.posVec3LinearCurves[i].boneName.c_str());
        for (size_t j = 0; j < ran.posVec3LinearCurves[i].frames.size(); ++j)
        {
            const RoxFormats::RoxAnim::PosVec3LinearFrame& f = ran.posVec3LinearCurves[i].frames[j];
            res.anim.addBonePosFrame(bone_idx, f.time, f.pos);
        }
    }

    for (size_t i = 0; i < ran.rotQuatLinearCurves.size(); ++i)
    {
        const int bone_idx = res.anim.addBone(ran.rotQuatLinearCurves[i].boneName.c_str());
        for (size_t j = 0; j < ran.rotQuatLinearCurves[i].frames.size(); ++j)
        {
            const RoxFormats::RoxAnim::RotQuatLinearFrame& f = ran.rotQuatLinearCurves[i].frames[j];
            res.anim.addBoneRotFrame(bone_idx, f.time, f.rot);
        }
    }

    for (size_t i = 0; i < ran.floatLinearCurves.size(); ++i)
    {
        const int bone_idx = res.anim.addCurve(ran.floatLinearCurves[i].boneName.c_str());
        for (size_t j = 0; j < ran.floatLinearCurves[i].frames.size(); ++j)
        {
            const RoxFormats::RoxAnim::FloatLinearFrame& f = ran.floatLinearCurves[i].frames[j];
            res.anim.addCurveFrame(bone_idx, f.time, f.value);
        }
    }

    return true;
}

unsigned int RoxAnimation::getDuration() const
{
    if (!m_shared.isValid())
        return 0;

    return m_shared->anim.getDuration();
}

void RoxAnimation::setRange(unsigned int from, unsigned int to)
{
    if (!m_shared.isValid())
        return;

    m_range_from = from;
    m_range_to = to;

    unsigned int duration = m_shared->anim.getDuration();
    if (m_range_from > duration)
        m_range_from = duration;

    if (m_range_to > duration)
        m_range_to = duration;

    if (m_range_from > m_range_to)
        m_range_from = m_range_to;
}

void RoxAnimation::maskAll(bool enabled)
{
    if (enabled)
    {
        if (m_mask.isValid())
        {
            m_mask.free();
            updateVersion();
        }
    }
    else
    {
        if (!m_mask.isValid())
            m_mask.allocate();
        else
            m_mask->data.clear();

        updateVersion();
    }
}

void RoxAnimation::updateVersion()
{
    static unsigned int version = 0;
    m_version = ++version;
}

void RoxAnimation::addMask(const char* name, bool enabled)
{
    if (!name)
        return;

    if (!m_shared.isValid())
        return;

    if (m_shared->anim.getBoneIdx(name) < 0)
        return;

    if (enabled)
    {
        if (!m_mask.isValid())
            return;

        m_mask->data[name] = true;
        updateVersion();
    }
    else
    {
        if (!m_mask.isValid())
        {
            m_mask.allocate();
            for (int i = 0; i < m_shared->anim.getBonesCount(); ++i)
                m_mask->data[m_shared->anim.getBoneName(i)] = true;
        }

        std::map<std::string, bool>::iterator it = m_mask->data.find(name);
        if (it != m_mask->data.end())
            m_mask->data.erase(it);

        updateVersion();
    }
}

}
