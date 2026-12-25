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

#include "RoxStringConvert.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <cstring>

namespace RoxFormats
{

    inline std::string fixString(const std::string& s, const std::string& whitespaces = " \t\r\n")
    {
        std::string ss = s;
        std::transform(ss.begin(), ss.end(), ss.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const std::size_t startIdx = ss.find_first_not_of(whitespaces);
        if (startIdx == std::string::npos)
            return std::string("");

        const std::size_t endIdx = ss.find_last_not_of(whitespaces) + 1;
        return ss.substr(startIdx, endIdx - startIdx);
    }

    bool boolFromString(const char* s)
    {
        if (!s)
            return false;

        return std::strchr("YyTt1", s[0]) != nullptr;
    }

    RoxMath::Vector4 vec4FromString(const char* s)
    {
        RoxMath::Vector4 v;
        std::string ss = s ? s : "";
        std::replace(ss.begin(), ss.end(), ',', ' ');
        std::istringstream iss(ss);
        if (iss >> v.x)
            if (iss >> v.y)
                if (iss >> v.z)
                    iss >> v.w;
        return v;
    }

    RoxRender::Blend::MODE blendModeFromString(const char* s)
    {
        if (!s)
            return RoxRender::Blend::ONE;

        const std::string ss = fixString(s);
        if (ss == "src_alpha") return RoxRender::Blend::SRC_ALPHA;
        if (ss == "inv_src_alpha") return RoxRender::Blend::INV_SRC_ALPHA;
        if (ss == "src_color") return RoxRender::Blend::SRC_COLOR;
        if (ss == "inv_src_color") return RoxRender::Blend::INV_SRC_COLOR;
        if (ss == "dst_color") return RoxRender::Blend::DST_COLOR;
        if (ss == "inv_dst_color") return RoxRender::Blend::INV_DST_COLOR;
        if (ss == "dst_alpha") return RoxRender::Blend::DST_ALPHA;
        if (ss == "inv_dst_alpha") return RoxRender::Blend::INV_DST_ALPHA;
        if (ss == "zero") return RoxRender::Blend::ZERO;
        if (ss == "one") return RoxRender::Blend::ONE;

        return RoxRender::Blend::ONE;
    }

    bool blendModeFromString(const char* s, RoxRender::Blend::MODE& srcOut, RoxRender::Blend::MODE& dstOut)
    {
        if (!s)
            return false;

        std::string str = s;

        const std::size_t divIdx = str.find(':');
        if (divIdx == std::string::npos)
        {
            srcOut = RoxRender::Blend::ONE;
            dstOut = RoxRender::Blend::ZERO;
            return false;
        }

        dstOut = blendModeFromString(str.substr(divIdx + 1).c_str());
        str.resize(divIdx);
        srcOut = blendModeFromString(str.c_str());
        return true;
    }

    bool cullFaceFromString(const char* s, RoxRender::CullFace::ORDER& orderOut)
    {
        if (!s)
            return false;

        const std::string ss = fixString(s);
        if (ss == "cw")
        {
            orderOut = RoxRender::CullFace::CW;
            return true;
        }

        if (ss == "ccw")
        {
            orderOut = RoxRender::CullFace::CCW;
            return true;
        }

        orderOut = RoxRender::CullFace::CCW;
        return false;
    }

}