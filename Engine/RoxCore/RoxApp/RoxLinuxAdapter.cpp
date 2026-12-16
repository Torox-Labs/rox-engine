// Updated by the Rox-engine
// Copyright © 2024 Torox Project
//
// This file is part of the Rox-engine, which is licensed under a dual-license system:
// 1. Free Use License: for non-commercial and commercial use under specific conditions.
// 2. Commercial License: for use on proprietary platforms.
//
// For full licensing terms, please refer to the LICENSE file in the root directory of this project.

#include "RoxLinuxAdapter.h"

#ifdef ROX_PLATFORM_LINUX

#include "RoxSystem/RoxSystem.h"
#include "RoxRender/RoxRender.h"

#include <glad/glad.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>

#include <dlfcn.h>
#include <unistd.h>
#include <clocale>
#include <cstring>

#pragma region GLX definitions (from <GL/glx.h> / <GL/glxext.h>)

// GLX is loaded at runtime from libGL.so.1, so we declare only what we use
// instead of depending on the GL development headers.

typedef struct __GLXFBConfigRec* GLXFBConfig;
typedef XID GLXDrawable;

#define GLX_DOUBLEBUFFER                    5
#define GLX_RED_SIZE                        8
#define GLX_GREEN_SIZE                      9
#define GLX_BLUE_SIZE                       10
#define GLX_ALPHA_SIZE                      11
#define GLX_DEPTH_SIZE                      12
#define GLX_STENCIL_SIZE                    13
#define GLX_X_VISUAL_TYPE                   0x22
#define GLX_TRUE_COLOR                      0x8002
#define GLX_DRAWABLE_TYPE                   0x8010
#define GLX_RENDER_TYPE                     0x8011
#define GLX_X_RENDERABLE                    0x8012
#define GLX_RGBA_TYPE                       0x8014
#define GLX_WINDOW_BIT                      0x00000001
#define GLX_RGBA_BIT                        0x00000001
#define GLX_SAMPLE_BUFFERS                  100000
#define GLX_SAMPLES                         100001

#define GLX_CONTEXT_MAJOR_VERSION_ARB       0x2091
#define GLX_CONTEXT_MINOR_VERSION_ARB       0x2092
#define GLX_CONTEXT_FLAGS_ARB               0x2094
#define GLX_CONTEXT_PROFILE_MASK_ARB        0x9126
#define GLX_CONTEXT_CORE_PROFILE_BIT_ARB    0x00000001

typedef Bool         (*PFNGLXQUERYVERSIONPROC)(Display*, int*, int*);
typedef GLXFBConfig* (*PFNGLXCHOOSEFBCONFIGPROC)(Display*, int, const int*, int*);
typedef XVisualInfo* (*PFNGLXGETVISUALFROMFBCONFIGPROC)(Display*, GLXFBConfig);
typedef int          (*PFNGLXGETFBCONFIGATTRIBPROC)(Display*, GLXFBConfig, int, int*);
typedef GLXContext   (*PFNGLXCREATENEWCONTEXTPROC)(Display*, GLXFBConfig, int, GLXContext, Bool);
typedef Bool         (*PFNGLXMAKECURRENTPROC)(Display*, GLXDrawable, GLXContext);
typedef void         (*PFNGLXSWAPBUFFERSPROC)(Display*, GLXDrawable);
typedef void         (*PFNGLXDESTROYCONTEXTPROC)(Display*, GLXContext);
typedef const char*  (*PFNGLXQUERYEXTENSIONSSTRINGPROC)(Display*, int);
typedef void*        (*PFNGLXGETPROCADDRESSPROC)(const unsigned char*);

typedef GLXContext   (*PFNGLXCREATECONTEXTATTRIBSARBPROC)(Display*, GLXFBConfig, GLXContext, Bool, const int*);
typedef void         (*PFNGLXSWAPINTERVALEXTPROC)(Display*, GLXDrawable, int);
typedef int          (*PFNGLXSWAPINTERVALMESAPROC)(unsigned int);
typedef int          (*PFNGLXSWAPINTERVALSGIPROC)(int);

#pragma endregion

