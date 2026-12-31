#include "RoxMacAdapter.h"

#ifdef ROX_PLATFORM_APPLE

#include "RoxInput/RoxButtonCodes.h"
#include "RoxRender/RoxRender.h"
#include "RoxSystem/RoxSystem.h"

#ifdef ROX_ENABLE_METAL
#include "RoxRender/RoxRenderMetal.h"
#endif

#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <unistd.h>

namespace
{

// Inline macOS virtual keycodes (avoids depending on Carbon framework)
unsigned int mapMacKeyCode(unsigned short keyCode)
{
    switch (keyCode)
    {
    case 0x00: return ::RoxInput::KEY_A;
    case 0x0B: return ::RoxInput::KEY_B;
    case 0x08: return ::RoxInput::KEY_C;
    case 0x02: return ::RoxInput::KEY_D;
    case 0x0E: return ::RoxInput::KEY_E;
    case 0x03: return ::RoxInput::KEY_F;
    case 0x05: return ::RoxInput::KEY_G;
    case 0x04: return ::RoxInput::KEY_H;
    case 0x22: return ::RoxInput::KEY_I;
    case 0x26: return ::RoxInput::KEY_J;
    case 0x28: return ::RoxInput::KEY_K;
    case 0x25: return ::RoxInput::KEY_L;
    case 0x2E: return ::RoxInput::KEY_M;
    case 0x2D: return ::RoxInput::KEY_N;
    case 0x1F: return ::RoxInput::KEY_O;
    case 0x23: return ::RoxInput::KEY_P;
    case 0x0C: return ::RoxInput::KEY_Q;
    case 0x0F: return ::RoxInput::KEY_R;
    case 0x01: return ::RoxInput::KEY_S;
    case 0x11: return ::RoxInput::KEY_T;
    case 0x20: return ::RoxInput::KEY_U;
    case 0x09: return ::RoxInput::KEY_V;
    case 0x0D: return ::RoxInput::KEY_W;
    case 0x07: return ::RoxInput::KEY_X;
    case 0x10: return ::RoxInput::KEY_Y;
    case 0x06: return ::RoxInput::KEY_Z;

    case 0x1D: return ::RoxInput::KEY_0;
    case 0x12: return ::RoxInput::KEY_1;
    case 0x13: return ::RoxInput::KEY_2;
    case 0x14: return ::RoxInput::KEY_3;
    case 0x15: return ::RoxInput::KEY_4;
    case 0x17: return ::RoxInput::KEY_5;
    case 0x16: return ::RoxInput::KEY_6;
    case 0x1A: return ::RoxInput::KEY_7;
    case 0x1C: return ::RoxInput::KEY_8;
    case 0x19: return ::RoxInput::KEY_9;

    case 0x24: return ::RoxInput::KEY_RETURN;
    case 0x4C: return ::RoxInput::KEY_RETURN; // Numpad enter
    case 0x30: return ::RoxInput::KEY_TAB;
    case 0x31: return ::RoxInput::KEY_SPACE;
    case 0x33: return ::RoxInput::KEY_BACKSPACE;
    case 0x35: return ::RoxInput::KEY_ESCAPE;
    case 0x75: return ::RoxInput::KEY_DELETE;
    case 0x73: return ::RoxInput::KEY_HOME;
    case 0x77: return ::RoxInput::KEY_END;
    case 0x74: return ::RoxInput::KEY_PAGE_UP;
    case 0x79: return ::RoxInput::KEY_PAGE_DOWN;
    case 0x7B: return ::RoxInput::KEY_LEFT;
    case 0x7C: return ::RoxInput::KEY_RIGHT;
    case 0x7D: return ::RoxInput::KEY_DOWN;
    case 0x7E: return ::RoxInput::KEY_UP;

    case 0x2B: return ::RoxInput::KEY_COMMA;
    case 0x2F: return ::RoxInput::KEY_PERIOD;
    case 0x21: return ::RoxInput::KEY_BRACKET_LEFT;
    case 0x1E: return ::RoxInput::KEY_BRACKET_RIGHT;

    case 0x7A: return ::RoxInput::KEY_F1;
    case 0x78: return ::RoxInput::KEY_F2;
    case 0x63: return ::RoxInput::KEY_F3;
    case 0x76: return ::RoxInput::KEY_F4;
    case 0x60: return ::RoxInput::KEY_F5;
    case 0x61: return ::RoxInput::KEY_F6;
    case 0x62: return ::RoxInput::KEY_F7;
    case 0x64: return ::RoxInput::KEY_F8;
    case 0x65: return ::RoxInput::KEY_F9;
    case 0x6D: return ::RoxInput::KEY_F10;
    case 0x67: return ::RoxInput::KEY_F11;
    case 0x6F: return ::RoxInput::KEY_F12;

    case 0x38: return ::RoxInput::KEY_SHIFT;
    case 0x3C: return ::RoxInput::KEY_SHIFT_R;
    case 0x3B: return ::RoxInput::KEY_CONTROL;
    case 0x3E: return ::RoxInput::KEY_CONTROL_R;
    case 0x3A: return ::RoxInput::KEY_ALT;
    case 0x3D: return ::RoxInput::KEY_ALT_R;
    case 0x39: return ::RoxInput::KEY_CAPITAL;

    default:   return 0;
    }
}

struct MacAdapterState
{
    RoxApp::RoxApp* app = nullptr;
    NSWindow* window = nil;
    NSView* view = nil;
    CAMetalLayer* metal_layer = nil;

