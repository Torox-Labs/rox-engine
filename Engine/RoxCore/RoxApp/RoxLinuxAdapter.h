// Updated by the Rox-engine
// Copyright © 2024 Torox Project
//
// This file is part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License: for non-commercial and commercial use under specific conditions.
// 2. Commercial License: for use on proprietary platforms.
//
// For full licensing terms, please refer to the LICENSE file in the root directory of this project.

#pragma once

#include "IRoxPlatformAdapter.h"
#include "RoxApp.h"
#include "RoxSystem/RoxPlatform.h"
#include <string>

#ifdef ROX_PLATFORM_LINUX

// Low-level Linux desktop adapter.
//
// - Windowing and input: Xlib (X11). On Wayland desktops it runs through XWayland.
// - OpenGL context:      GLX, loaded at runtime from libGL.so.1 with dlopen(),
//                        so the engine has no build-time OpenGL dependency.
// - No SDL/GLFW or other third-party windowing libraries are used.

// Opaque X11/GLX types, so engine users never need the X11 headers.
typedef struct _XDisplay Display;
typedef struct __GLXcontextRec* GLXContext;
typedef union _XEvent XEvent;

namespace RoxApp
{
    class RoxLinuxAdapter : public IRoxPlatformAdapter
    {
    public:
        RoxLinuxAdapter();
        ~RoxLinuxAdapter() override;

        void startWindowed(int x, int y, unsigned int w, unsigned int h, int antialiasing, RoxApp& app) override;
        void startFullscreen(unsigned int w, unsigned int h, int antialiasing, RoxApp& app) override;
        void setTitle(const char* title) override;
        std::string getTitle() override;
        void setVirtualKeyboard(::RoxInput::VIRTUAL_KEYBOARD_TYPE type) override;
        void setMousePos(int x, int y) override;
        void finish(RoxApp& app) override;

    private:
        bool createWindow(int x, int y, unsigned int w, unsigned int h, int antialiasing, bool fullscreen);
        void runLoop(unsigned int w, unsigned int h);
        void processEvent(XEvent& event);
        void destroyWindow();

        static unsigned int getX11Key(unsigned long keysym);

    private:
        RoxApp* m_app;

        Display* m_display;
        unsigned long m_window;         // X11 Window (XID)
        unsigned long m_colormap;       // X11 Colormap (XID)
        unsigned long m_wmDeleteWindow; // WM_DELETE_WINDOW atom
        GLXContext m_context;
        void* m_inputMethod;            // XIM, for UTF-8 text input
        void* m_inputContext;           // XIC

        std::string m_title;
        unsigned long m_time;
        unsigned int m_width;
        unsigned int m_height;
        bool m_running;
        bool m_suspended;
        bool m_keyDown[256];            // indexed by X11 keycode, used to detect autorepeat
    };
}

#endif
