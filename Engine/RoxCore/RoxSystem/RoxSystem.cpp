// Updated By the ROX_ENGINE
// Copyright © 2024 Torox Project
// Portions Copyright © 2013 nyan.developer@gmail.com (nya-engine)
//
// This file was modified by the Torox Project.
// Drop support for METRO, FLUENT style.
// Drop Support for Android, iOS
// Update the code to be compatible with the latest version of the engine.
// Optimisation and code cleaning for a better performance.
// 
// This file incorporates code from the nya-engine project, which is licensed under the MIT License.
// See the LICENSE-MIT file in the root directory for more information.
//
// This file is also part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License (for non-commercial and commercial use under specific conditions)
// 2. Commercial License (for use on proprietary platforms)
// See the LICENSE file in the root directory for the full Rox-engine license terms.

#include "RoxSystem.h"
#include "RoxPlatform.h"

#include <cstdio>
#include <iomanip>
#include <iostream>
#include <string>

#ifdef ROX_PLATFORM_APPLE
    #include <mach-o/dyld.h>
    #include <climits>
    #include <cstring>
    #include <vector>
#elif defined(ROX_PLATFORM_WINDOWS)
    #include <windows.h>
    #include <cstring>

    #if defined(_MSC_VER) && _MSC_VER >= 1900
		#if _WIN32_WINNT >= _WIN32_WINNT_WIN10

			#include "winapifamily.h"

		#endif
    #endif
#endif


#ifndef ROX_PLATFORM_WINDOWS
    #include <stdlib.h>
    #include <unistd.h>
    #include <sys/types.h>
    #include <pwd.h>
    #include <ctime>
#endif

#ifdef ROX_PLATFORM_LINUX
    #include <cstdio>
    #include <cstring>
    #include <sys/stat.h>
#endif

namespace
{
    RoxLogger::RoxLoggerBase *system_log=0;
}

namespace RoxSystem
{
void setLogger(RoxLogger::RoxLoggerBase *l) {
    system_log=l;
}

RoxLogger::RoxLoggerBase &log()
{
    if(!system_log)
        return RoxLogger::log();
    
    return *system_log;
}

const char *getAppPath()
{
    static const std::string path = []() -> std::string {
        const size_t max_path=4096;
        char buf[max_path]="";
        (void)max_path;
        (void)buf;
#ifdef ROX_PLATFORM_APPLE
        uint32_t size = 0;
        _NSGetExecutablePath(nullptr, &size);
        if (size > 0)
        {
            std::vector<char> raw(size + 1, '\0');
            if (_NSGetExecutablePath(raw.data(), &size) == 0)
            {
                char resolved[PATH_MAX];
                const char* src = realpath(raw.data(), resolved) ? resolved : raw.data();
                std::strncpy(buf, src, max_path - 1);
                buf[max_path - 1] = '\0';
                char* last_slash = std::strrchr(buf, '/');
                if (last_slash)
                    *(last_slash + 1) = '\0';
            }
        }
#elif defined(ROX_PLATFORM_WINDOWS)

        const DWORD len=GetModuleFileNameA(0,
                                           buf,
                                           static_cast<DWORD>(max_path));
        if(len>0 && len<max_path)
        {
            buf[len]=0;
            char *last_slash=strrchr(buf,
                                     '\\');
            if(last_slash)
                *(last_slash+1) = 0;

            for(size_t i=0;buf[i]!=0;++i)
            {
                if(buf[i]=='\\')
                    buf[i]='/';
            }
        }
        else
            buf[0]=0;

#elif defined(ROX_PLATFORM_EMSCRIPTEN)
#elif defined(ROX_PLATFORM_LINUX)

        // Directory of the running executable, with a trailing slash
        const ssize_t len=readlink("/proc/self/exe", buf, max_path-1);
        if(len>0)
        {
            buf[len]=0;
            char *last_slash=strrchr(buf, '/');
            if(last_slash)
                *(last_slash+1)=0;
        }
        else
            buf[0]=0;

#else
#endif
        return std::string(buf);
    }();

    return path.c_str();
}

const char *getUserPath()
{
    struct UserPathCache
    {
        bool valid;
        std::string path;
    };

    static const UserPathCache cache = []() -> UserPathCache {
        UserPathCache result{false, ""};
        const size_t max_path=4096;
        char buf[max_path]="";
        (void)max_path;
        (void)buf;
#ifdef ROX_PLATFORM_WINDOWS

        const char *p=getenv("APPDATA");
        if(!p)
            return result;
        
        snprintf(buf, max_path, "%s/", p);

        for(size_t i=0;buf[i]!=0;++i)
        {
            if(buf[i]=='\\')
                buf[i]='/';
        }
        result.valid=true;
        result.path=buf;

#elif defined(ROX_PLATFORM_APPLE)

        const char *home=getenv("HOME");
        if(!home || !home[0])
        {
            const passwd *pw=getpwuid(getuid());
            home=pw ? pw->pw_dir : 0;
        }

        if(!home || !home[0])
            return result;

        snprintf(buf, max_path, "%s/Library/Application Support/", home);
        result.valid=true;
        result.path=buf;

#elif defined(ROX_PLATFORM_LINUX)

        // XDG Base Directory spec: $XDG_DATA_HOME, otherwise ~/.local/share
        const char *xdg=getenv("XDG_DATA_HOME");
        if(xdg && xdg[0])
        {
            snprintf(buf, max_path, "%s/", xdg);
            result.valid=true;
            result.path=buf;
        }
        else
        {
            const char *home=getenv("HOME");
            if(!home || !home[0])
            {
                const passwd *pw=getpwuid(getuid());
                home=pw ? pw->pw_dir : 0;
            }

            if(!home)
                return result;

            snprintf(buf, max_path, "%s/.local/share/", home);
            result.valid=true;
            result.path=buf;
        }

#endif
        return result;
    }();

    return cache.valid ? cache.path.c_str() : 0;
}

#ifdef ROX_PLATFORM_WINDOWS

#pragma comment( lib, "winmm.lib")   

unsigned long getTime()
{
    return timeGetTime();
}

#else

// Milliseconds from a monotonic clock (same unit as timeGetTime() on Windows).
// CLOCK_MONOTONIC is not affected by system clock changes, so frame deltas never go negative.
unsigned long getTime()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<unsigned long>(ts.tv_sec) * 1000UL +
           static_cast<unsigned long>(ts.tv_nsec / 1000000L);
}

#endif

}