namespace
{
    // ------------------------------------------------------------------
    // Runtime GLX loader
    // ------------------------------------------------------------------
    struct GLXApi
    {
        void* m_lib = nullptr;

        PFNGLXQUERYVERSIONPROC          glxQueryVersion = nullptr;
        PFNGLXCHOOSEFBCONFIGPROC        glxChooseFBConfig = nullptr;
        PFNGLXGETVISUALFROMFBCONFIGPROC glxGetVisualFromFBConfig = nullptr;
        PFNGLXGETFBCONFIGATTRIBPROC     glxGetFBConfigAttrib = nullptr;
        PFNGLXCREATENEWCONTEXTPROC      glxCreateNewContext = nullptr;
        PFNGLXMAKECURRENTPROC           glxMakeCurrent = nullptr;
        PFNGLXSWAPBUFFERSPROC           glxSwapBuffers = nullptr;
        PFNGLXDESTROYCONTEXTPROC        glxDestroyContext = nullptr;
        PFNGLXQUERYEXTENSIONSSTRINGPROC glxQueryExtensionsString = nullptr;
        PFNGLXGETPROCADDRESSPROC        glxGetProcAddress = nullptr;

        bool load()
        {
            if (m_lib)
                return true;

            const char* names[] = { "libGL.so.1", "libGL.so" };
            for (const char* name : names)
            {
                m_lib = dlopen(name, RTLD_NOW | RTLD_GLOBAL);
                if (m_lib)
                    break;
            }

            if (!m_lib)
            {
                RoxSystem::log() << "RoxLinuxAdapter: unable to load libGL.so.1 (" << dlerror() << ")\n";
                return false;
            }

            glxQueryVersion          = (PFNGLXQUERYVERSIONPROC)dlsym(m_lib, "glXQueryVersion");
            glxChooseFBConfig        = (PFNGLXCHOOSEFBCONFIGPROC)dlsym(m_lib, "glXChooseFBConfig");
            glxGetVisualFromFBConfig = (PFNGLXGETVISUALFROMFBCONFIGPROC)dlsym(m_lib, "glXGetVisualFromFBConfig");
            glxGetFBConfigAttrib     = (PFNGLXGETFBCONFIGATTRIBPROC)dlsym(m_lib, "glXGetFBConfigAttrib");
            glxCreateNewContext      = (PFNGLXCREATENEWCONTEXTPROC)dlsym(m_lib, "glXCreateNewContext");
            glxMakeCurrent           = (PFNGLXMAKECURRENTPROC)dlsym(m_lib, "glXMakeCurrent");
            glxSwapBuffers           = (PFNGLXSWAPBUFFERSPROC)dlsym(m_lib, "glXSwapBuffers");
            glxDestroyContext        = (PFNGLXDESTROYCONTEXTPROC)dlsym(m_lib, "glXDestroyContext");
            glxQueryExtensionsString = (PFNGLXQUERYEXTENSIONSSTRINGPROC)dlsym(m_lib, "glXQueryExtensionsString");
            glxGetProcAddress        = (PFNGLXGETPROCADDRESSPROC)dlsym(m_lib, "glXGetProcAddressARB");

            if (!glxQueryVersion || !glxChooseFBConfig || !glxGetVisualFromFBConfig || !glxGetFBConfigAttrib ||
                !glxCreateNewContext || !glxMakeCurrent || !glxSwapBuffers || !glxDestroyContext ||
                !glxQueryExtensionsString || !glxGetProcAddress)
            {
                RoxSystem::log() << "RoxLinuxAdapter: libGL is missing required GLX 1.3 functions\n";
                dlclose(m_lib);
                m_lib = nullptr;
                return false;
            }

            return true;
        }

        void* getProcAddress(const char* name) const
        {
            return glxGetProcAddress((const unsigned char*)name);
        }
    };

    GLXApi s_glx;

    bool hasGLXExtension(const char* extensionList, const char* extension)
    {
        if (!extensionList || !extension)
            return false;

        const size_t length = strlen(extension);
        for (const char* pos = strstr(extensionList, extension); pos; pos = strstr(pos + length, extension))
        {
            const bool startOk = (pos == extensionList) || (pos[-1] == ' ');
            const bool endOk = (pos[length] == ' ') || (pos[length] == '\0');
            if (startOk && endOk)
                return true;
        }
        return false;
    }