    std::string title = "Rox engine";
    unsigned long time = 0;
    unsigned int width = 0;
    unsigned int height = 0;
    bool running = false;
    bool suspended = false;
    bool key_down[256] = {};
    NSEventModifierFlags prev_modifiers = 0;

    void notifyResize()
    {
        if (!view || !window)
            return;

        const CGFloat scale = window.backingScaleFactor > 0.0 ? window.backingScaleFactor : 1.0;
        const NSSize backing = [view convertSizeToBacking:view.bounds.size];
        const unsigned int w = static_cast<unsigned int>(std::max<CGFloat>(1.0, backing.width));
        const unsigned int h = static_cast<unsigned int>(std::max<CGFloat>(1.0, backing.height));

        if (metal_layer)
        {
            metal_layer.contentsScale = scale;
            metal_layer.drawableSize = CGSizeMake(w, h);
        }

        if (w != width || h != height)
        {
            width = w;
            height = h;
            RoxRender::onResize(w, h);
            RoxRender::setViewport(0, 0, static_cast<int>(w), static_cast<int>(h));
            if (app)
                app->onResize(w, h);
        }
    }

    void sendMousePosition(NSEvent* event)
    {
        if (!app || !view || !window)
            return;

        const NSPoint pt = [view convertPoint:event.locationInWindow fromView:nil];
        const CGFloat scale = window.backingScaleFactor > 0.0 ? window.backingScaleFactor : 1.0;
        const NSSize bounds = view.bounds.size;
        const int x = static_cast<int>(pt.x * scale);
        const int y = static_cast<int>((bounds.height - pt.y) * scale);
        app->onMouseMove(x, y);
    }

    void handleModifierFlags(NSEvent* event)
    {
        if (!app)
            return;

        const NSEventModifierFlags cur = event.modifierFlags;
        struct ModPair { NSEventModifierFlags flag; unsigned int key; };
        const ModPair mods[] = {
            { NSEventModifierFlagShift,    ::RoxInput::KEY_SHIFT },
            { NSEventModifierFlagControl,  ::RoxInput::KEY_CONTROL },
            { NSEventModifierFlagOption,   ::RoxInput::KEY_ALT },
            { NSEventModifierFlagCapsLock, ::RoxInput::KEY_CAPITAL },
        };

        for (const auto& m : mods)
        {
            const bool was_down = (prev_modifiers & m.flag) != 0;
            const bool is_down = (cur & m.flag) != 0;
            if (was_down != is_down)
            {
                if (is_down)
                    app->onKeyDown(m.key, true);
                else
                    app->onKeyUp(m.key, false);
            }
        }
        prev_modifiers = cur;
    }

    void resetKeys()
    {
        std::memset(key_down, 0, sizeof(key_down));
        prev_modifiers = 0;
    }
};

} // namespace

@interface RoxMetalView : NSView
@property (nonatomic, assign) MacAdapterState* adapterState;
@end

@implementation RoxMetalView

- (BOOL)wantsUpdateLayer
{
    return YES;
}

- (CALayer*)makeBackingLayer
{
    CAMetalLayer* layer = [CAMetalLayer layer];
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.displaySyncEnabled = YES;
    return layer;
}

- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (BOOL)isOpaque
{
    return YES;
}

- (void)viewDidChangeBackingProperties
{
    [super viewDidChangeBackingProperties];
    if (_adapterState)
        _adapterState->notifyResize();
}

