#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <iostream>
#include <thread>
#include <chrono>
#include <vector>
#include <string>
#include <cstdlib>
#include <cmath>
#include <algorithm>

#include "Config.hpp"
#include "Memory.hpp"
#include "Offsets.hpp"
#include "DataModel.hpp"
#include "WorldToScreen.hpp"
#include "PlayerReader.hpp"
#include "Menu.hpp"
#include "Overlay.hpp"

namespace {
    uintptr_t RawReadPtr(HANDLE hProc, uintptr_t addr) {
        uintptr_t val = 0;
        SIZE_T bytesRead = 0;
        if (!hProc || addr == 0) {
            return 0;
        }
        if (!ReadProcessMemory(hProc, reinterpret_cast<LPCVOID>(addr), &val, sizeof(val), &bytesRead) || bytesRead != sizeof(val)) {
            return 0;
        }
        return val;
    }

    bool IsFiniteVec2(const RobloxExternal::WorldToScreen::Vec2& v) {
        return std::isfinite(v.x) && std::isfinite(v.y);
    }

    uintptr_t ScanInstanceByClass(HANDLE hProc, const char* targetClass) {
        if (!hProc || !targetClass) {
            return 0;
        }

        constexpr uintptr_t kMinAddr = 0x10000ULL;
        constexpr uintptr_t kMaxAddr = 0x7FFFFFFFFFFFULL;
        uintptr_t addr = kMinAddr;
        MEMORY_BASIC_INFORMATION mbi{};

        while (addr < kMaxAddr && VirtualQueryEx(hProc, reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == sizeof(mbi)) {
            const uintptr_t regBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
            const SIZE_T regSize = mbi.RegionSize;
            const bool readable = (mbi.State == MEM_COMMIT) &&
                !(mbi.Protect & PAGE_NOACCESS) &&
                !(mbi.Protect & PAGE_GUARD) &&
                (mbi.Type == MEM_PRIVATE || mbi.Type == MEM_MAPPED);

            if (readable && regSize >= 0x1000 && regSize <= 0x4000000) {
                std::vector<uint8_t> buf(regSize);
                SIZE_T br = 0;
                if (ReadProcessMemory(hProc, reinterpret_cast<LPCVOID>(regBase), buf.data(), regSize, &br) && br >= sizeof(uintptr_t)) {
                    for (size_t off = 0; off + sizeof(uintptr_t) <= br; off += sizeof(uintptr_t)) {
                        const uintptr_t cand = *reinterpret_cast<const uintptr_t*>(buf.data() + off);
                        if (!RobloxExternal::Memory::IsAligned(cand) || cand < kMinAddr || cand > kMaxAddr) {
                            continue;
                        }

                        const uintptr_t cd = RawReadPtr(hProc, cand + RobloxExternal::Offsets::kInstanceClassDesc);
                        if (!RobloxExternal::Memory::IsAligned(cd) || cd < kMinAddr || cd > kMaxAddr) {
                            continue;
                        }

                        const uintptr_t nameAddr = RawReadPtr(hProc, cd + RobloxExternal::Offsets::kClassDescName);
                        if (!RobloxExternal::Memory::IsAligned(nameAddr) || nameAddr < kMinAddr || nameAddr > kMaxAddr) {
                            continue;
                        }

                        char nameBuf[33]{};
                        SIZE_T nbr = 0;
                        if (ReadProcessMemory(hProc, reinterpret_cast<LPCVOID>(nameAddr), nameBuf, 32, &nbr) && nbr >= 2) {
                            size_t n = 0;
                            while (n < nbr && nameBuf[n] >= 0x20 && nameBuf[n] <= 0x7E) {
                                ++n;
                            }
                            if (n > 0 && std::string(nameBuf, n) == targetClass) {
                                return cand;
                            }
                        }
                    }
                }
            }

            addr = regBase + regSize;
            if (addr < regBase) {
                break;
            }
        }

        return 0;
    }

    void RefreshContext(RobloxExternal::TargetContext& ctx) {
        if (!ctx.processHandle || ctx.baseAddress == 0) {
            return;
        }

        const uintptr_t rawFake = RawReadPtr(ctx.processHandle, ctx.baseAddress + RobloxExternal::Offsets::kFakeDataModel);
        const uintptr_t rawDmDirect = (rawFake != 0)
            ? RawReadPtr(ctx.processHandle, rawFake + RobloxExternal::Offsets::kFakeDataModelToDataModel)
            : 0;
        const uintptr_t rawDmWithBase = (rawFake != 0)
            ? RawReadPtr(ctx.processHandle, ctx.baseAddress + rawFake + RobloxExternal::Offsets::kFakeDataModelToDataModel)
            : 0;
        const uintptr_t rawVisEng = RawReadPtr(ctx.processHandle, ctx.baseAddress + RobloxExternal::Offsets::kVisualEnginePointer);

        if (RobloxExternal::Memory::IsAligned(rawFake)) {
            ctx.fakeDataModel = rawFake;
        }

        uintptr_t resolvedDm = RobloxExternal::DataModel::ResolveDataModel(ctx.processHandle, rawFake);
        if (resolvedDm == 0 && RobloxExternal::Memory::IsAligned(rawDmDirect)) {
            resolvedDm = rawDmDirect;
        }
        if (resolvedDm == 0 && RobloxExternal::Memory::IsAligned(rawDmWithBase)) {
            resolvedDm = rawDmWithBase;
        }
        if (RobloxExternal::Memory::IsAligned(resolvedDm)) {
            ctx.dataModel = resolvedDm;
        }

        if (RobloxExternal::Memory::IsAligned(rawVisEng)) {
            ctx.visualEngine = rawVisEng;
        }

        std::wcout << L"[DBG] rawFake=0x" << std::hex << rawFake
            << L" | dmDirect=0x" << rawDmDirect
            << L" | dmBase=0x" << rawDmWithBase
            << L" | resolvedDM=0x" << resolvedDm
            << L" | visEng=0x" << rawVisEng << std::dec << L"\n";

        if (ctx.dataModel != 0) {
            uintptr_t plr = RobloxExternal::DataModel::FindFirstChildByClass(
                ctx.processHandle, ctx.dataModel, "Players"
            );
            uintptr_t ws = RobloxExternal::DataModel::FindFirstChildByClass(
                ctx.processHandle, ctx.dataModel, "Workspace"
            );

            if (plr == 0 && ctx.playersService == 0) {
                plr = ScanInstanceByClass(ctx.processHandle, "Players");
            }
            if (ws == 0 && ctx.workspaceService == 0) {
                ws = ScanInstanceByClass(ctx.processHandle, "Workspace");
            }

            if (RobloxExternal::Memory::IsAligned(plr)) {
                ctx.playersService = plr;
            }
            if (RobloxExternal::Memory::IsAligned(ws)) {
                ctx.workspaceService = ws;
            }

            if (ctx.workspaceService != 0) {
                const uintptr_t camSlot = RawReadPtr(ctx.processHandle, ctx.workspaceService + RobloxExternal::Offsets::kWorkspaceCurrentCamera);
                uintptr_t cam = RobloxExternal::Memory::IsAligned(camSlot)
                    ? camSlot
                    : RobloxExternal::DataModel::FindFirstChildByClass(ctx.processHandle, ctx.workspaceService, "Camera");
                if (RobloxExternal::Memory::IsAligned(cam)) {
                    ctx.cameraInstance = cam;
                }
            }
        }
    }
}

int wmain(int argc, wchar_t* argv[]) {
    DWORD targetPid = 0;

    if (argc >= 2) {
        targetPid = static_cast<DWORD>(std::wcstoul(argv[1], nullptr, 10));
    }
    else {
        targetPid = RobloxExternal::Memory::FindProcessIdByName(L"RobloxPlayerBeta.exe");
    }

    if (targetPid == 0) {
        std::wcerr << L"[!] Could not find RobloxPlayerBeta.exe (or invalid PID).\n";
        return 1;
    }

    RobloxExternal::TargetContext ctx{};
    ctx.pid = targetPid;
    ctx.processHandle = RobloxExternal::Memory::OpenTargetProcess(targetPid);
    if (!ctx.processHandle) {
        std::wcerr << L"[!] OpenProcess failed (error " << GetLastError() << L")\n";
        return 1;
    }

    ctx.baseAddress = RobloxExternal::Memory::GetRemoteModuleBase(targetPid, L"RobloxPlayerBeta.exe");
    if (ctx.baseAddress == 0) {
        ctx.baseAddress = RobloxExternal::Memory::GetRemoteModuleBase(targetPid, nullptr);
    }

    std::wcout << L"[+] Attached to PID " << ctx.pid
        << L" | Base: 0x" << std::hex << ctx.baseAddress << std::dec << L"\n";

    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);

