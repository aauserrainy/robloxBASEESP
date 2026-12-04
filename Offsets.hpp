#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <cstdint>

namespace RobloxExternal::Offsets {
    inline constexpr uintptr_t kFakeDataModel = 0x69BB388;
    inline constexpr uintptr_t kVisualEnginePointer = 0x0;

    inline constexpr uintptr_t kFakeDataModelToDataModel = 0x40;
    inline constexpr uintptr_t kDataModelWorkspace = 0x168;
    inline constexpr uintptr_t kDataModelGameLoaded = 0x588;
    inline constexpr uintptr_t kDataModelToRenderView = 0x1B8;
    inline constexpr uintptr_t kVisualEngineViewMatrix = 0x1B0;
    inline constexpr uintptr_t kVisualEngineDimensions = 0xB10;

    inline constexpr uintptr_t kInstanceName = 0x68;
    inline constexpr uintptr_t kInstanceParent = 0x60;
    inline constexpr uintptr_t kInstanceNameContainer = 0x68;
    inline constexpr uintptr_t kInstanceClassDesc = 0x18;
    inline constexpr uintptr_t kClassDescName = 0x8;
    inline constexpr uintptr_t kInstanceChildrenStart = 0x70;
    inline constexpr uintptr_t kInstanceChildrenEnd = 0x8;

    inline constexpr uintptr_t kWorkspaceCurrentCamera = 0x4A0;
    inline constexpr uintptr_t kCameraPosition = 0xE4;
    inline constexpr uintptr_t kCameraRotation = 0xC0;
    inline constexpr uintptr_t kCameraFieldOfView = 0x128;
    inline constexpr uintptr_t kCameraViewportSize = 0x2C4;
    inline constexpr uintptr_t kCameraViewMatrix = 0x1B0;

    inline constexpr uintptr_t kLocalPlayer = 0x118;
    inline constexpr uintptr_t kPlayerCharacter = 0x2A0;
    inline constexpr uintptr_t kPlayerTeam = 0x2E0;
    inline constexpr uintptr_t kHumanoidHealth = 0x184;
    inline constexpr uintptr_t kHumanoidMaxHealth = 0x19C;
    inline constexpr uintptr_t kHumanoidWalkSpeed = 0x1C4;
    inline constexpr uintptr_t kHumanoidWalkSpeedCheck = 0x39C;
    inline constexpr uintptr_t kHumanoidJumpPower = 0x198;
    inline constexpr uintptr_t kHumanoidRootPart = 0x460;
    inline constexpr uintptr_t kBasePartPrimitive = 0x178;
    inline constexpr uintptr_t kPrimitivePosition = 0xD4;
    inline constexpr uintptr_t kPrimitiveRotation = 0xB0;
    inline constexpr uintptr_t kPrimitiveSize = 0x1C4;
}
