// Updated by the Rox-engine
// Copyright © 2024 Torox Project
//
// This file is part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License: for non-commercial and commercial use under specific conditions.
// 2. Commercial License: for use on proprietary platforms.
// 
// For full licensing terms, please refer to the LICENSE file in the root directory of this project.

#include "RoxPlatformFactory.h"
#include "RoxSystem/RoxPlatform.h"

#ifdef ROX_PLATFORM_WINDOWS
#include "RoxWindowsAdapter.h"
#endif

#ifdef ROX_PLATFORM_ANDROID
#include "RoxAndroidAdapter.h"
#endif

#ifdef ROX_PLATFORM_LINUX
#include "RoxLinuxAdapter.h"
#endif

#ifdef ROX_PLATFORM_APPLE
#include "RoxMacAdapter.h"
#endif

namespace RoxApp
{
	IRoxPlatformAdapter* createPlatformAdapter()
	{
#ifdef ROX_PLATFORM_WINDOWS
		return new RoxWindowsAdapter();
#elif defined(ROX_PLATFORM_ANDROID)
		return new RoxAndroidAdapter();
#elif defined(ROX_PLATFORM_LINUX)
		return new RoxLinuxAdapter();
#elif defined(ROX_PLATFORM_APPLE)
		return new RoxMacAdapter();
#else
		return nullptr;
#endif
	}
}
