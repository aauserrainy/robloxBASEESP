#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

#include "Memory.hpp"
#include "Offsets.hpp"

namespace RobloxExternal::DataModel {
    inline bool ReadRobloxString(HANDLE hProc, uintptr_t strHeaderAddr, std::string& outStr) {
        outStr.clear();
        if (!hProc || !Memory::IsReadableAddress(strHeaderAddr, 0x20, alignof(uintptr_t))) {
            return false;
        }

        const size_t len = Memory::ReadOr<size_t>(hProc, strHeaderAddr + 0x10, 0);
        const size_t cap = Memory::ReadOr<size_t>(hProc, strHeaderAddr + 0x18, 0);
        if (len == 0 || len > 512 || cap < len) {
            return false;
        }

        const uintptr_t dataAddr = (cap >= 16) ? Memory::ReadPtr(hProc, strHeaderAddr) : strHeaderAddr;
        if (!Memory::IsReadableAddress(dataAddr, len, 1)) {
            return false;
        }

        char buf[513]{};
        SIZE_T bytesRead = 0;
        if (!ReadProcessMemory(hProc, reinterpret_cast<LPCVOID>(dataAddr), buf, len, &bytesRead) || bytesRead == 0) {
            return false;
        }

        buf[bytesRead] = '\0';
        outStr.assign(buf);
        return !outStr.empty();
    }

    inline std::string GetInstanceName(HANDLE hProc, uintptr_t instanceAddr) {
        if (!hProc || !Memory::IsAligned(instanceAddr)) {
            return {};
        }
        const uintptr_t namePtr = Memory::ReadPtr(hProc, instanceAddr + Offsets::kInstanceName);
        std::string name;
        if (ReadRobloxString(hProc, namePtr, name)) {
            return name;
        }
        return {};
    }

    inline std::string GetInstanceClassName(HANDLE hProc, uintptr_t instanceAddr) {
        if (!hProc || !Memory::IsAligned(instanceAddr)) {
            return {};
        }
        const uintptr_t classDesc = Memory::ReadPtr(hProc, instanceAddr + Offsets::kInstanceClassDesc);
        if (!Memory::IsAligned(classDesc)) {
            return {};
        }
        const uintptr_t classNamePtr = Memory::ReadPtr(hProc, classDesc + Offsets::kClassDescName);
        std::string className;
        if (ReadRobloxString(hProc, classNamePtr, className)) {
            return className;
        }
        return {};
    }

    inline std::vector<uintptr_t> GetChildren(HANDLE hProc, uintptr_t instanceAddr, size_t maxChildren = 512) {
        std::vector<uintptr_t> children;
        if (!hProc || !Memory::IsAligned(instanceAddr)) {
            return children;
        }

        const uintptr_t childrenPtr = Memory::ReadPtr(hProc, instanceAddr + Offsets::kInstanceChildrenStart);
        if (!Memory::IsAligned(childrenPtr)) {
            return children;
        }

        const uintptr_t start = Memory::ReadPtr(hProc, childrenPtr);
        const uintptr_t end = Memory::ReadPtr(hProc, childrenPtr + Offsets::kInstanceChildrenEnd);
        if (start == 0 || end <= start || (end - start) % sizeof(uintptr_t) != 0) {
            return children;
        }

        const size_t total = (end - start) / sizeof(uintptr_t);
        const size_t count = (total < maxChildren) ? total : maxChildren;
        if (!Memory::IsReadableAddress(start, count * sizeof(uintptr_t), alignof(uintptr_t))) {
            return children;
        }

        children.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            const uintptr_t child = Memory::ReadPtr(hProc, start + i * sizeof(uintptr_t));
            if (Memory::IsAligned(child)) {
                children.push_back(child);
            }
        }
        return children;
    }

    inline uintptr_t FindFirstChildByName(HANDLE hProc, uintptr_t parentAddr, const char* targetName) {
        if (!targetName || !*targetName) {
            return 0;
        }
        for (uintptr_t child : GetChildren(hProc, parentAddr)) {
            if (GetInstanceName(hProc, child) == targetName) {
                return child;
            }
        }
        return 0;
    }

    inline uintptr_t FindFirstChildByClass(HANDLE hProc, uintptr_t parentAddr, const char* targetClass) {
        if (!targetClass || !*targetClass) {
            return 0;
        }
        for (uintptr_t child : GetChildren(hProc, parentAddr)) {
            if (GetInstanceClassName(hProc, child) == targetClass) {
                return child;
            }
        }
        return 0;
    }

    inline uintptr_t ResolveDataModel(HANDLE hProc, uintptr_t fakeDataModelAddr) {
        if (!hProc || !Memory::IsAligned(fakeDataModelAddr)) {
            return 0;
        }
        const uintptr_t dm = Memory::ReadPtr(hProc, fakeDataModelAddr + Offsets::kFakeDataModelToDataModel);
        if (!Memory::IsAligned(dm)) {
            return 0;
        }
        return dm;
    }
}