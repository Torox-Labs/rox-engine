#pragma once

#include "IRoxPlatformAdapter.h"
#include "RoxApp.h"
#include "RoxSystem/RoxPlatform.h"

#include <string>

#ifdef ROX_PLATFORM_APPLE

namespace RoxApp
{
    class RoxMacAdapter : public IRoxPlatformAdapter
    {
    public:
        RoxMacAdapter();
        ~RoxMacAdapter() override;

        void startWindowed(int x, int y, unsigned int w, unsigned int h, int antialiasing, RoxApp& app) override;
        void startFullscreen(unsigned int w, unsigned int h, int antialiasing, RoxApp& app) override;
        void setTitle(const char* title) override;
        std::string getTitle() override;
        void setVirtualKeyboard(::RoxInput::VIRTUAL_KEYBOARD_TYPE type) override;
        void setMousePos(int x, int y) override;
        void finish(RoxApp& app) override;

    private:
        void* m_impl = nullptr;
    };
} // namespace RoxApp

#endif
