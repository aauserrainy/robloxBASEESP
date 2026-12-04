#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include "Config.hpp"

namespace RobloxExternal::Menu {
    namespace Detail {
        constexpr int kIdChkTeam = 1001;
        constexpr int kIdChkEval = 1002;
        constexpr int kIdBtnQuit = 1003;

        inline HWND g_Hwnd = nullptr;
        inline HWND g_ChkTeam = nullptr;
        inline HWND g_ChkEval = nullptr;
        inline HWND g_LblStatus = nullptr;
        inline bool g_ClassRegistered = false;
        inline bool g_LastOpenState = false;

        inline LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
            switch (msg) {
            case WM_CREATE: {
                g_LblStatus = CreateWindowExW(
                    0, L"STATIC", L"Roblox External Menu | INSERT = Toggle | END = Exit",
                    WS_CHILD | WS_VISIBLE,
                    14, 12, 410, 20, hwnd, nullptr, nullptr, nullptr
                );

                g_ChkTeam = CreateWindowExW(
                    0, L"BUTTON", L"Team Check",
                    WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                    14, 42, 180, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdChkTeam)), nullptr, nullptr
                );
                SendMessageW(g_ChkTeam, BM_SETCHECK, g_Config.teamCheck ? BST_CHECKED : BST_UNCHECKED, 0);

                g_ChkEval = CreateWindowExW(
                    0, L"BUTTON", L"Enable Snapshot Evaluation",
                    WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                    14, 72, 240, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdChkEval)), nullptr, nullptr
                );
                SendMessageW(g_ChkEval, BM_SETCHECK, g_Config.featureEnabled ? BST_CHECKED : BST_UNCHECKED, 0);

                CreateWindowExW(
                    0, L"BUTTON", L"Exit",
                    WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                    14, 108, 110, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnQuit)), nullptr, nullptr
                );
                return 0;
            }
            case WM_COMMAND: {
                const int id = LOWORD(wParam);
                if (id == kIdChkTeam) {
                    g_Config.teamCheck = (SendMessageW(g_ChkTeam, BM_GETCHECK, 0, 0) == BST_CHECKED);
                }
                else if (id == kIdChkEval) {
                    g_Config.featureEnabled = (SendMessageW(g_ChkEval, BM_GETCHECK, 0, 0) == BST_CHECKED);
                }
                else if (id == kIdBtnQuit) {
                    g_Config.menuOpen = false;
                    g_Running.store(false, std::memory_order_release);
                    ShowWindow(hwnd, SW_HIDE);
                }
                return 0;
            }
            case WM_CLOSE: {
                g_Config.menuOpen = false;
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            case WM_DESTROY: {
                g_Hwnd = nullptr;
                return 0;
            }
            default:
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }
        }
    }

    inline bool Initialize() {
        if (Detail::g_Hwnd) {
            return true;
        }

        HINSTANCE hInst = GetModuleHandleW(nullptr);
        const wchar_t* kClassName = L"RobloxExternalScratchMenuClass";

        if (!Detail::g_ClassRegistered) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = Detail::WndProc;
            wc.hInstance = hInst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
            wc.lpszClassName = kClassName;

            if (!RegisterClassExW(&wc)) {
                return false;
            }
            Detail::g_ClassRegistered = true;
        }

        Detail::g_Hwnd = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
            kClassName,
            L"Roblox External Menu",
            WS_POPUP | WS_CAPTION | WS_SYSMENU,
            120, 120, 440, 185,
            nullptr, nullptr, hInst, nullptr
        );

        if (!Detail::g_Hwnd) {
            return false;
        }

        Detail::g_LastOpenState = g_Config.menuOpen;
        ShowWindow(Detail::g_Hwnd, g_Config.menuOpen ? SW_SHOW : SW_HIDE);
        UpdateWindow(Detail::g_Hwnd);
        return true;
    }

    inline void Update() {
        if (!Detail::g_Hwnd) {
            return;
        }

        if (g_Config.menuOpen != Detail::g_LastOpenState) {
            Detail::g_LastOpenState = g_Config.menuOpen;
            ShowWindow(Detail::g_Hwnd, g_Config.menuOpen ? SW_SHOW : SW_HIDE);
        }

        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    inline void Shutdown() {
        if (Detail::g_Hwnd) {
            DestroyWindow(Detail::g_Hwnd);
            Detail::g_Hwnd = nullptr;
        }
    }
}