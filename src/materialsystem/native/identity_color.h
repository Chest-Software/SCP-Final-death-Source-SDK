// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "materialsystem/IColorCorrection.h"

namespace
{
// The bootstrap path runs without a color grading pass. Advertise zero
// lookup textures and return the identity color for CPU queries.
class IdentityColor final : public IColorCorrectionSystem
{
public:
    void Init() override {}
    void Shutdown() override {}
    ColorCorrectionHandle_t AddLookup(const char*) override { return 0; }
    bool RemoveLookup(ColorCorrectionHandle_t) override { return false; }
    void SetLookupWeight(ColorCorrectionHandle_t, float) override {}
    float GetLookupWeight(ColorCorrectionHandle_t) override { return 0; }
    float GetLookupWeight(int) override { return 0; }
    void LockLookup() override {}
    void LockLookup(ColorCorrectionHandle_t) override {}
    void UnlockLookup() override {}
    void UnlockLookup(ColorCorrectionHandle_t) override {}
    void SetLookup(RGBX5551_t, color24) override {}
    void SetLookup(ColorCorrectionHandle_t, RGBX5551_t, color24) override {}
    color24 GetLookup(RGBX5551_t c) override { return ConvertToColor24(c); }
    color24 GetLookup(ColorCorrectionHandle_t, RGBX5551_t c) override { return ConvertToColor24(c); }
    void LoadLookup(const char*) override {}
    void LoadLookup(ColorCorrectionHandle_t, const char*) override {}
    void CopyLookup(const color24*) override {}
    void CopyLookup(ColorCorrectionHandle_t, const color24*) override {}
    void ResetLookup(ColorCorrectionHandle_t) override {}
    void ResetLookup() override {}
    void ReleaseTextures() override {}
    void RestoreTextures() override {}
    void ResetLookupWeights() override {}
    int GetNumLookups() override { return 0; }
    color24 ConvertToColor24(RGBX5551_t c) override
    {
        auto expand = [](unsigned n) { return static_cast<unsigned char>((n << 3) | (n >> 2)); };
        return {expand(c.r), expand(c.g), expand(c.b)};
    }
    void SetResetable(ColorCorrectionHandle_t, bool) override {}
    void EnableColorCorrection(bool) override {}
    void GetCurrentColorCorrection(ShaderColorCorrectionInfo_t* info) override
    {
        if (info) *info = {false, 0, 1.0f, {}};
    }
};
}
