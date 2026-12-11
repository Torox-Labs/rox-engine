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

#include "RoxParticlesGroup.h"
#include "RoxFormats/RoxTextParser.h"
#include "RoxFormats/RoxStringConvert.h"
#include "RoxMemory/RoxInvalidObject.h"
#include <cstdlib>

namespace RoxScene
{

bool RoxParticlesGroup::load(const char* name)
{
    defaultLoadFunction(loadText);
    if (!RoxSceneShared::load(name))
        return false;

    m_particles = getSharedData()->particles;
    m_transform = RoxTransform();
    return true;
}

void RoxParticlesGroup::unload()
{
    RoxSceneShared::unload();
    m_particles.clear();
    m_transform = RoxTransform();
}

void RoxParticlesGroup::resetTime()
{
    for (int i = 0; i < getCount(); ++i)
        m_particles[i].resetTime();
}

void RoxParticlesGroup::update(unsigned int dt)
{
    for (int i = 0; i < getCount(); ++i)
        m_particles[i].update(dt);
}

void RoxParticlesGroup::draw(const char* pass_name) const
{
    for (int i = 0; i < getCount(); ++i)
        m_particles[i].draw(pass_name);
}

void RoxParticlesGroup::setPos(const RoxMath::Vector3& pos)
{
    m_transform.setPos(pos);
    for (int i = 0; i < getCount(); ++i)
        m_particles[i].setPos(pos);
}

void RoxParticlesGroup::setRot(const RoxMath::Quaternion& rot)
{
    m_transform.setRot(rot);
    for (int i = 0; i < getCount(); ++i)
        m_particles[i].setRot(rot);
}

void RoxParticlesGroup::setRot(RoxMath::AngleDeg yaw, RoxMath::AngleDeg pitch, RoxMath::AngleDeg roll)
{
    m_transform.setRot(yaw, pitch, roll);
    for (int i = 0; i < getCount(); ++i)
        m_particles[i].setRot(m_transform.getRot());
}

void RoxParticlesGroup::setScale(float s)
{
    m_transform.setScale(s, s, s);
    for (int i = 0; i < getCount(); ++i)
        m_particles[i].setScale(s);
}

void RoxParticlesGroup::setScale(const RoxMath::Vector3& s)
{
    m_transform.setScale(s.x, s.y, s.z);
    for (int i = 0; i < getCount(); ++i)
        m_particles[i].setScale(s);
}

int RoxParticlesGroup::getCount() const
{
    return (int)m_particles.size();
}

const RoxParticles& RoxParticlesGroup::get(int idx) const
{
    if (idx < 0 || idx >= getCount())
        return RoxMemory::invalidObject<RoxParticles>();

    return m_particles[idx];
}

bool RoxParticlesGroup::loadText(SharedParticlesGroup& res, ResourceData& data, const char* name)
{
    RoxFormats::RTextParser parser;
    if (!parser.loadFromData((char*)data.getData(), data.getSize()))
        return false;

    for (int i = 0; i < parser.getSectionsCount(); ++i)
    {
        if (parser.isSectionType(i, "particles"))
        {
            res.particles.push_back(RoxParticles(parser.getSectionName(i)));
            for (int j = 0; j < parser.getSubsectionsCount(i); ++j)
            {
                const char* type = parser.getSubsectionType(i, j);
                if (!type || !type[0])
                    continue;

                RoxParticles& p = res.particles.back();
                p.setParam(type, parser.getSubsectionValueVec4(i, j));
            }
        }
        else if (parser.isSectionType(i, "param"))
        {
            const char* pname = parser.getSectionName(i);
            if (!pname || !pname[0])
                continue;

            res.params.push_back(std::make_pair(pname, parser.getSectionValueVec4(i)));
        }
    }

    for (int i = 0; i < (int)res.particles.size(); ++i)
    {
        for (int j = 0; j < (int)res.params.size(); ++j)
        {
            RoxParticles& p = res.particles[i];
            p.setParam(res.params[j].first.c_str(), res.params[j].second);
        }
    }

    return true;
}

}