- (void)setFrameSize:(NSSize)newSize
{
    [super setFrameSize:newSize];
    if (_adapterState)
        _adapterState->notifyResize();
}

- (void)mouseMoved:(NSEvent*)event
{
    if (_adapterState)
        _adapterState->sendMousePosition(event);
}

- (void)mouseDragged:(NSEvent*)event
{
    if (_adapterState)
        _adapterState->sendMousePosition(event);
}

- (void)rightMouseDragged:(NSEvent*)event
{
    if (_adapterState)
        _adapterState->sendMousePosition(event);
}

- (void)otherMouseDragged:(NSEvent*)event
{
    if (_adapterState)
        _adapterState->sendMousePosition(event);
}

- (void)mouseDown:(NSEvent*)event
{
    if (_adapterState && _adapterState->app)
    {
        _adapterState->sendMousePosition(event);
        _adapterState->app->onMouseButton(::RoxInput::MOUSE_LEFT, true);
    }
}

- (void)mouseUp:(NSEvent*)event
{
    if (_adapterState && _adapterState->app)
    {
        _adapterState->sendMousePosition(event);
        _adapterState->app->onMouseButton(::RoxInput::MOUSE_LEFT, false);
    }
}

- (void)rightMouseDown:(NSEvent*)event
{
    if (_adapterState && _adapterState->app)
    {
        _adapterState->sendMousePosition(event);
        _adapterState->app->onMouseButton(::RoxInput::MOUSE_RIGHT, true);
    }
}

- (void)rightMouseUp:(NSEvent*)event
{
    if (_adapterState && _adapterState->app)
    {
        _adapterState->sendMousePosition(event);
        _adapterState->app->onMouseButton(::RoxInput::MOUSE_RIGHT, false);
    }
}

- (void)otherMouseDown:(NSEvent*)event
{
    if (_adapterState && _adapterState->app && event.buttonNumber == 2)
    {
        _adapterState->sendMousePosition(event);
        _adapterState->app->onMouseButton(::RoxInput::MOUSE_MIDDLE, true);
    }
}

- (void)otherMouseUp:(NSEvent*)event
{
    if (_adapterState && _adapterState->app && event.buttonNumber == 2)
    {
        _adapterState->sendMousePosition(event);
        _adapterState->app->onMouseButton(::RoxInput::MOUSE_MIDDLE, false);
    }
}

- (void)scrollWheel:(NSEvent*)event
{
    if (!_adapterState || !_adapterState->app)
        return;

    int dx = 0;
    int dy = 0;
    if (event.hasPreciseScrollingDeltas)
    {
        if (event.scrollingDeltaX > 0.5) dx = 1;
        else if (event.scrollingDeltaX < -0.5) dx = -1;
        if (event.scrollingDeltaY > 0.5) dy = 1;
        else if (event.scrollingDeltaY < -0.5) dy = -1;
    }
    else
    {
        dx = static_cast<int>(event.scrollingDeltaX);
        dy = static_cast<int>(event.scrollingDeltaY);
        if (dx == 0 && event.scrollingDeltaX != 0.0)
            dx = (event.scrollingDeltaX > 0.0) ? 1 : -1;
        if (dy == 0 && event.scrollingDeltaY != 0.0)
            dy = (event.scrollingDeltaY > 0.0) ? 1 : -1;
    }

    if (dx != 0 || dy != 0)
        _adapterState->app->onMouseScroll(dx, dy);
}

- (void)keyDown:(NSEvent*)event
{
    if (!_adapterState || !_adapterState->app)
        return;

    const unsigned short kc = event.keyCode;
    const bool is_repeat = (kc < 256 && _adapterState->key_down[kc]) || event.isARepeat;
    if (kc < 256)
        _adapterState->key_down[kc] = true;

    const unsigned int roxKey = mapMacKeyCode(kc);
    if (roxKey != 0 && !is_repeat)
        _adapterState->app->onKeyDown(roxKey, true);

    NSString* chars = event.characters;
    if (chars && chars.length > 0)
    {
        for (NSUInteger i = 0; i < chars.length; ++i)
        {
            const unichar ch = [chars characterAtIndex:i];
            unsigned int codepoint = ch;
            // Handle UTF-16 surrogate pair
            if (ch >= 0xD800 && ch <= 0xDBFF && i + 1 < chars.length)
            {
                const unichar low = [chars characterAtIndex:i + 1];
                if (low >= 0xDC00 && low <= 0xDFFF)
                {
                    codepoint = 0x10000 + (((unsigned int)(ch - 0xD800) << 10) | (unsigned int)(low - 0xDC00));
                    ++i;
                }
            }
            if (codepoint >= 32 || codepoint == '\r' || codepoint == '\t' || codepoint == '\b')
                _adapterState->app->onCharcode(codepoint, true, is_repeat);
        }
    }
}

