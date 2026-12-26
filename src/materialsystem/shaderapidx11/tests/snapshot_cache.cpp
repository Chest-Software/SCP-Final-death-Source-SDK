// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "d3d11_material_pipeline.h"

#include <cstdio>
#include <limits>

using namespace scp::dx11;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main()
{
    Device device;
    MaterialPipeline pipeline(device);
    MaterialPass base;
    StateSnapshot_t id = -1;
    CHECK(pipeline.TakeSnapshot(base, id) == E_INVALIDARG && id == -1);
    base.vertexShader = "depth";
    CHECK(pipeline.TakeSnapshot(base, id) == S_OK && id == 0);
    const auto* first = pipeline.GetSnapshot(0);
    CHECK(first && first->pixelShader.empty());

    // Level transitions can request far more snapshots than fit in a signed short.
    for (int i = 0; i < 100000; ++i)
    {
        MaterialPass pass = base;
        pass.vertexCombo = i % 64;
        CHECK(pipeline.TakeSnapshot(pass, id) == S_OK && id == i % 64);
    }
    MaterialPass other = base;
    other.blend.RenderTarget[0].BlendEnable = TRUE;
    CHECK(pipeline.TakeSnapshot(other, id) == S_OK && id == 64);
    other.depth.BackFace.StencilFunc = D3D11_COMPARISON_NEVER;
    CHECK(pipeline.TakeSnapshot(other, id) == S_OK && id == 65);
    other.rasterizer.SlopeScaledDepthBias = 1.0f;
    CHECK(pipeline.TakeSnapshot(other, id) == S_OK && id == 66);
    other.srgbTextures[1] = true;
    CHECK(pipeline.TakeSnapshot(other, id) == S_OK && id == 67);
    other.pixelShader = "color";
    CHECK(pipeline.TakeSnapshot(other, id) == S_OK && id == 68);
    CHECK(pipeline.GetSnapshot(0) == first && !first->srgbTextures[1]);

    pipeline.ClearSnapshots();
    CHECK(!pipeline.GetSnapshot(0) && !pipeline.GetSnapshot(-1));
    const int limit = std::numeric_limits<StateSnapshot_t>::max();
    for (int i = 0; i <= limit; ++i)
    {
        other.vertexCombo = i;
        CHECK(pipeline.TakeSnapshot(other, id) == S_OK && id == i);
    }
    CHECK(pipeline.TakeSnapshot(base, id) == E_OUTOFMEMORY && id == -1);
    CHECK(pipeline.TakeSnapshot(other, id) == S_OK && id == limit);
    pipeline.ClearSnapshots();
    CHECK(pipeline.TakeSnapshot(base, id) == S_OK && id == 0);
    std::puts("Snapshot reuse, distinct states, ID limit and reset passed.");
}
