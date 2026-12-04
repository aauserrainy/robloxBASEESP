#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <cmath>
#include <cstdint>
#include <iostream>

#include "Memory.hpp"
#include "Offsets.hpp"

namespace RobloxExternal::WorldToScreen {
    // Set to true for column-major rotation basis at +0xC0
    inline constexpr bool kColumnMajorRot = true;

    struct Vec2 {
        float x = 0.0f;
        float y = 0.0f;
    };

    struct Vec3 {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };

    struct Matrix4x4 {
        float m[16]{};
    };

    struct CameraData {
        Vec3 pos{};
        Vec2 viewport{};
        float rot[9]{
            1.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 1.0f
        };
        float fovRad = 1.2217305f; // ~70 deg
        bool valid = false;
    };

    namespace Detail {
        inline bool TryReadMem(HANDLE hProc, uintptr_t addr, void* outBuf, size_t size) {
            if (!hProc || !outBuf || size == 0 || !Memory::IsAligned(addr, alignof(float))) {
                return false;
            }
            SIZE_T bytesRead = 0;
            return ReadProcessMemory(hProc, reinterpret_cast<LPCVOID>(addr), outBuf, size, &bytesRead) && bytesRead == size;
        }

        inline float Dot(const Vec3& a, const Vec3& b) {
            return a.x * b.x + a.y * b.y + a.z * b.z;
        }

        inline void ExtractBasis(const float rot[9], Vec3& outRight, Vec3& outUp, Vec3& outBack) {
            if constexpr (kColumnMajorRot) {
                outRight = Vec3{ rot[0], rot[3], rot[6] };
                outUp = Vec3{ rot[1], rot[4], rot[7] };
                outBack = Vec3{ rot[2], rot[5], rot[8] };
            }
            else {
                outRight = Vec3{ rot[0], rot[1], rot[2] };
                outUp = Vec3{ rot[3], rot[4], rot[5] };
                outBack = Vec3{ rot[6], rot[7], rot[8] };
            }
        }
    }

    inline bool ReadCameraInfo(HANDLE hProc, uintptr_t cameraAddr, Vec3& outPos, Vec2& outVp) {
        outPos = {};
        outVp = {};
        if (!hProc || !Memory::IsAligned(cameraAddr)) {
            return false;
        }

        Vec3 pos{};
        if (!Detail::TryReadMem(hProc, cameraAddr + Offsets::kCameraPosition, &pos, sizeof(pos))) {
            return false;
        }
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) {
            return false;
        }

        Vec2 vp{};
        if (!Detail::TryReadMem(hProc, cameraAddr + Offsets::kCameraViewportSize, &vp, sizeof(vp))) {
            return false;
        }
        if (!std::isfinite(vp.x) || !std::isfinite(vp.y) || vp.x < 10.0f || vp.y < 10.0f || vp.x > 16384.0f || vp.y > 16384.0f) {
            return false;
        }