- (void)keyUp:(NSEvent*)event
{
    if (!_adapterState || !_adapterState->app)
        return;

    const unsigned short kc = event.keyCode;
    if (kc < 256)
        _adapterState->key_down[kc] = false;

    const unsigned int roxKey = mapMacKeyCode(kc);
    if (roxKey != 0)
        _adapterState->app->onKeyUp(roxKey, false);
}

- (void)flagsChanged:(NSEvent*)event
{
    if (_adapterState)
        _adapterState->handleModifierFlags(event);
}

@end

@interface RoxWindowDelegate : NSObject <NSWindowDelegate, NSApplicationDelegate>
@property (nonatomic, assign) MacAdapterState* adapterState;
@end

@implementation RoxWindowDelegate

- (BOOL)windowShouldClose:(NSWindow*)sender
{
    (void)sender;
    if (_adapterState)
        _adapterState->running = false;
    return NO; // Loop handles orderly GPU drain + onFree + close
}

- (void)windowDidResize:(NSNotification*)notification
{
    (void)notification;
    if (_adapterState)
        _adapterState->notifyResize();
}

- (void)windowDidMiniaturize:(NSNotification*)notification
{
    (void)notification;
    if (_adapterState && !_adapterState->suspended)
    {
        _adapterState->suspended = true;
        if (_adapterState->app)
            _adapterState->app->onSuspend();
    }
}

- (void)windowDidDeminiaturize:(NSNotification*)notification
{
    (void)notification;
    if (_adapterState && _adapterState->suspended)
    {
        _adapterState->suspended = false;
        if (_adapterState->app)
            _adapterState->app->onRestore();
    }
}

