// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
// DX11 PS b3. Each tile stores 96 membership bits. No borrowed pointers.
struct ScpLocalLamp {
    float position[4], energy[4], axis[4], lo[4], hi[4], extra[4];
};
struct ScpCaster {float center[4],extent[4];};
struct ScpLocalFrame {
    enum { Capacity=96, Columns=16, Rows=9, Casters=16 };
    // enabled: 0 baked (count>0 supplies floor glints only), 1 dynamic,
    // 2 dynamic with material glints in place of screen-space reflections.
    float enabled,count,hasWorld,shadows;
    float screen[4],effects[4];
    ScpLocalLamp lights[Capacity];
    unsigned tiles[Columns*Rows][4];
    ScpCaster blockers[Casters];
};
struct IScpLocalLights {
    virtual void Submit(ScpLocalFrame frame)=0;
};
// ---> Chest-Software
