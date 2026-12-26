// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#pragma once
#include "tier0/icommandline.h"
#include "tier1/tier1.h"
#include "tier1/convar.h"
#include "icvar.h"
#include <array>

namespace {
// The engine builds its first window from GetCurrentConfigForVideoCard().
// Seed this once, before the first query. A later SetMode wins over launch flags.
void InitialDisplayMode(MaterialSystem_Config_t& config)
{
    auto* cmd = CommandLine();
    if (!cmd || !cmd->ParmCount()) return;

    const bool safe = cmd->FindParm("-safe") != 0;
    const bool windowed = safe || cmd->FindParm("-windowed") || cmd->FindParm("-window") ||
                          cmd->FindParm("-sw") || cmd->FindParm("-startwindowed");
    config.SetFlag(MATSYS_VIDCFG_FLAGS_WINDOWED, windowed);
    config.SetFlag(MATSYS_VIDCFG_FLAGS_NO_WINDOW_BORDER, windowed && cmd->FindParm("-noborder"));
    if (safe) return;

    DEVMODEW desktop{};
    desktop.dmSize = sizeof(desktop);
    if (!EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &desktop))
    {
        desktop.dmPelsWidth = 1280;
        desktop.dmPelsHeight = 720;
    }
    const int dw = int(desktop.dmPelsWidth), dh = int(desktop.dmPelsHeight);
    if (dw <= 0 || dh <= 0) return;
    int w = cmd->ParmValue("-w", cmd->ParmValue("-width", 0));
    int h = cmd->ParmValue("-h", cmd->ParmValue("-height", 0));
    if (!w && !h)
    {
        w = windowed && !cmd->FindParm("-noborder") ? std::min(dw,1280) : dw;
    }
    if (w && !h) h = MulDiv(w, dh, dw);
    if (h && !w) w = MulDiv(h, dw, dh);
    if (w < 320 || h < 200 || w > 16384 || h > 16384) return;
    config.m_VideoMode.m_Width = w;
    config.m_VideoMode.m_Height = h;
    if (desktop.dmDisplayFrequency > 1)
        config.m_VideoMode.m_RefreshRate = desktop.dmDisplayFrequency;
}

// Own just the renderer controls. Never overwrite another module's entry or
// leave a pointer to this DLL in the shared console on unload.
class VideoControls final : public IConCommandBaseAccessor
{
    enum Index { PicMip, Aniso, Trilinear, AA, AAQ, VSync, Fill, Blur, Queue, Count };
    ConVar mip{"mat_picmip","0",0,"Smallest sampled texture mip",true,0,true,4};
    ConVar aniso{"mat_forceaniso","1",0,"Maximum texture anisotropy",true,1,true,16};
    ConVar tri{"mat_trilinear","1",0,"Blend adjacent texture mips",true,0,true,1};
    ConVar aa{"mat_antialias","1",FCVAR_ARCHIVE,"Scene MSAA samples (1 off, 2, 4, 8)",true,1,true,8};
    ConVar aaq{"mat_aaquality","0",0,"DX11 has no alternate MSAA quality",true,0,true,0};
    ConVar vsync{"mat_vsync","0",0,"Synchronize presentation with the screen",true,0,true,1};
    ConVar fill{"mat_reducefillrate","0",0,"Use reduced fill-rate quality in the game client",true,0,true,1};
    ConVar blur{"mat_motion_blur_enabled","0",0,"Motion blur is not implemented by this renderer",true,0,true,0};
    ConVar queue{"mat_queue_mode","0",0,"DX11 uses immediate single-threaded submission",true,0,true,0};
    std::array<ConVar*,Count> mine{&mip,&aniso,&tri,&aa,&aaq,&vsync,&fill,&blur,&queue};
    std::array<ConVar*,Count> live{};
    bool online = false;
    bool RegisterConCommandBase(ConCommandBase* cmd) override
    {
        if (!g_pCVar || std::find(mine.begin(),mine.end(),cmd)==mine.end()) return false;
        if (!g_pCVar->FindCommandBase(cmd->GetName())) g_pCVar->RegisterConCommand(cmd);
        return true;
    }
    int Read(Index i) const { return (live[i] ? live[i] : mine[i])->GetInt(); }
    void Write(Index i, int v)
    {
        // Leave existing settings owned by some other module alone.
        if (live[i]==mine[i] && live[i]->GetInt()!=v) live[i]->SetValue(v);
    }
public:
    void Connect(CreateInterfaceFn factory)
    {
        if (online || !factory || !factory(CVAR_INTERFACE_VERSION,nullptr)) return;
        ConnectTier1Libraries(&factory,1);
        if (!g_pCVar) return;
        ConVar_Register(0,this);
        for (size_t i=0;i<mine.size();++i)
        {
            // Static ConVars are initially on the SDK list. They remain valid
            // after disconnect but are not automatically requeued for reconnect.
            RegisterConCommandBase(mine[i]);
            live[i]=g_pCVar->FindVar(mine[i]->GetName());
        }
        online=true;
    }
    void Disconnect()
    {
        if (!online) return;
        ConVar_Unregister(); live.fill(nullptr);
        online=false; DisconnectTier1Libraries();
    }
    bool ReadConfig(MaterialSystem_Config_t& c) const
    {
        if (!online) return false;
        auto mipLevel=std::clamp(Read(PicMip),0,4);
        auto anisotropy=std::clamp(Read(Aniso),1,16);
        bool filter=Read(Trilinear)!=0, sync=Read(VSync)!=0, reduce=Read(Fill)!=0;
        bool changed = c.skipMipLevels!=mipLevel || c.m_nForceAnisotropicLevel!=anisotropy ||
            c.ForceTrilinear()!=filter || c.WaitForVSync()!=sync || c.ReduceFillrate()!=reduce ||
            c.m_nAASamples!=Read(AA) || c.m_nAAQuality!=0 || c.m_bMotionBlur;
        c.skipMipLevels=mipLevel; c.m_nForceAnisotropicLevel=anisotropy;
        c.m_nAASamples=std::clamp(Read(AA),1,8);
        c.m_nAAQuality=0; c.m_bMotionBlur=false;
        c.SetFlag(MATSYS_VIDCFG_FLAGS_FORCE_TRILINEAR,filter);
        c.SetFlag(MATSYS_VIDCFG_FLAGS_NO_WAIT_FOR_VSYNC,!sync);
        c.SetFlag(MATSYS_VIDCFG_FLAGS_REDUCE_FILLRATE,reduce);
        return changed;
    }
    void WriteConfig(const MaterialSystem_Config_t& c)
    {
        if (!online) return;
        Write(PicMip,std::clamp(c.skipMipLevels,0,4));
        Write(Aniso,std::clamp(c.m_nForceAnisotropicLevel,1,16));
        Write(Trilinear,c.ForceTrilinear()); Write(VSync,c.WaitForVSync()); Write(Fill,c.ReduceFillrate());
        Write(AA,std::max(1,c.m_nAASamples)); Write(AAQ,0); Write(Blur,0); Write(Queue,0);
    }
};
}