    if (!RobloxExternal::Menu::Initialize()) {
        std::wcerr << L"[!] Failed to initialize Win32 menu.\n";
        CloseHandle(ctx.processHandle);
        return 1;
    }

    if (!RobloxExternal::Overlay::Initialize(screenW, screenH)) {
        std::wcerr << L"[!] Failed to initialize GDI overlay.\n";
        RobloxExternal::Menu::Shutdown();
        CloseHandle(ctx.processHandle);
        return 1;
    }

    bool prevMenuKey = false;
    int refreshTick = 0;
    int zOrderTick = 0;
    int logTick = 0;

    while (RobloxExternal::g_Running.load(std::memory_order_acquire)) {
        if ((GetAsyncKeyState(RobloxExternal::g_Config.unloadKey) & 0x8000) != 0) {
            RobloxExternal::g_Running.store(false, std::memory_order_release);
            break;
        }

        const bool menuDown = (GetAsyncKeyState(RobloxExternal::g_Config.menuKey) & 0x8000) != 0;
        if (menuDown && !prevMenuKey) {
            RobloxExternal::g_Config.menuOpen = !RobloxExternal::g_Config.menuOpen;
        }
        prevMenuKey = menuDown;

        RobloxExternal::Menu::Update();

        if (refreshTick <= 0) {
            RefreshContext(ctx);
            refreshTick = 240;
        }
        else {
            --refreshTick;
        }

        if (zOrderTick <= 0) {
            if (RobloxExternal::Overlay::Detail::g_OverlayHwnd && IsWindow(RobloxExternal::Overlay::Detail::g_OverlayHwnd)) {
                SetWindowPos(
                    RobloxExternal::Overlay::Detail::g_OverlayHwnd,
                    HWND_TOPMOST,
                    0, 0, screenW, screenH,
                    SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW
                );
            }
            zOrderTick = 30;
        }
        else {
            --zOrderTick;
        }

        std::vector<RobloxExternal::Overlay::BoxDrawItem> drawItems;
        size_t playerCount = 0;

        if (RobloxExternal::g_Config.featureEnabled && ctx.playersService != 0 && ctx.cameraInstance != 0) {
            RobloxExternal::WorldToScreen::CameraData camData{};
            bool hasCamInfo = RobloxExternal::WorldToScreen::ReadCameraData(
                ctx.processHandle, ctx.cameraInstance, camData
            );
            if (!hasCamInfo) {
                hasCamInfo = RobloxExternal::WorldToScreen::ReadCameraInfo(
                    ctx.processHandle, ctx.cameraInstance, camData.pos, camData.viewport
                );
                if (hasCamInfo) {
                    camData.valid = true;
                }
            }

            const auto players = RobloxExternal::PlayerReader::CollectPlayers(
                ctx.processHandle, ctx.playersService, RobloxExternal::g_Config.teamCheck, ctx.workspaceService
            );
            playerCount = players.size();

            if (logTick <= 0) {
                std::wcout << L"[ESP_DBG] hasCamInfo=" << (hasCamInfo ? 1 : 0)
                    << L" cam=0x" << std::hex << ctx.cameraInstance << std::dec
                    << L" camPos=(" << camData.pos.x << L", " << camData.pos.y << L", " << camData.pos.z << L")"
                    << L" vp=(" << camData.viewport.x << L", " << camData.viewport.y << L")"
                    << L" collected=" << players.size() << L"\n";
                for (size_t i = 0; i < players.size(); ++i) {
                    const auto& p = players[i];
                    std::wcout << L"  [P" << i << L"] local=" << (p.isLocal ? 1 : 0)
                        << L" alive=" << (p.alive ? 1 : 0)
                        << L" hasRoot=" << (p.hasRoot ? 1 : 0)
                        << L" hasHead=" << (p.hasHead ? 1 : 0)
                        << L" hp=" << p.health << L"/" << p.maxHealth
                        << L" pos=(" << p.rootPos.x << L", " << p.rootPos.y << L", " << p.rootPos.z << L")\n";
                }
            }

            if (hasCamInfo && !players.empty()) {
                HWND robloxHwnd = FindWindowW(nullptr, L"Roblox");
                int originX = 0;
                int originY = 0;
                int clientW = screenW;
                int clientH = screenH;

                if (robloxHwnd && IsWindow(robloxHwnd)) {
                    RECT rcClient{};
                    if (GetClientRect(robloxHwnd, &rcClient) && (rcClient.right - rcClient.left) > 10 && (rcClient.bottom - rcClient.top) > 10) {
                        POINT ptTopLeft{ rcClient.left, rcClient.top };
                        ClientToScreen(robloxHwnd, &ptTopLeft);
                        originX = ptTopLeft.x;
                        originY = ptTopLeft.y;
                        clientW = rcClient.right - rcClient.left;
                        clientH = rcClient.bottom - rcClient.top;
                    }
                }

                const int projW = (camData.viewport.x > 10.0f) ? static_cast<int>(std::lround(camData.viewport.x)) : clientW;
                const int projH = (camData.viewport.y > 10.0f) ? static_cast<int>(std::lround(camData.viewport.y)) : clientH;

                const float scaleX = static_cast<float>(clientW) / static_cast<float>(std::max(1, projW));
                const float scaleY = static_cast<float>(clientH) / static_cast<float>(std::max(1, projH));
                constexpr float kBiasX = 0.1f;

                for (const auto& p : players) {
                    if (p.isLocal || !p.alive || !p.hasRoot) {
                        continue;
                    }
                    if (RobloxExternal::g_Config.teamCheck && p.isTeammate) {
                        continue;
                    }

                    const RobloxExternal::WorldToScreen::Vec3 footWorld{
                        p.rootPos.x,
                        p.rootPos.y - 2.8f,
                        p.rootPos.z
                    };

                    RobloxExternal::WorldToScreen::Vec3 headWorld = p.hasHead
                        ? p.headPos
                        : RobloxExternal::WorldToScreen::Vec3{ p.rootPos.x, p.rootPos.y + 2.2f, p.rootPos.z };
                    headWorld.y += 0.7f;

                    RobloxExternal::WorldToScreen::Vec2 footScreen{};
                    RobloxExternal::WorldToScreen::Vec2 headScreen{};

                    const bool okFoot = RobloxExternal::WorldToScreen::ProjectFromCamera(
                        camData, footWorld, projW, projH, footScreen
                    ) && IsFiniteVec2(footScreen);
                    const bool okHead = RobloxExternal::WorldToScreen::ProjectFromCamera(
                        camData, headWorld, projW, projH, headScreen
                    ) && IsFiniteVec2(headScreen);

                    if (!okFoot && !okHead) {
                        continue;
                    }

                    const float mappedFootX = static_cast<float>(originX) + (footScreen.x * scaleX) + kBiasX;
                    const float mappedFootY = static_cast<float>(originY) + (footScreen.y * scaleY);
                    const float mappedHeadX = static_cast<float>(originX) + (headScreen.x * scaleX) + kBiasX;
                    const float mappedHeadY = static_cast<float>(originY) + (headScreen.y * scaleY);

                    float boxTop = mappedHeadY;
                    float boxBottom = mappedFootY;
                    float centerX = okHead ? mappedHeadX : mappedFootX;

                    if (okFoot && okHead) {
                        boxTop = std::min(mappedHeadY, mappedFootY);
                        boxBottom = std::max(mappedHeadY, mappedFootY);
                        centerX = (mappedHeadX + mappedFootX) * 0.5f;
                    }
                    else if (okFoot) {
                        boxBottom = mappedFootY;
                        boxTop = boxBottom - 60.0f;
                        centerX = mappedFootX;
                    }
                    else {
                        boxTop = mappedHeadY;
                        boxBottom = boxTop + 60.0f;
                        centerX = mappedHeadX;
                    }

                    const float boxH = std::max(14.0f, boxBottom - boxTop);
                    const float boxW = std::max(10.0f, boxH * 0.55f);

                    RobloxExternal::Overlay::BoxDrawItem item{};
                    item.left = centerX - (boxW * 0.5f);
                    item.right = centerX + (boxW * 0.5f);
                    item.top = boxTop;
                    item.bottom = boxBottom;
                    item.healthPct = (p.maxHealth > 0.0f)
                        ? std::clamp(p.health / p.maxHealth, 0.0f, 1.0f)
                        : 1.0f;
                    item.label = p.name.empty() ? "Player" : p.name;
                    item.isTeammate = p.isTeammate;
                    drawItems.push_back(std::move(item));
                }
            }
        }

        RobloxExternal::Overlay::Render(drawItems, screenW, screenH);

        if (logTick <= 0) {
            std::wcout << L"[*] FakeDM=0x" << std::hex << ctx.fakeDataModel
                << L" | DM=0x" << ctx.dataModel
                << L" | VisEng=0x" << ctx.visualEngine
                << L" | PlayersPtr=0x" << ctx.playersService
                << L" | Cam=0x" << ctx.cameraInstance
                << std::dec
                << L" | Players=" << playerCount
                << L" | Boxes=" << drawItems.size() << L"\n";
            logTick = 120;
        }
        else {
            --logTick;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }

    RobloxExternal::Overlay::Shutdown();
    RobloxExternal::Menu::Shutdown();
    if (ctx.processHandle) {
        CloseHandle(ctx.processHandle);
    }

    std::wcout << L"[*] Exited cleanly.\n";
    return 0;
}