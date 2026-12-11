// Updated by the Rox-engine
// Copyright © 2024 Torox Project
//
// This file is part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License: for non-commercial and commercial use under specific conditions.
// 2. Commercial License: for use on proprietary platforms.
//
// For full licensing terms, please refer to the LICENSE file in the root directory of this project.

#pragma once

// Unified platform detection macros.
// Compilers use inconsistent casing for predefined macros (_WIN32, __APPLE__,
// __ANDROID__, lowercase __linux__). Use ROX_PLATFORM_* everywhere in the engine.

#if defined(_WIN32)
    #define ROX_PLATFORM_WINDOWS 1
#elif defined(__ANDROID__)
    #define ROX_PLATFORM_ANDROID 1
#elif defined(__APPLE__)
    #define ROX_PLATFORM_APPLE 1
#elif defined(__EMSCRIPTEN__)
    #define ROX_PLATFORM_EMSCRIPTEN 1
#elif defined(__linux__)
    #define ROX_PLATFORM_LINUX 1
#endif
