#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <string>
#include <cwctype>

namespace RobloxExternal::Memory {
    inline constexpr uintptr_t kMinUserAddr = 0x10000ULL;
    inline constexpr uintptr_t kMaxUserAddr = 0x7FFFFFFFFFFFULL;

    inline bool IsAligned(uintptr_t addr, size_t alignment = alignof(uintptr_t)) {
        if (addr < kMinUserAddr || addr > kMaxUserAddr) {
            return false;
        }
        return (alignment <= 1) || ((addr % alignment) == 0);
    }

    inline bool IsReadableAddress(uintptr_t addr, size_t size, size_t alignment = 1) {
        if (size == 0 || !IsAligned(addr, alignment)) {
            return false;
        }
        if (addr > kMaxUserAddr || size > (kMaxUserAddr - addr + 1)) {
            return false;
        }
        return true;
    }

    inline HANDLE OpenTargetProcess(DWORD pid) {
        constexpr DWORD kAccess = PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION;
        return OpenProcess(kAccess, FALSE, pid);
    }

    inline DWORD FindProcessIdByName(const wchar_t* exeName) {
        if (!exeName) {
            return 0;
        }

        std::wstring needle(exeName);
        for (wchar_t& ch : needle) {
            ch = static_cast<wchar_t>(std::towlower(ch));
        }

        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) {
            return 0;
        }

        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        DWORD foundPid = 0;

        if (Process32FirstW(snap, &pe)) {
            do {
                std::wstring current(pe.szExeFile);
                for (wchar_t& ch : current) {
                    ch = static_cast<wchar_t>(std::towlower(ch));
                }
                if (current == needle) {
                    foundPid = pe.th32ProcessID;
                    break;
                }
            } while (Process32NextW(snap, &pe));
        }

        CloseHandle(snap);
        return foundPid;
    }

    inline uintptr_t GetRemoteModuleBase(DWORD pid, const wchar_t* moduleName) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snap == INVALID_HANDLE_VALUE) {
            return 0;
        }

        MODULEENTRY32W me{};
        me.dwSize = sizeof(me);
        uintptr_t base = 0;

        if (Module32FirstW(snap, &me)) {
            if (!moduleName) {
                base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
            }
            else {
                std::wstring needle(moduleName);
                for (wchar_t& ch : needle) {
                    ch = static_cast<wchar_t>(std::towlower(ch));
                }
                do {
                    std::wstring current(me.szModule);
                    for (wchar_t& ch : current) {
                        ch = static_cast<wchar_t>(std::towlower(ch));
                    }
                    if (current == needle) {
                        base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                        break;
                    }
                } while (Module32NextW(snap, &me));
            }
        }

        CloseHandle(snap);
        return base;
    }

    template <typename T>
    inline bool Read(HANDLE hProc, uintptr_t address, T& outValue) {
        if (!hProc || !IsReadableAddress(address, sizeof(T), alignof(T))) {
            return false;
        }
        SIZE_T bytesRead = 0;
        const BOOL ok = ReadProcessMemory(
            hProc,
            reinterpret_cast<LPCVOID>(address),
            &outValue,
            sizeof(T),
            &bytesRead
        );
        return ok != FALSE && bytesRead == sizeof(T);
    }

    template <typename T>
    inline T ReadOr(HANDLE hProc, uintptr_t address, const T& fallback) {
        T value{};
        return Read<T>(hProc, address, value) ? value : fallback;
    }

    inline uintptr_t ReadPtr(HANDLE hProc, uintptr_t address) {
        uintptr_t ptr = 0;
        return Read<uintptr_t>(hProc, address, ptr) ? ptr : 0;
    }
}