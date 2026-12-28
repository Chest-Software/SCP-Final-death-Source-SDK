// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
// Plain data copied into Source's render queue. Matrices use VMatrix row order.
struct ScpLight
{
    float clip[16], position[4], color[4], attenuation[4];
};
struct ScpFrame
{
    float inverse[16], clip[16], camera[4], viewport[4];
    float ao[4], fog[4], height[4], modes[4], temporal[4];
    ScpLight points[4];
    float sun[4],sunColor[4];
};
enum ScpPass { ScpShadow=1, ScpDepth, ScpForward, ScpPost, ScpLinearDepth, ScpNormals,
    ScpAO, ScpFog, ScpComposite, ScpBloomPass, ScpTone, ScpFrameGPU, ScpPresent, ScpPassCount };
struct ScpGrade {
    int width,height;
    float aces,dither,mix;
    char path[512];
};
struct ScpMetrics {
    unsigned id, draws, switches, targets, width, height, samples, vsync;
    float cpu, present, variance, vram, budget, ms[ScpPassCount];
};
struct IScpScreenFX
{
    virtual void Capture(ScpLight light) = 0;
    virtual void Draw(ScpFrame frame) = 0;
    virtual void ReleaseFX() = 0;
    virtual void Bloom(int w,int h,float strength,float exposure) = 0;
    virtual void BeforeHUD() = 0;
    virtual void Grade(ScpGrade settings) = 0;
    virtual void Mark(int pass) = 0;
    virtual unsigned Timing(unsigned flags) = 0;
    virtual void Latency(int stage,unsigned id,int mode) = 0;
    virtual bool Metrics(ScpMetrics *out) = 0;
    // ScpScreenFX005 and later
    virtual void VHS(int width,int height,float seconds,float amount) = 0;
};
