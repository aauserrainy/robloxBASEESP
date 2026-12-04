#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <atomic>
#include <cstdint>

namespace RobloxExternal {
    struct Config {
        bool menuOpen = true;
        bool teamCheck = true;
        bool featureEnabled = true;
        int menuKey = VK_INSERT;
        int unloadKey = VK_END;
    };

    struct TargetContext {
        DWORD pid = 0;
        HANDLE processHandle = nullptr;
        uintptr_t baseAddress = 0;
        uintptr_t fakeDataModel = 0;
        uintptr_t dataModel = 0;
        uintptr_t playersService = 0;
        uintptr_t workspaceService = 0;
        uintptr_t cameraInstance = 0;
        uintptr_t visualEngine = 0;
    };

    inline Config g_Config{};
    inline std::atomic<bool> g_Running{ true };
}