        outPos = pos;
        outVp = vp;
        return true;
    }

    inline bool ReadCameraData(HANDLE hProc, uintptr_t cameraAddr, CameraData& outCam) {
        outCam = CameraData{};
        if (!ReadCameraInfo(hProc, cameraAddr, outCam.pos, outCam.viewport)) {
            return false;
        }

        float rotBuf[9]{};
        if (Detail::TryReadMem(hProc, cameraAddr + Offsets::kCameraRotation, rotBuf, sizeof(rotBuf))) {
            bool rotOk = true;
            for (int i = 0; i < 9; ++i) {
                if (!std::isfinite(rotBuf[i]) || std::fabs(rotBuf[i]) > 1.5f) {
                    rotOk = false;
                    break;
                }
            }
            if (rotOk) {
                for (int i = 0; i < 9; ++i) {
                    outCam.rot[i] = rotBuf[i];
                }
            }
        }

        float fovDeg = 0.0f;
        if (Detail::TryReadMem(hProc, cameraAddr + Offsets::kCameraFieldOfView, &fovDeg, sizeof(fovDeg))) {
            if (std::isfinite(fovDeg) && fovDeg >= 15.0f && fovDeg <= 140.0f) {
                constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
                outCam.fovRad = fovDeg * kDegToRad;
            }
        }

        outCam.valid = true;
        return true;
    }

    inline void DebugPrintRotation(const CameraData& cam) {
        std::wcout << L"[ROT_DBG] r0=(" << cam.rot[0] << L"," << cam.rot[1] << L"," << cam.rot[2] << L")"
            << L" r1=(" << cam.rot[3] << L"," << cam.rot[4] << L"," << cam.rot[5] << L")"
            << L" r2=(" << cam.rot[6] << L"," << cam.rot[7] << L"," << cam.rot[8] << L")\n";
    }

    inline bool ProjectFromCamera(const CameraData& cam, const Vec3& worldPos, int screenW, int screenH, Vec2& outScreen) {
        if (!cam.valid || screenW <= 0 || screenH <= 0) {
            return false;
        }

        const Vec3 delta{
            worldPos.x - cam.pos.x,
            worldPos.y - cam.pos.y,
            worldPos.z - cam.pos.z
        };

        Vec3 right{}, up{}, back{};
        Detail::ExtractBasis(cam.rot, right, up, back);

        const float camX = Detail::Dot(delta, right);
        const float camY = Detail::Dot(delta, up);
        const float depth = -Detail::Dot(delta, back);

        if (!std::isfinite(depth) || depth <= 0.1f) {
            return false;
        }

        const float tanHalfFov = std::tan(cam.fovRad * 0.5f);
        if (!std::isfinite(tanHalfFov) || tanHalfFov <= 0.001f) {
            return false;
        }

        const float aspect = (cam.viewport.y > 1.0f)
            ? (cam.viewport.x / cam.viewport.y)
            : (static_cast<float>(screenW) / static_cast<float>(screenH));

        const float ndcX = camX / (depth * tanHalfFov * aspect);
        const float ndcY = camY / (depth * tanHalfFov);

        const float fw = static_cast<float>(screenW);
        const float fh = static_cast<float>(screenH);

        outScreen.x = (fw * 0.5f) * (1.0f + ndcX);
        outScreen.y = (fh * 0.5f) * (1.0f - ndcY);

        return std::isfinite(outScreen.x) && std::isfinite(outScreen.y);
    }

    inline bool Project(const Matrix4x4& mat, const Vec3& worldPos, int screenW, int screenH, Vec2& outScreen) {
        if (screenW <= 0 || screenH <= 0) {
            return false;
        }

        const float clipX = worldPos.x * mat.m[0] + worldPos.y * mat.m[4] + worldPos.z * mat.m[8] + mat.m[12];
        const float clipY = worldPos.x * mat.m[1] + worldPos.y * mat.m[5] + worldPos.z * mat.m[9] + mat.m[13];
        const float clipW = worldPos.x * mat.m[3] + worldPos.y * mat.m[7] + worldPos.z * mat.m[11] + mat.m[15];

        if (!std::isfinite(clipW) || clipW <= 0.05f) {
            return false;
        }

        const float ndcX = clipX / clipW;
        const float ndcY = clipY / clipW;

        outScreen.x = (static_cast<float>(screenW) * 0.5f) * (1.0f + ndcX);
        outScreen.y = (static_cast<float>(screenH) * 0.5f) * (1.0f - ndcY);

        return std::isfinite(outScreen.x) && std::isfinite(outScreen.y);
    }

    inline bool ReadMatrixFromVisualEngine(HANDLE hProc, uintptr_t visualEngineAddr, Matrix4x4& outMat) {
        outMat = Matrix4x4{};
        if (!hProc || !Memory::IsAligned(visualEngineAddr)) {
            return false;
        }

        Matrix4x4 cand{};
        if (!Detail::TryReadMem(hProc, visualEngineAddr + Offsets::kVisualEngineViewMatrix, &cand, sizeof(cand))) {
            return false;
        }

        bool anyNonZero = false;
        for (float v : cand.m) {
            if (!std::isfinite(v) || std::fabs(v) > 100000.0f) {
                return false;
            }
            if (std::fabs(v) > 1e-6f) {
                anyNonZero = true;
            }
        }
        if (!anyNonZero) {
            return false;
        }

        outMat = cand;
        return true;
    }

    inline bool ReadMatrix(HANDLE hProc, uintptr_t cameraAddr, Matrix4x4& outMat) {
        return ReadMatrixFromVisualEngine(hProc, cameraAddr, outMat);
    }
}