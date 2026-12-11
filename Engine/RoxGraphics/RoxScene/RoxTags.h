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

#include <cstring>
#include <vector>

namespace RoxScene
{

class RoxTags
{
public:
    int getCount() const { return int(m_inds.size()); }

    const char* get(int idx) const
    {
        if (idx < 0 || idx >= getCount())
            return 0;

        return &m_buf[m_inds[idx]];
    }

    bool has(const char* tag) const
    {
        if (!tag)
            return false;

        for (int i = 0; i < getCount(); ++i)
        {
            if (std::strcmp(&m_buf[m_inds[i]], tag) == 0)
                return true;
        }

        return false;
    }

    void add(const char* tag)
    {
        if (!tag || !*tag || has(tag))
            return;

        m_inds.push_back((unsigned short)m_buf.size());
        const char* c = tag;
        do m_buf.push_back(*c); while (*c++);
    }

    void add(const RoxTags& t)
    {
        for (int i = 0; i < t.getCount(); ++i)
            add(t.get(i));
    }

public:
    RoxTags() {}
    RoxTags(const char* str, char delimiter = ',')
    {
        if (!str || !*str)
            return;

        m_inds.push_back(0);
        char c;
        unsigned short idx = 0;
        while (++idx, c = *str++)
        {
            if (c == delimiter)
            {
                m_inds.push_back(idx);
                m_buf.push_back(0);
            }
            else
                m_buf.push_back(c);
        }
        m_buf.push_back(0);
    }

private:
    std::vector<char> m_buf;
    std::vector<unsigned short> m_inds;
};

}
