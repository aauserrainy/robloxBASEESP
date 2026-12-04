#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "Config.hpp"

namespace RobloxExternal::Overlay {
    struct BoxDrawItem {
        float left = 0.0f;
        float top = 0.0f;
        float right = 0.0f;
        float bottom = 0.0f;
        float healthPct = 1.0f;
        bool isTeammate = false;
        std::string label;
    };

    namespace Detail {
        inline constexpr const wchar_t* kOverlayClassName = L"RobloxExternalOverlayWndClass";

        inline HWND g_OverlayHwnd = nullptr;
        inline HDC g_MemDc = nullptr;
        inline HBITMAP g_DibBitmap = nullptr;
        inline HBITMAP g_OldBitmap = nullptr;
        inline void* g_DibBits = nullptr;
        inline int g_SurfaceW = 0;
        inline int g_SurfaceH = 0;

        inline void DestroySurface() {
            if (g_MemDc) {
                if (g_OldBitmap) {
                    SelectObject(g_MemDc, g_OldBitmap);
                    g_OldBitmap = nullptr;
                }
                DeleteDC(g_MemDc);
                g_MemDc = nullptr;
            }
            if (g_DibBitmap) {
                DeleteObject(g_DibBitmap);
                g_DibBitmap = nullptr;
            }
            g_DibBits = nullptr;
            g_SurfaceW = 0;
            g_SurfaceH = 0;
        }

        inline bool EnsureSurface(int w, int h) {
            if (w <= 0 || h <= 0) {
                return false;
            }
            if (g_MemDc && g_DibBitmap && g_SurfaceW == w && g_SurfaceH == h) {
                return true;
            }

            DestroySurface();

            HDC screenDc = GetDC(nullptr);
            if (!screenDc) {
                return false;
            }

            g_MemDc = CreateCompatibleDC(screenDc);
            if (!g_MemDc) {
                ReleaseDC(nullptr, screenDc);
                return false;
            }

            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            g_DibBitmap = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &g_DibBits, nullptr, 0);
            ReleaseDC(nullptr, screenDc);

            if (!g_DibBitmap || !g_DibBits) {
                DestroySurface();
                return false;
            }

            g_OldBitmap = static_cast<HBITMAP>(SelectObject(g_MemDc, g_DibBitmap));
            g_SurfaceW = w;
            g_SurfaceH = h;
            return true;
        }

        inline void ClearSurface() {
            if (g_DibBits && g_SurfaceW > 0 && g_SurfaceH > 0) {
                std::memset(g_DibBits, 0, static_cast<size_t>(g_SurfaceW) * static_cast<size_t>(g_SurfaceH) * 4ULL);
            }
        }

        inline COLORREF ToColorRef(BYTE r, BYTE g, BYTE b) {
            return RGB(r, g, b);
        }

        inline void DrawRectOutline(HDC dc, int left, int top, int right, int bottom, COLORREF color, int thickness) {
            if (right <= left || bottom <= top || thickness <= 0) {
                return;
            }
            HBRUSH brush = CreateSolidBrush(color);
            if (!brush) {
                return;
            }

            RECT topBar{ left, top, right, std::min(bottom, top + thickness) };
            RECT botBar{ left, std::max(top, bottom - thickness), right, bottom };
            RECT leftBar{ left, top, std::min(right, left + thickness), bottom };
            RECT rightBar{ std::max(left, right - thickness), top, right, bottom };

            FillRect(dc, &topBar, brush);
            FillRect(dc, &botBar, brush);
            FillRect(dc, &leftBar, brush);
            FillRect(dc, &rightBar, brush);

            DeleteObject(brush);
        }

        inline void DrawFilledRect(HDC dc, int left, int top, int right, int bottom, COLORREF color) {
            if (right <= left || bottom <= top) {
                return;
            }
            HBRUSH brush = CreateSolidBrush(color);
            if (!brush) {
                return;
            }
            RECT rc{ left, top, right, bottom };
            FillRect(dc, &rc, brush);
            DeleteObject(brush);
        }

