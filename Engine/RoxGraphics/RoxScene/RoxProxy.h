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

#include "RoxMemory/RoxSharedPtr.h"
#include "RoxMemory/RoxInvalidObject.h"

namespace RoxScene
{

template<typename T>
class RoxProxy : public RoxMemory::RoxSharedPtr<T>
{
public:
    RoxProxy& set(const T& obj)
    {
        if (!RoxMemory::RoxSharedPtr<T>::m_ref)
            return *this;

        *RoxMemory::RoxSharedPtr<T>::m_ref = obj;
        return *this;
    }

    const T& get() const
    {
        if (!RoxMemory::RoxSharedPtr<T>::m_ref)
            return RoxMemory::invalidObject<T>();

        return *RoxMemory::RoxSharedPtr<T>::m_ref;
    }

    T& get()
    {
        if (!RoxMemory::RoxSharedPtr<T>::m_ref)
            return RoxMemory::invalidObject<T>();

        return *RoxMemory::RoxSharedPtr<T>::m_ref;
    }

    RoxProxy() : RoxMemory::RoxSharedPtr<T>() {}

    explicit RoxProxy(const T& obj) : RoxMemory::RoxSharedPtr<T>(obj) {}

    RoxProxy(const RoxProxy& p) : RoxMemory::RoxSharedPtr<T>(p) {}
};

}