    // Context creation can fail with an X protocol error (e.g. unsupported version).
    // By default Xlib terminates the process on errors, so trap them while creating contexts.
    bool s_xErrorOccurred = false;
    int trapXError(Display*, XErrorEvent*)
    {
        s_xErrorOccurred = true;
        return 0;
    }

    // Decode a UTF-8 string into Unicode code points.
    template<typename Callback>
    void forEachCodepoint(const char* str, int length, Callback callback)
    {
        const unsigned char* current = (const unsigned char*)str;
        const unsigned char* end = current + length;
        while (current < end)
        {
            unsigned int codepoint = *current++;
            int extraBytes = 0;
            if (codepoint >= 0xF0)      { codepoint &= 0x07; extraBytes = 3; }
            else if (codepoint >= 0xE0) { codepoint &= 0x0F; extraBytes = 2; }
            else if (codepoint >= 0xC0) { codepoint &= 0x1F; extraBytes = 1; }

            for (; extraBytes > 0 && current < end; --extraBytes)
                codepoint = (codepoint << 6) | (*current++ & 0x3F);

            callback(codepoint);
        }
    }
}

namespace RoxApp
{
    RoxLinuxAdapter::RoxLinuxAdapter()
        : m_app(nullptr),
          m_display(nullptr),
          m_window(0),
          m_colormap(0),
          m_wmDeleteWindow(0),
          m_context(nullptr),
          m_inputMethod(nullptr),
          m_inputContext(nullptr),
          m_title("Rox engine"),
          m_time(0),
          m_width(0),
          m_height(0),
          m_running(false),
          m_suspended(false)
    {
        memset(m_keyDown, 0, sizeof(m_keyDown));
    }

    RoxLinuxAdapter::~RoxLinuxAdapter()
    {
        destroyWindow();
    }

    void RoxLinuxAdapter::startWindowed(int x, int y, unsigned int w, unsigned int h, int antialiasing, RoxApp& app)
    {
        RoxLogger::log() << "Linux Window Creation (X11)\n";
        m_app = &app;

        if (!createWindow(x, y, w, h, antialiasing, false))
        {
            destroyWindow();
            return;
        }

        runLoop(m_width, m_height);
    }

    void RoxLinuxAdapter::startFullscreen(unsigned int w, unsigned int h, int antialiasing, RoxApp& app)
    {
        RoxLogger::log() << "Linux Window Creation (X11, fullscreen)\n";
        m_app = &app;

        if (!createWindow(0, 0, w, h, antialiasing, true))
        {
            destroyWindow();
            return;
        }

        runLoop(m_width, m_height);
    }

