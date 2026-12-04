#pragma once
#ifndef ROBLOX_EXTERNAL_PLAYER_READER_HPP
#define ROBLOX_EXTERNAL_PLAYER_READER_HPP

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>

#include "Memory.hpp"
#include "Offsets.hpp"
#include "DataModel.hpp"
#include "WorldToScreen.hpp"

namespace RobloxExternal::PlayerReader {
    struct PlayerSnapshot {
        uintptr_t instance = 0;
        uintptr_t character = 0;
        uintptr_t team = 0;
        uintptr_t rootPart = 0;
        uintptr_t headPart = 0;
        std::string name;
        float health = 0.0f;
        float maxHealth = 100.0f;
        WorldToScreen::Vec3 rootPos{};
        WorldToScreen::Vec3 headPos{};
        bool hasRoot = false;
        bool hasHead = false;
        bool alive = false;
        bool isLocal = false;
        bool isTeammate = false;
    };

    inline bool ReadPartPosition(HANDLE hProc, uintptr_t partInstance, WorldToScreen::Vec3& outPos, uintptr_t* outPrim = nullptr) {
        if (outPrim) {
            *outPrim = 0;
        }
        if (!hProc || !Memory::IsAligned(partInstance)) {
            return false;
        }
        const uintptr_t prim = Memory::ReadPtr(hProc, partInstance + Offsets::kBasePartPrimitive);
        if (outPrim) {
            *outPrim = prim;
        }
        if (!Memory::IsAligned(prim)) {
            return false;
        }
        WorldToScreen::Vec3 pos{};
        if (!Memory::Read<WorldToScreen::Vec3>(hProc, prim + Offsets::kPrimitivePosition, pos)) {
            return false;
        }
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) {
            return false;
        }
        outPos = pos;
        return true;
    }

    inline uintptr_t GetLocalPlayer(HANDLE hProc, uintptr_t playersService) {
        if (!hProc || !Memory::IsAligned(playersService)) {
            return 0;
        }
        return Memory::ReadPtr(hProc, playersService + Offsets::kLocalPlayer);
    }

    inline uintptr_t FindCharacterInWorkspace(HANDLE hProc, uintptr_t workspaceService, const std::string& playerName) {
        if (!hProc || !Memory::IsAligned(workspaceService) || playerName.empty()) {
            return 0;
        }
        const std::vector<uintptr_t> wsChildren = DataModel::GetChildren(hProc, workspaceService, 512);
        for (uintptr_t child : wsChildren) {
            if (!Memory::IsAligned(child)) {
                continue;
            }
            if (DataModel::GetInstanceClassName(hProc, child) == "Model" &&
                DataModel::GetInstanceName(hProc, child) == playerName) {
                return child;
            }
        }
        return 0;
    }

    inline uintptr_t ProbePlayerCharacterOffset(HANDLE hProc, uintptr_t plr, uintptr_t workspaceService, uintptr_t* outFoundOffset = nullptr) {
        if (outFoundOffset) {
            *outFoundOffset = 0;
        }
        if (!hProc || !Memory::IsAligned(plr)) {
            return 0;
        }

        const std::vector<uintptr_t> wsChildren = Memory::IsAligned(workspaceService)
            ? DataModel::GetChildren(hProc, workspaceService, 512)
            : std::vector<uintptr_t>{};

        for (uintptr_t off = 0x80; off <= 0x600; off += sizeof(uintptr_t)) {
            const uintptr_t cand = Memory::ReadPtr(hProc, plr + off);
            if (!Memory::IsAligned(cand) || cand < 0x10000ULL || cand > 0x7FFFFFFFFFFFULL) {
                continue;
            }

            bool inWs = false;
            for (uintptr_t w : wsChildren) {
                if (w == cand) {
                    inWs = true;
                    break;
                }
            }

            if (inWs) {
                const std::string cls = DataModel::GetInstanceClassName(hProc, cand);
                if (cls == "Model") {
                    if (outFoundOffset) {
                        *outFoundOffset = off;
                    }
                    return cand;
                }
            }
        }

        return 0;
    }

    inline void PopulateCharacterData(HANDLE hProc, PlayerSnapshot& snap, bool logDetail = false) {
        if (!hProc || !Memory::IsAligned(snap.character)) {
            if (logDetail) {
                std::printf("    [CHR_DBG] name=%s plr=0x%llx char=0x%llx (invalid/unaligned)\n",
                    snap.name.c_str(),
                    static_cast<unsigned long long>(snap.instance),
                    static_cast<unsigned long long>(snap.character));
            }
            return;
        }

        const uintptr_t humanoid = DataModel::FindFirstChildByClass(hProc, snap.character, "Humanoid");
        if (Memory::IsAligned(humanoid)) {
            snap.health = Memory::ReadOr<float>(hProc, humanoid + Offsets::kHumanoidHealth, 0.0f);
            snap.maxHealth = Memory::ReadOr<float>(hProc, humanoid + Offsets::kHumanoidMaxHealth, 100.0f);
            snap.alive = std::isfinite(snap.health) && snap.health > 0.0f;
        }
        else {
            snap.health = 100.0f;
            snap.maxHealth = 100.0f;
            snap.alive = true;
        }

        snap.rootPart = DataModel::FindFirstChildByName(hProc, snap.character, "HumanoidRootPart");
        if (!Memory::IsAligned(snap.rootPart)) {
            snap.rootPart = DataModel::FindFirstChildByName(hProc, snap.character, "Torso");
        }
        if (!Memory::IsAligned(snap.rootPart)) {
            snap.rootPart = DataModel::FindFirstChildByName(hProc, snap.character, "UpperTorso");
        }
        if (!Memory::IsAligned(snap.rootPart)) {
            snap.rootPart = DataModel::FindFirstChildByClass(hProc, snap.character, "BasePart");
        }
        if (!Memory::IsAligned(snap.rootPart)) {
            snap.rootPart = DataModel::FindFirstChildByClass(hProc, snap.character, "Part");
        }

        snap.headPart = DataModel::FindFirstChildByName(hProc, snap.character, "Head");

        uintptr_t rootPrim = 0;
        uintptr_t headPrim = 0;
        snap.hasRoot = ReadPartPosition(hProc, snap.rootPart, snap.rootPos, &rootPrim);
        snap.hasHead = ReadPartPosition(hProc, snap.headPart, snap.headPos, &headPrim);

        if (!snap.alive && (snap.hasRoot || snap.hasHead)) {
            snap.alive = true;
            if (snap.health <= 0.0f) {
                snap.health = 100.0f;
                snap.maxHealth = 100.0f;
            }
        }

        if (logDetail) {
            std::printf(
                "    [CHR_DBG] name=%s char=0x%llx hum=0x%llx hp=%.1f/%.1f root=0x%llx (prim=0x%llx ok=%d) head=0x%llx (prim=0x%llx ok=%d)\n",
                snap.name.c_str(),
                static_cast<unsigned long long>(snap.character),
                static_cast<unsigned long long>(humanoid),
                snap.health,
                snap.maxHealth,
                static_cast<unsigned long long>(snap.rootPart),
                static_cast<unsigned long long>(rootPrim),
                snap.hasRoot ? 1 : 0,
                static_cast<unsigned long long>(snap.headPart),
                static_cast<unsigned long long>(headPrim),
                snap.hasHead ? 1 : 0
            );
        }
    }

    inline std::vector<PlayerSnapshot> CollectPlayers(
        HANDLE hProc,
        uintptr_t playersService,
        bool teamCheck = true,
        uintptr_t workspaceService = 0
    ) {
        static int s_DbgCounter = 0;
        const bool shouldLog = ((s_DbgCounter++ % 120) == 0);

        std::vector<PlayerSnapshot> out;
        if (!hProc || !Memory::IsAligned(playersService)) {
            return out;
        }

        const uintptr_t localPlayer = GetLocalPlayer(hProc, playersService);
        const uintptr_t localTeam = Memory::IsAligned(localPlayer)
            ? Memory::ReadPtr(hProc, localPlayer + Offsets::kPlayerTeam)
            : 0;

        const std::vector<uintptr_t> children = DataModel::GetChildren(hProc, playersService, 256);
        out.reserve(children.size() + 16);

        std::vector<uintptr_t> seenChars;
        seenChars.reserve(children.size() + 16);

        bool loggedOne = false;

        for (uintptr_t plr : children) {
            if (!Memory::IsAligned(plr) || plr == playersService) {
                continue;
            }

            const bool isLocalPlr = (Memory::IsAligned(localPlayer) && plr == localPlayer);
            const std::string cls = DataModel::GetInstanceClassName(hProc, plr);
            if (!isLocalPlr && !cls.empty() && cls != "Player") {
                continue;
            }

            PlayerSnapshot snap{};
            snap.instance = plr;
            snap.isLocal = isLocalPlr;
            snap.name = DataModel::GetInstanceName(hProc, plr);

            snap.character = Memory::ReadPtr(hProc, plr + Offsets::kPlayerCharacter);
            if (!Memory::IsAligned(snap.character) || DataModel::GetInstanceClassName(hProc, snap.character) != "Model") {
                uintptr_t foundOff = 0;
                const uintptr_t probed = ProbePlayerCharacterOffset(hProc, plr, workspaceService, &foundOff);
                if (Memory::IsAligned(probed)) {
                    snap.character = probed;
                    if (shouldLog && !loggedOne) {
                        std::printf("    [PLR_SCAN] matched char=0x%llx at plr+0x%llx\n",
                            static_cast<unsigned long long>(probed),
                            static_cast<unsigned long long>(foundOff));
                    }
                }
                else {
                    snap.character = FindCharacterInWorkspace(hProc, workspaceService, snap.name);
                }
            }

            snap.team = Memory::ReadPtr(hProc, plr + Offsets::kPlayerTeam);
            if (teamCheck && !snap.isLocal && Memory::IsAligned(localTeam) && snap.team == localTeam) {
                snap.isTeammate = true;
            }

            const bool detailThis = shouldLog && !loggedOne;
            PopulateCharacterData(hProc, snap, detailThis);
            if (detailThis) {
                loggedOne = true;
            }

            if (Memory::IsAligned(snap.character)) {
                seenChars.push_back(snap.character);
            }
            out.push_back(std::move(snap));
        }

        return out;
    }
}

#endif // ROBLOX_EXTERNAL_PLAYER_READER_HPP