// Updated By the ROX_ENGINE
// Copyright (C) 2024 Torox Project
//
// This file is part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License (for non-commercial and commercial use under specific conditions)
// 2. Commercial License (for use on proprietary platforms)
// See the LICENSE file in the root directory for the full Rox-engine license terms.

#pragma once

#include "RoxResources/RoxResources.h"

#include <cctype>
#include <string>
#include <vector>

namespace RoxScene
{
namespace detail
{

inline std::string trimResourceWhitespace(const std::string& path)
{
    size_t start = 0;
    while (start < path.size() && std::isspace(static_cast<unsigned char>(path[start])))
        ++start;

    size_t end = path.size();
    while (end > start && std::isspace(static_cast<unsigned char>(path[end - 1])))
        --end;

    return path.substr(start, end - start);
}

inline std::string normalizeResourcePath(const std::string& path)
{
    std::string slashed = path;
    for (char& ch : slashed)
    {
        if (ch == '\\')
            ch = '/';
    }

    std::vector<std::string> segments;
    size_t pos = 0;
    while (pos < slashed.size())
    {
        while (pos < slashed.size() && slashed[pos] == '/')
            ++pos;
        if (pos >= slashed.size())
            break;

        size_t next = slashed.find('/', pos);
        if (next == std::string::npos)
            next = slashed.size();

        const std::string seg = slashed.substr(pos, next - pos);
        pos = next;

        if (seg.empty() || seg == ".")
            continue;
        if (seg == "..")
        {
            if (!segments.empty())
                segments.pop_back();
            continue;
        }
        segments.push_back(seg);
    }

    std::string out;
    for (size_t i = 0; i < segments.size(); ++i)
    {
        if (i > 0)
            out.push_back('/');
        out.append(segments[i]);
    }
    return out;
}

inline std::string extractResourceDir(const char* resource_name)
{
    if (!resource_name || !resource_name[0])
        return std::string();

    const std::string norm = normalizeResourcePath(resource_name);
    const size_t slash = norm.rfind('/');
    if (slash == std::string::npos)
        return std::string();

    return norm.substr(0, slash + 1);
}

inline std::string resolveRelativeResourcePath(
    const char* parent_resource,
    const char* ref_path,
    const char* target_prefix = "")
{
    if (!ref_path || !ref_path[0])
        return std::string();

    const std::string ref = normalizeResourcePath(trimResourceWhitespace(ref_path));
    if (ref.empty())
        return std::string();

    std::string raw_prefix = target_prefix ? target_prefix : "";
    for (char& ch : raw_prefix)
    {
        if (ch == '\\')
            ch = '/';
    }
    const std::string norm_prefix = normalizeResourcePath(raw_prefix);

    std::string parent_dir = extractResourceDir(parent_resource);
    if (!norm_prefix.empty() && !parent_dir.empty())
    {
        const std::string prefix_with_slash = norm_prefix + "/";
        if (parent_dir.compare(0, prefix_with_slash.size(), prefix_with_slash) == 0)
            parent_dir.erase(0, prefix_with_slash.size());
    }

    if (parent_dir.empty())
        return ref;

    auto exists = [&](const std::string& candidate) -> bool {
        const std::string full = raw_prefix + candidate;
        return RoxResources::getResourcesProvider().has(full.c_str());
    };

    // 1. Sibling / subfolder relative to parent asset
    const std::string relative_cand = normalizeResourcePath(parent_dir + ref);
    if (!relative_cand.empty() && exists(relative_cand))
        return relative_cand;

    // 2. Resource root fallback
    if (exists(ref))
        return ref;

    // 3. Ancestor walk-up (handles legacy nested .txt like sub/shaders/a.txt -> "shaders/a.rsh")
    std::string ancestor = parent_dir;
    while (!ancestor.empty())
    {
        if (ancestor.back() == '/')
            ancestor.pop_back();
        const size_t slash = ancestor.rfind('/');
        if (slash == std::string::npos)
            break;
        ancestor.resize(slash + 1);

        const std::string anc_cand = normalizeResourcePath(ancestor + ref);
        if (!anc_cand.empty() && anc_cand != relative_cand && anc_cand != ref && exists(anc_cand))
            return anc_cand;
    }

    return ref;
}

} // namespace detail
} // namespace RoxScene
