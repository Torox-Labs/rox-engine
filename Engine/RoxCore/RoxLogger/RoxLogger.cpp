// Copyright © 2024 Torox Project
// Portions Copyright © 2013 nyan.developer@gmail.com (nya-engine)
//
// This file was modified by the Torox Project. The namespace has been renamed from nya_log to rox_log.
// 
// This file incorporates code from the nya-engine project, which is licensed under the MIT License.
// See the LICENSE-MIT file in the root directory for more information.
//
// This file is also part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License (for non-commercial and commercial use under specific conditions)
// 2. Commercial License (for use on proprietary platforms)
// See the LICENSE file in the root directory for the full Rox-engine license terms.

#include "RoxLogger.h"
#include "RoxStdoutLog.h"
#include "RoxSystem/RoxPlatform.h"

#include <stdarg.h>
#include <stdio.h>

namespace RoxLogger
{

    namespace
    {
        RoxLoggerBase*& getCurrentLogger()
        {
            static RoxLoggerBase* current_log = new RoxStdoutLog();
            return current_log;
        }
    }

    RoxLoggerBase& noLogger()
    {
        static RoxLoggerBase* l = new RoxLoggerBase();
        return *l;
    }

    void setLogger(RoxLoggerBase* l) { getCurrentLogger() = l ? l : &noLogger(); }
    RoxLoggerBase& log() { return *getCurrentLogger(); }

    RoxLoggerBase& log(const char* fmt, ...)
    {
        RoxLoggerBase& logger = log();
        if (!fmt)
            return logger;

        va_list args;
        va_start(args, fmt);

        // Calculate required buffer size - cross platform
        va_list args_copy;
        va_copy(args_copy, args);

        int needed = 0;
#ifdef ROX_PLATFORM_WINDOWS
        needed = _vscprintf(fmt, args_copy);
#else
        needed = vsnprintf(nullptr, 0, fmt, args_copy);
#endif
        va_end(args_copy);

        if (needed < 0)
        {
            va_end(args);
            return logger;
        }

        // Allocate and format string
        const size_t len = static_cast<size_t>(needed) + 1U;
        std::string buf(len, '\0');
        const int written = vsnprintf(&buf[0], len, fmt, args);
        va_end(args);

        if (written < 0)
            return logger;

        buf.resize(static_cast<size_t>(written < needed ? written : needed)); // Remove null terminator

        logger << buf;
        return logger;
    }

}