- (void)windowDidResignKey:(NSNotification*)notification
{
    (void)notification;
    if (_adapterState)
        _adapterState->resetKeys();
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender
{
    (void)sender;
    if (_adapterState)
    {
        _adapterState->running = false;
        return NSTerminateCancel;
    }
    return NSTerminateNow;
}

@end

namespace
{

void setupAppMenu(const char* title)
{
    NSMenu* mainMenuBar = [[NSMenu alloc] init];
    NSMenuItem* appMenuItem = [[NSMenuItem alloc] init];
    [mainMenuBar addItem:appMenuItem];

    NSMenu* appMenu = [[NSMenu alloc] initWithTitle:[NSString stringWithUTF8String:title ? title : "Rox engine"]];
    NSMenuItem* quitItem = [[NSMenuItem alloc] initWithTitle:@"Quit"
                                                      action:@selector(terminate:)
                                               keyEquivalent:@"q"];
    quitItem.keyEquivalentModifierMask = NSEventModifierFlagCommand;
    [appMenu addItem:quitItem];
    appMenuItem.submenu = appMenu;

    [NSApp setMainMenu:mainMenuBar];
}

struct MacImpl
{
    MacAdapterState state;
    RoxWindowDelegate* delegate = nil;

    bool createWindow(int x, int y, unsigned int w, unsigned int h, int antialiasing, bool fullscreen)
    {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        delegate = [[RoxWindowDelegate alloc] init];
        delegate.adapterState = &state;
        [NSApp setDelegate:delegate];
        setupAppMenu(state.title.c_str());

        NSScreen* screen = [NSScreen mainScreen];
        const NSRect screenFrame = screen ? screen.frame : NSMakeRect(0, 0, 1280, 720);
        if (fullscreen || w == 0 || h == 0)
        {
            if (w == 0) w = static_cast<unsigned int>(screenFrame.size.width);
            if (h == 0) h = static_cast<unsigned int>(screenFrame.size.height);
        }

        const NSRect contentRect = fullscreen
                                       ? screenFrame
                                       : NSMakeRect(x, y, w, h);

        NSWindowStyleMask style = NSWindowStyleMaskTitled |
                                  NSWindowStyleMaskClosable |
                                  NSWindowStyleMaskMiniaturizable |
                                  NSWindowStyleMaskResizable;

        state.window = [[NSWindow alloc] initWithContentRect:contentRect
                                                   styleMask:style
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
        if (!state.window)
        {
            RoxSystem::log() << "RoxMacAdapter: Failed to create NSWindow\n";
            return false;
        }

        state.window.title = [NSString stringWithUTF8String:state.title.c_str()];
        state.window.delegate = delegate;
        state.window.acceptsMouseMovedEvents = YES;
        state.window.opaque = YES;

        RoxMetalView* view = [[RoxMetalView alloc] initWithFrame:NSMakeRect(0, 0, contentRect.size.width, contentRect.size.height)];
        view.adapterState = &state;
        view.wantsLayer = YES;
        view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;

        state.view = view;
        state.metal_layer = static_cast<CAMetalLayer*>(view.layer);
        state.window.contentView = view;
        [state.window makeFirstResponder:view];

        if (!fullscreen)
            [state.window center];

        [state.window makeKeyAndOrderFront:nil];
        if (fullscreen)
        {
            state.window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
            [state.window toggleFullScreen:nil];
        }

        [NSApp finishLaunching];
        [NSApp activateIgnoringOtherApps:YES];

        // Compute initial backing pixel size for Retina / 1x displays
        const CGFloat scale = state.window.backingScaleFactor > 0.0 ? state.window.backingScaleFactor : 1.0;
        const NSSize backing = [view convertSizeToBacking:view.bounds.size];
        state.width = static_cast<unsigned int>(std::max<CGFloat>(1.0, backing.width));
        state.height = static_cast<unsigned int>(std::max<CGFloat>(1.0, backing.height));

        if (state.metal_layer)
        {
            state.metal_layer.contentsScale = scale;
            state.metal_layer.drawableSize = CGSizeMake(state.width, state.height);
        }

#ifdef ROX_ENABLE_METAL
        if (RoxRender::getRenderAPI() == RoxRender::RENDER_API_METAL)
        {
            RoxRender::RoxRenderMetal::get().setMetalLayer(
                (__bridge void*)state.metal_layer, state.width, state.height, antialiasing);
            id<MTLDevice> dev = (__bridge id<MTLDevice>)RoxRender::RoxRenderMetal::get().getMetalDevice();
            if (dev)
            {
                RoxLogger::log() << "Metal Renderer: " << [[dev name] UTF8String]
                                 << (RoxRender::RoxRenderMetal::get().isUnifiedMemory()
                                         ? " (Unified Memory)\n"
                                         : " (Discrete Memory)\n");
            }
        }
#else
        (void)antialiasing;
#endif

        return true;
    }

    void runLoop()
    {
        if (!state.app)
            return;

        RoxApp::RoxApp& app = *state.app;

        RoxRender::onResize(state.width, state.height);
        RoxRender::setViewport(0, 0, static_cast<int>(state.width), static_cast<int>(state.height));
        app.onResize(state.width, state.height);

        state.time = RoxSystem::getTime();

        @autoreleasepool
        {
            if (RoxRender::beginFrame())
            {
                app.onSplash();
                RoxRender::endFrame();
            }
        }

        app.onInit();

        state.time = RoxSystem::getTime();
        state.running = true;

        while (state.running)
        {
            @autoreleasepool
            {
                NSEvent* event = nil;
                while (state.running &&
                       (event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                   untilDate:[NSDate distantPast]
                                                      inMode:NSDefaultRunLoopMode
                                                     dequeue:YES]) != nil)
                {
                    [NSApp sendEvent:event];
                }
                [NSApp updateWindows];

                if (!state.running)
                    break;

                if (state.suspended)
                {
                    usleep(10000);
                    state.time = RoxSystem::getTime();
                    continue;
                }

                const unsigned long now = RoxSystem::getTime();
                const unsigned int dt = static_cast<unsigned int>(now - state.time);
                state.time = now;

                if (RoxRender::beginFrame())
                {
                    app.onFrame(dt);
                    RoxRender::endFrame();
                }
            }
        }

        destroyWindow();
    }

    void destroyWindow()
    {
        state.running = false;

#ifdef ROX_ENABLE_METAL
        if (RoxRender::getRenderAPI() == RoxRender::RENDER_API_METAL)
            RoxRender::RoxRenderMetal::get().waitIdle();
#endif

        if (state.window && state.app)
            state.app->onFree();

#ifdef ROX_ENABLE_METAL
        if (RoxRender::getRenderAPI() == RoxRender::RENDER_API_METAL)
            RoxRender::RoxRenderMetal::get().setMetalLayer(nullptr, 0, 0, 0);
#endif

        if (state.view)
        {
            RoxMetalView* mv = static_cast<RoxMetalView*>(state.view);
            mv.adapterState = nullptr;
            state.view = nil;
        }
        state.metal_layer = nil;

        if (state.window)
        {
            state.window.delegate = nil;
            [state.window close];
            state.window = nil;
        }

        if (delegate)
        {
            delegate.adapterState = nullptr;
            [NSApp setDelegate:nil];
            delegate = nil;
        }

        state.suspended = false;
        state.resetKeys();
    }
};

} // namespace

namespace RoxApp
{

RoxMacAdapter::RoxMacAdapter()
    : m_impl(new MacImpl())
{
}

RoxMacAdapter::~RoxMacAdapter()
{
    if (m_impl)
    {
        MacImpl* impl = static_cast<MacImpl*>(m_impl);
        impl->destroyWindow();
        delete impl;
        m_impl = nullptr;
    }
}

void RoxMacAdapter::startWindowed(int x, int y, unsigned int w, unsigned int h, int antialiasing, RoxApp& app)
{
    RoxLogger::log() << "macOS Window Creation (Cocoa + Metal)\n";
    MacImpl* impl = static_cast<MacImpl*>(m_impl);
    impl->state.app = &app;
    if (!impl->createWindow(x, y, w, h, antialiasing, false))
    {
        impl->destroyWindow();
        return;
    }
    impl->runLoop();
}

void RoxMacAdapter::startFullscreen(unsigned int w, unsigned int h, int antialiasing, RoxApp& app)
{
    RoxLogger::log() << "macOS Window Creation (Cocoa + Metal, fullscreen)\n";
    MacImpl* impl = static_cast<MacImpl*>(m_impl);
    impl->state.app = &app;
    if (!impl->createWindow(0, 0, w, h, antialiasing, true))
    {
        impl->destroyWindow();
        return;
    }
    impl->runLoop();
}

void RoxMacAdapter::setTitle(const char* title)
{
    MacImpl* impl = static_cast<MacImpl*>(m_impl);
    impl->state.title = title ? title : "";
    if (impl->state.window)
        impl->state.window.title = [NSString stringWithUTF8String:impl->state.title.c_str()];
}

std::string RoxMacAdapter::getTitle()
{
    MacImpl* impl = static_cast<MacImpl*>(m_impl);
    return impl->state.title;
}

void RoxMacAdapter::setVirtualKeyboard(::RoxInput::VIRTUAL_KEYBOARD_TYPE type)
{
    (void)type;
}

void RoxMacAdapter::setMousePos(int x, int y)
{
    MacImpl* impl = static_cast<MacImpl*>(m_impl);
    if (!impl->state.window || !impl->state.view)
        return;

    const CGFloat scale = impl->state.window.backingScaleFactor > 0.0
                              ? impl->state.window.backingScaleFactor
                              : 1.0;
    const NSSize bounds = impl->state.view.bounds.size;

    // Convert top-left backing pixels -> AppKit view point -> global screen point -> CG top-left point
    const NSPoint viewPt = NSMakePoint(x / scale, bounds.height - (y / scale));
    const NSPoint winPt = [impl->state.view convertPoint:viewPt toView:nil];
    const NSRect screenRect = [impl->state.window convertRectToScreen:NSMakeRect(winPt.x, winPt.y, 0, 0)];

    NSScreen* primary = [[NSScreen screens] firstObject];
    const CGFloat primaryHeight = primary ? primary.frame.size.height : 0.0;
    const CGPoint cgPt = CGPointMake(screenRect.origin.x, primaryHeight - screenRect.origin.y);

    // Avoid macOS 250ms local event suppression after warping (keeps FPS/TPS aim smooth)
    CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStateCombinedSessionState);
    if (source)
    {
        CGEventSourceSetLocalEventsSuppressionInterval(source, 0.0);
        CFRelease(source);
    }

    CGWarpMouseCursorPosition(cgPt);
}

void RoxMacAdapter::finish(RoxApp& app)
{
    (void)app;
    MacImpl* impl = static_cast<MacImpl*>(m_impl);
    if (impl->state.running)
    {
        impl->state.running = false;
        return;
    }
    impl->destroyWindow();
}

} // namespace RoxApp

#endif