        inline LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
            switch (msg) {
            case WM_NCHITTEST:
                return HTTRANSPARENT;
            case WM_ERASEBKGND:
                return 1;
            case WM_WINDOWPOSCHANGING: {
                auto* wp = reinterpret_cast<WINDOWPOS*>(lParam);
                if (wp) {
                    wp->hwndInsertAfter = HWND_TOPMOST;
                    wp->flags &= ~SWP_HIDEWINDOW;
                    wp->flags |= SWP_NOACTIVATE | SWP_SHOWWINDOW;
                }
                return 0;
            }
            case WM_DESTROY:
                g_OverlayHwnd = nullptr;
                return 0;
            default:
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }
        }

        inline void Present(int x, int y, int w, int h) {
            if (!g_OverlayHwnd || !g_MemDc || !g_DibBitmap) {
                return;
            }

            // Ensure top-most z-order and visibility even when the console window is minimized
            SetWindowPos(
                g_OverlayHwnd,
                HWND_TOPMOST,
                x, y, w, h,
                SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW
            );

            POINT ptDst{ x, y };
            SIZE szDst{ w, h };
            POINT ptSrc{ 0, 0 };
            BLENDFUNCTION blend{};
            blend.BlendOp = AC_SRC_OVER;
            blend.BlendFlags = 0;
            blend.SourceConstantAlpha = 255;
            blend.AlphaFormat = AC_SRC_ALPHA;

            UpdateLayeredWindow(g_OverlayHwnd, nullptr, &ptDst, &szDst, g_MemDc, &ptSrc, 0, &blend, ULW_ALPHA);
        }
    }

    inline bool Initialize(int width, int height) {
        if (Detail::g_OverlayHwnd) {
            return true;
        }

        const int w = (width > 0) ? width : GetSystemMetrics(SM_CXSCREEN);
        const int h = (height > 0) ? height : GetSystemMetrics(SM_CYSCREEN);

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.lpfnWndProc = Detail::OverlayWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = Detail::kOverlayClassName;
        RegisterClassExW(&wc);

        const DWORD exStyle = WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        Detail::g_OverlayHwnd = CreateWindowExW(
            exStyle,
            Detail::kOverlayClassName,
            L"RobloxExternalOverlay",
            WS_POPUP,
            0, 0, w, h,
            nullptr,
            nullptr,
            wc.hInstance,
            nullptr
        );

        if (!Detail::g_OverlayHwnd) {
            return false;
        }

        if (!Detail::EnsureSurface(w, h)) {
            DestroyWindow(Detail::g_OverlayHwnd);
            Detail::g_OverlayHwnd = nullptr;
            return false;
        }

        ShowWindow(Detail::g_OverlayHwnd, SW_SHOWNOACTIVATE);
        SetWindowPos(
            Detail::g_OverlayHwnd,
            HWND_TOPMOST,
            0, 0, w, h,
            SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW
        );
        Detail::ClearSurface();
        Detail::Present(0, 0, w, h);
        return true;
    }

    inline void Render(const std::vector<BoxDrawItem>& items, int screenW, int screenH) {
        if (!Detail::g_OverlayHwnd) {
            return;
        }

        const int w = (screenW > 0) ? screenW : GetSystemMetrics(SM_CXSCREEN);
        const int h = (screenH > 0) ? screenH : GetSystemMetrics(SM_CYSCREEN);

        if (!Detail::EnsureSurface(w, h)) {
            return;
        }

        Detail::ClearSurface();

        if (g_Config.featureEnabled) {
            SetBkMode(Detail::g_MemDc, TRANSPARENT);

            for (const auto& item : items) {
                const int left = static_cast<int>(std::floor(item.left));
                const int top = static_cast<int>(std::floor(item.top));
                const int right = static_cast<int>(std::ceil(item.right));
                const int bottom = static_cast<int>(std::ceil(item.bottom));

                if (right <= left || bottom <= top) {
                    continue;
                }
                if (right < 0 || left > w || bottom < 0 || top > h) {
                    continue;
                }

                const COLORREF boxColor = item.isTeammate
                    ? Detail::ToColorRef(64, 180, 255)
                    : Detail::ToColorRef(255, 72, 72);

                Detail::DrawRectOutline(Detail::g_MemDc, left, top, right, bottom, Detail::ToColorRef(0, 0, 0), 3);
                Detail::DrawRectOutline(Detail::g_MemDc, left, top, right, bottom, boxColor, 1);

                const float hpPct = std::clamp(item.healthPct, 0.0f, 1.0f);
                const int barW = 4;
                const int barLeft = left - 6;
                const int barRight = barLeft + barW;
                const int boxH = bottom - top;
                const int fillH = static_cast<int>(std::round(static_cast<float>(boxH) * hpPct));
                const int fillTop = bottom - std::clamp(fillH, 0, boxH);

                Detail::DrawFilledRect(Detail::g_MemDc, barLeft - 1, top - 1, barRight + 1, bottom + 1, Detail::ToColorRef(0, 0, 0));
                const COLORREF hpColor = Detail::ToColorRef(
                    static_cast<BYTE>((1.0f - hpPct) * 255.0f),
                    static_cast<BYTE>(hpPct * 255.0f),
                    40
                );
                Detail::DrawFilledRect(Detail::g_MemDc, barLeft, fillTop, barRight, bottom, hpColor);

                if (!item.label.empty()) {
                    std::wstring wLabel(item.label.begin(), item.label.end());
                    SetTextColor(Detail::g_MemDc, Detail::ToColorRef(255, 255, 255));
                    TextOutW(Detail::g_MemDc, left, std::max(0, top - 16), wLabel.c_str(), static_cast<int>(wLabel.size()));
                }
            }

            uint32_t* pixels = static_cast<uint32_t*>(Detail::g_DibBits);
            if (pixels) {
                const size_t totalPixels = static_cast<size_t>(w) * static_cast<size_t>(h);
                for (size_t i = 0; i < totalPixels; ++i) {
                    const uint32_t px = pixels[i];
                    if ((px & 0x00FFFFFFu) != 0u) {
                        pixels[i] = px | 0xFF000000u;
                    }
                }
            }
        }

        Detail::Present(0, 0, w, h);
    }

    inline void Shutdown() {
        Detail::DestroySurface();
        if (Detail::g_OverlayHwnd) {
            DestroyWindow(Detail::g_OverlayHwnd);
            Detail::g_OverlayHwnd = nullptr;
        }
        UnregisterClassW(Detail::kOverlayClassName, GetModuleHandleW(nullptr));
    }
}