    bool RoxLinuxAdapter::createWindow(int x, int y, unsigned int w, unsigned int h, int antialiasing, bool fullscreen)
    {
        // Allow XOpenIM to pick up the user's locale for proper text input
        setlocale(LC_CTYPE, "");

        m_display = XOpenDisplay(nullptr);
        if (!m_display)
        {
            RoxSystem::log() << "RoxLinuxAdapter: unable to open X display. Is DISPLAY set?\n";
            return false;
        }

        if (!s_glx.load())
            return false;

        int glxMajor = 0, glxMinor = 0;
        if (!s_glx.glxQueryVersion(m_display, &glxMajor, &glxMinor) || (glxMajor == 1 && glxMinor < 3))
        {
            RoxSystem::log() << "RoxLinuxAdapter: GLX 1.3 or newer is required\n";
            return false;
        }

        const int screen = DefaultScreen(m_display);
        const Window root = RootWindow(m_display, screen);

        if (fullscreen || !w || !h)
        {
            if (!w) w = (unsigned int)DisplayWidth(m_display, screen);
            if (!h) h = (unsigned int)DisplayHeight(m_display, screen);
        }

        // ---------------- Framebuffer configuration ----------------
        GLXFBConfig fbConfig = nullptr;
        for (int attempt = 0; attempt < 2 && !fbConfig; ++attempt)
        {
            const bool wantAA = (attempt == 0 && antialiasing > 0);
            const int attribs[] = {
                GLX_X_RENDERABLE,   True,
                GLX_DRAWABLE_TYPE,  GLX_WINDOW_BIT,
                GLX_RENDER_TYPE,    GLX_RGBA_BIT,
                GLX_X_VISUAL_TYPE,  GLX_TRUE_COLOR,
                GLX_RED_SIZE,       8,
                GLX_GREEN_SIZE,     8,
                GLX_BLUE_SIZE,      8,
                GLX_ALPHA_SIZE,     8,
                GLX_DEPTH_SIZE,     24,
                GLX_STENCIL_SIZE,   8,
                GLX_DOUBLEBUFFER,   True,
                GLX_SAMPLE_BUFFERS, wantAA ? 1 : 0,
                GLX_SAMPLES,        wantAA ? antialiasing : 0,
                None
            };

            int count = 0;
            GLXFBConfig* configs = s_glx.glxChooseFBConfig(m_display, screen, attribs, &count);
            if (configs && count > 0)
                fbConfig = configs[0];
            if (configs)
                XFree(configs);

            if (!fbConfig && wantAA)
            {
                RoxSystem::log() << "RoxLinuxAdapter: " << antialiasing << "x antialiasing not available, disabling it\n";
                antialiasing = 0;
            }
        }

        if (!fbConfig)
        {
            RoxSystem::log() << "RoxLinuxAdapter: no suitable GLX framebuffer config\n";
            return false;
        }

        XVisualInfo* visual = s_glx.glxGetVisualFromFBConfig(m_display, fbConfig);
        if (!visual)
        {
            RoxSystem::log() << "RoxLinuxAdapter: no X visual for the framebuffer config\n";
            return false;
        }

        // ---------------- Window ----------------
        m_colormap = XCreateColormap(m_display, root, visual->visual, AllocNone);

        XSetWindowAttributes windowAttribs;
        memset(&windowAttribs, 0, sizeof(windowAttribs));
        windowAttribs.colormap = m_colormap;
        windowAttribs.background_pixel = 0;
        windowAttribs.border_pixel = 0;
        windowAttribs.event_mask = ExposureMask | StructureNotifyMask | FocusChangeMask |
                                   KeyPressMask | KeyReleaseMask |
                                   ButtonPressMask | ButtonReleaseMask | PointerMotionMask;

        m_window = XCreateWindow(m_display, root, x, y, w, h, 0, visual->depth, InputOutput,
                                 visual->visual, CWColormap | CWBorderPixel | CWBackPixel | CWEventMask, &windowAttribs);
        XFree(visual);

        if (!m_window)
        {
            RoxSystem::log() << "RoxLinuxAdapter: failed to create X11 window\n";
            return false;
        }

        // Ask the window manager to respect our position and size
        XSizeHints* sizeHints = XAllocSizeHints();
        if (sizeHints)
        {
            sizeHints->flags = USPosition | USSize;
            sizeHints->x = x;
            sizeHints->y = y;
            sizeHints->width = (int)w;
            sizeHints->height = (int)h;
            XSetWMNormalHints(m_display, m_window, sizeHints);
            XFree(sizeHints);
        }

        // Application class, used by desktops for icons and grouping
        XClassHint* classHint = XAllocClassHint();
        if (classHint)
        {
            classHint->res_name = (char*)"rox_engine";
            classHint->res_class = (char*)"RoxEngine";
            XSetClassHint(m_display, m_window, classHint);
            XFree(classHint);
        }

        // Receive a message instead of being killed when the user closes the window
        Atom wmDelete = XInternAtom(m_display, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(m_display, m_window, &wmDelete, 1);
        m_wmDeleteWindow = wmDelete;

        // Publish process ID for window managers and desktop environments (EWMH)
        const unsigned long pid = static_cast<unsigned long>(getpid());
        Atom netWmPid = XInternAtom(m_display, "_NET_WM_PID", False);
        XChangeProperty(m_display, m_window, netWmPid, XA_CARDINAL, 32, PropModeReplace,
                        (const unsigned char*)&pid, 1);

        if (fullscreen)
        {
            // EWMH fullscreen hint; set before mapping so the window manager applies it immediately
            Atom wmState = XInternAtom(m_display, "_NET_WM_STATE", False);
            Atom wmFullscreen = XInternAtom(m_display, "_NET_WM_STATE_FULLSCREEN", False);
            XChangeProperty(m_display, m_window, wmState, XA_ATOM, 32, PropModeReplace,
                            (unsigned char*)&wmFullscreen, 1);
        }

        setTitle(m_title.c_str());

        // Detectable autorepeat: held keys send repeated KeyPress without fake KeyRelease events
        Bool detectableSupported = False;
        XkbSetDetectableAutoRepeat(m_display, True, &detectableSupported);

        // Input method for UTF-8 text input (onCharcode)
        XIM inputMethod = XOpenIM(m_display, nullptr, nullptr, nullptr);
        if (inputMethod)
        {
            XIC inputContext = XCreateIC(inputMethod, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                                         XNClientWindow, m_window, XNFocusWindow, m_window, (char*)nullptr);
            m_inputMethod = inputMethod;
            m_inputContext = inputContext;
        }

        // ---------------- OpenGL context ----------------
        s_xErrorOccurred = false;
        int (*previousHandler)(Display*, XErrorEvent*) = XSetErrorHandler(trapXError);

        const char* glxExtensions = s_glx.glxQueryExtensionsString(m_display, screen);
        PFNGLXCREATECONTEXTATTRIBSARBPROC glxCreateContextAttribsARB = nullptr;
        if (hasGLXExtension(glxExtensions, "GLX_ARB_create_context"))
            glxCreateContextAttribsARB = (PFNGLXCREATECONTEXTATTRIBSARBPROC)s_glx.getProcAddress("glXCreateContextAttribsARB");

        if (glxCreateContextAttribsARB)
        {
            // OpenGL 3.3 core profile, same as the Windows adapter
            const int contextAttribs[] = {
                GLX_CONTEXT_MAJOR_VERSION_ARB, 3,
                GLX_CONTEXT_MINOR_VERSION_ARB, 3,
                GLX_CONTEXT_FLAGS_ARB, 0,
                GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB,
                None
            };

            m_context = glxCreateContextAttribsARB(m_display, fbConfig, nullptr, True, contextAttribs);
            XSync(m_display, False);

            if (s_xErrorOccurred || !m_context)
            {
                RoxSystem::log() << "RoxLinuxAdapter: OpenGL 3.3 core context not available, falling back\n";
                if (m_context)
                {
                    s_glx.glxDestroyContext(m_display, m_context);
                    XSync(m_display, False);
                }
                m_context = nullptr;
                s_xErrorOccurred = false;
            }
        }

        if (!m_context)
        {
            // Legacy context: whatever version the driver provides
            m_context = s_glx.glxCreateNewContext(m_display, fbConfig, GLX_RGBA_TYPE, nullptr, True);
            XSync(m_display, False);
        }

        if (!m_context || s_xErrorOccurred)
        {
            RoxSystem::log() << "RoxLinuxAdapter: failed to create OpenGL context\n";
            if (m_context)
            {
                s_glx.glxDestroyContext(m_display, m_context);
                XSync(m_display, False);
            }
            XSetErrorHandler(previousHandler);
            m_context = nullptr;
            return false;
        }

        XSetErrorHandler(previousHandler);

        XMapWindow(m_display, m_window);
        XFlush(m_display);

        if (!s_glx.glxMakeCurrent(m_display, m_window, m_context))
        {
            RoxSystem::log() << "RoxLinuxAdapter: glXMakeCurrent failed\n";
            return false;
        }

        // Load GLAD
        if (!gladLoadGL())
        {
            RoxLogger::log() << "Couldn't Load GLAD\n";
            return false;
        }

        RoxLogger::log() << "OpenGL Version " << GLVersion.major << "." << GLVersion.minor << "\n";
        RoxLogger::log() << "OpenGL Renderer " << (const char*)glGetString(GL_RENDERER) << "\n";

        // Vertical synchronization
        bool vsyncEnabled = false;
        if (hasGLXExtension(glxExtensions, "GLX_EXT_swap_control"))
        {
            PFNGLXSWAPINTERVALEXTPROC glxSwapIntervalEXT = (PFNGLXSWAPINTERVALEXTPROC)s_glx.getProcAddress("glXSwapIntervalEXT");
            if (glxSwapIntervalEXT)
            {
                glxSwapIntervalEXT(m_display, m_window, 1);
                vsyncEnabled = true;
            }
        }
        if (!vsyncEnabled && hasGLXExtension(glxExtensions, "GLX_MESA_swap_control"))
        {
            PFNGLXSWAPINTERVALMESAPROC glxSwapIntervalMESA = (PFNGLXSWAPINTERVALMESAPROC)s_glx.getProcAddress("glXSwapIntervalMESA");
            vsyncEnabled = glxSwapIntervalMESA && glxSwapIntervalMESA(1) == 0;
        }
        if (!vsyncEnabled && hasGLXExtension(glxExtensions, "GLX_SGI_swap_control"))
        {
            PFNGLXSWAPINTERVALSGIPROC glxSwapIntervalSGI = (PFNGLXSWAPINTERVALSGIPROC)s_glx.getProcAddress("glXSwapIntervalSGI");
            vsyncEnabled = glxSwapIntervalSGI && glxSwapIntervalSGI(1) == 0;
        }
        RoxLogger::log() << (vsyncEnabled ? "Enabled VSync\n" : "VSync not supported\n");

        if (antialiasing > 1)
            glEnable(GL_MULTISAMPLE);

        m_width = w;
        m_height = h;
        return true;
    }

    void RoxLinuxAdapter::runLoop(unsigned int w, unsigned int h)
    {
        RoxApp& app = *m_app;

        RoxRender::setViewport(0, 0, w, h);
        app.onResize(w, h);

        m_time = RoxSystem::getTime();

        if (app.onSplash())
            s_glx.glxSwapBuffers(m_display, m_window);

        app.onInit();

        m_time = RoxSystem::getTime();
        m_running = true;

        // Main loop
        while (m_running)
        {
            while (m_running && XPending(m_display))
            {
                XEvent event;
                XNextEvent(m_display, &event);
                processEvent(event);
            }

            if (!m_running)
                break;

            if (m_suspended)
            {
                // Window is minimized: don't render, don't burn CPU
                usleep(10000);
                m_time = RoxSystem::getTime();
                continue;
            }

            const unsigned long time = RoxSystem::getTime();
            const unsigned int dt = static_cast<unsigned int>(time - m_time);
            m_time = time;

            app.onFrame(dt);

            if (m_running)
                s_glx.glxSwapBuffers(m_display, m_window);
        }

        destroyWindow();
    }

    void RoxLinuxAdapter::processEvent(XEvent& event)
    {
        RoxApp& app = *m_app;

        if (m_inputContext && XFilterEvent(&event, None))
            return;

        switch (event.type)
        {
        case ClientMessage:
            if ((unsigned long)event.xclient.data.l[0] == m_wmDeleteWindow)
                m_running = false;
            break;

        case ConfigureNotify:
            {
                const unsigned int w = (unsigned int)event.xconfigure.width;
                const unsigned int h = (unsigned int)event.xconfigure.height;
                if (w != m_width || h != m_height)
                {
                    m_width = w;
                    m_height = h;
                    RoxRender::setViewport(0, 0, w, h);
                    app.onResize(w, h);
                }
            }
            break;

        case UnmapNotify:
            if (!m_suspended)
            {
                m_suspended = true;
                app.onSuspend();
            }
            break;

        case MapNotify:
            if (m_suspended)
            {
                m_suspended = false;
                app.onRestore();
            }
            break;

        case FocusIn:
            if (m_inputContext)
                XSetICFocus((XIC)m_inputContext);
            break;

        case FocusOut:
            if (m_inputContext)
                XUnsetICFocus((XIC)m_inputContext);
            // Release keys that were held while we lose focus, so they don't get stuck
            memset(m_keyDown, 0, sizeof(m_keyDown));
            break;

        case MotionNotify:
            app.onMouseMove(event.xmotion.x, event.xmotion.y);
            break;

        case ButtonPress:
        case ButtonRelease:
            {
                const bool pressed = (event.type == ButtonPress);
                switch (event.xbutton.button)
                {
                case Button1: app.onMouseButton(::RoxInput::MOUSE_LEFT, pressed); break;
                case Button2: app.onMouseButton(::RoxInput::MOUSE_MIDDLE, pressed); break;
                case Button3: app.onMouseButton(::RoxInput::MOUSE_RIGHT, pressed); break;

                // X11 reports the scroll wheel as buttons 4-7 (press only matters)
                case Button4: if (pressed) app.onMouseScroll(0, 1); break;
                case Button5: if (pressed) app.onMouseScroll(0, -1); break;
                case 6:       if (pressed) app.onMouseScroll(-1, 0); break;
                case 7:       if (pressed) app.onMouseScroll(1, 0); break;
                }
            }
            break;

        case KeyPress:
            {
                const unsigned int keycode = event.xkey.keycode & 0xff;
                const bool autorepeat = m_keyDown[keycode];
                m_keyDown[keycode] = true;

                // Index 0 = unshifted keysym, so 'A' and 'a' both map to KEY_A
                const unsigned int x11Key = getX11Key(XLookupKeysym(&event.xkey, 0));
                if (x11Key)
                    app.onKeyDown(x11Key, true);

                // Text input
                char buffer[64];
                KeySym keysym = 0;
                int length = 0;
                if (m_inputContext)
                {
                    Status status = 0;
                    length = Xutf8LookupString((XIC)m_inputContext, &event.xkey, buffer, sizeof(buffer) - 1, &keysym, &status);
                    if (status != XLookupChars && status != XLookupBoth)
                        length = 0;
                }
                else
                {
                    length = XLookupString(&event.xkey, buffer, sizeof(buffer) - 1, &keysym, nullptr);
                }

                if (length > 0)
                {
                    forEachCodepoint(buffer, length, [&](unsigned int codepoint)
                    {
                        // Skip control characters except common editing ones, like WM_CHAR does
                        if (codepoint >= 32 || codepoint == '\r' || codepoint == '\t' || codepoint == '\b')
                            app.onCharcode(codepoint, true, autorepeat);
                    });
                }
            }
            break;

        case KeyRelease:
            {
                const unsigned int keycode = event.xkey.keycode & 0xff;
                m_keyDown[keycode] = false;

                const unsigned int x11Key = getX11Key(XLookupKeysym(&event.xkey, 0));
                if (x11Key)
                    app.onKeyUp(x11Key, false);
            }
            break;
        }
    }

    void RoxLinuxAdapter::setTitle(const char* title)
    {
        m_title = title ? title : "";

        if (!m_display || !m_window)
            return;

        // Legacy (Latin-1) title and the modern UTF-8 title used by current desktops
        XStoreName(m_display, m_window, m_title.c_str());

        Atom netWmName = XInternAtom(m_display, "_NET_WM_NAME", False);
        Atom utf8String = XInternAtom(m_display, "UTF8_STRING", False);
        XChangeProperty(m_display, m_window, netWmName, utf8String, 8, PropModeReplace,
                        (const unsigned char*)m_title.c_str(), (int)m_title.size());
        XFlush(m_display);
    }

    std::string RoxLinuxAdapter::getTitle()
    {
        return m_title;
    }

    void RoxLinuxAdapter::setVirtualKeyboard(::RoxInput::VIRTUAL_KEYBOARD_TYPE type)
    {
        // Desktop Linux has no virtual keyboard concept for applications
        (void)type;
    }

    void RoxLinuxAdapter::setMousePos(int x, int y)
    {
        // Coordinates are relative to the window's client area
        if (!m_display || !m_window)
            return;

        XWarpPointer(m_display, None, m_window, 0, 0, 0, 0, x, y);
        XFlush(m_display);
    }

    void RoxLinuxAdapter::finish(RoxApp& app)
    {
        (void)app;

        // finish() is usually called from inside a callback (e.g. onKeyDown).
        // Stop the loop here; the loop tears everything down safely after the current frame.
        if (m_running)
        {
            m_running = false;
            return;
        }

        destroyWindow();
    }

    void RoxLinuxAdapter::destroyWindow()
    {
        m_running = false;

        if (m_context && m_app)
            m_app->onFree(); // GL context is still current, so the app can release GPU resources

        if (m_display)
        {
            if (m_context)
            {
                s_glx.glxMakeCurrent(m_display, None, nullptr);
                s_glx.glxDestroyContext(m_display, m_context);
            }

            if (m_inputContext)
                XDestroyIC((XIC)m_inputContext);
            if (m_inputMethod)
                XCloseIM((XIM)m_inputMethod);

            if (m_window)
                XDestroyWindow(m_display, m_window);
            if (m_colormap)
                XFreeColormap(m_display, m_colormap);

            XCloseDisplay(m_display);
        }

        m_context = nullptr;
        m_inputContext = nullptr;
        m_inputMethod = nullptr;
        m_window = 0;
        m_colormap = 0;
        m_display = nullptr;
        m_suspended = false;
        memset(m_keyDown, 0, sizeof(m_keyDown));
    }

    // RoxInput key codes are X11 keysyms, so most keys map 1:1.
    // This filters to the keys the engine knows about and folds variants together.
    unsigned int RoxLinuxAdapter::getX11Key(unsigned long keysym)
    {
        if (keysym >= XK_a && keysym <= XK_z)
            return ::RoxInput::KEY_A + (unsigned int)(keysym - XK_a);

        if (keysym >= XK_A && keysym <= XK_Z)
            return ::RoxInput::KEY_A + (unsigned int)(keysym - XK_A);

        if (keysym >= XK_0 && keysym <= XK_9)
            return ::RoxInput::KEY_0 + (unsigned int)(keysym - XK_0);

        if (keysym >= XK_F1 && keysym <= XK_F12)
            return ::RoxInput::KEY_F1 + (unsigned int)(keysym - XK_F1);

        switch (keysym)
        {
        case XK_Shift_L:          return ::RoxInput::KEY_SHIFT;
        case XK_Shift_R:          return ::RoxInput::KEY_SHIFT_R;
        case XK_Control_L:        return ::RoxInput::KEY_CONTROL;
        case XK_Control_R:        return ::RoxInput::KEY_CONTROL_R;
        case XK_Alt_L:            return ::RoxInput::KEY_ALT;
        case XK_Alt_R:            return ::RoxInput::KEY_ALT_R;
        case XK_ISO_Level3_Shift: return ::RoxInput::KEY_ALT_R; // AltGr on many layouts
        case XK_Caps_Lock:        return ::RoxInput::KEY_CAPITAL;

        case XK_Escape:           return ::RoxInput::KEY_ESCAPE;
        case XK_space:            return ::RoxInput::KEY_SPACE;
        case XK_Return:           return ::RoxInput::KEY_RETURN;
        case XK_KP_Enter:         return ::RoxInput::KEY_RETURN;
        case XK_Tab:              return ::RoxInput::KEY_TAB;
        case XK_Pause:            return ::RoxInput::KEY_PAUSE;

        case XK_Page_Up:          return ::RoxInput::KEY_PAGE_UP;
        case XK_Page_Down:        return ::RoxInput::KEY_PAGE_DOWN;
        case XK_End:              return ::RoxInput::KEY_END;
        case XK_Home:             return ::RoxInput::KEY_HOME;
        case XK_Insert:           return ::RoxInput::KEY_INSERT;
        case XK_Delete:           return ::RoxInput::KEY_DELETE;
        case XK_BackSpace:        return ::RoxInput::KEY_BACKSPACE;

        case XK_Up:               return ::RoxInput::KEY_UP;
        case XK_Down:             return ::RoxInput::KEY_DOWN;
        case XK_Left:             return ::RoxInput::KEY_LEFT;
        case XK_Right:            return ::RoxInput::KEY_RIGHT;

        case XK_bracketleft:      return ::RoxInput::KEY_BRACKET_LEFT;
        case XK_bracketright:     return ::RoxInput::KEY_BRACKET_RIGHT;
        case XK_comma:            return ::RoxInput::KEY_COMMA;
        case XK_period:           return ::RoxInput::KEY_PERIOD;
        }

        return 0;
    }
}

#endif
