// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
static ConVar r_grade_lut("r_grade_lut","",FCVAR_ARCHIVE,"LUT basename in luts/, @map uses map name");
static ConVar r_grade_amount("r_grade_amount","1",FCVAR_ARCHIVE,"LUT blend",true,0,true,1);
static ConVar r_blue_noise("r_blue_noise","0",FCVAR_ARCHIVE,"Static dither in SDR code steps",true,0,true,2);
static ConVar r_hdr("r_hdr","1",FCVAR_ARCHIVE,"0 SDR scene only, 1 use PBR highlight MRT in ACES (SDR output)",true,0,true,1);
static ConVar r_aces("r_aces","0",FCVAR_ARCHIVE,"ACES exposure multiplier, 0 bypass",true,0,true,8);
static IScpScreenFX *GradeFX() {
    CreateInterfaceFn factory=Sys_GetFactory("shaderapidx11.dll");
    return factory ? (IScpScreenFX*)factory("ScpScreenFX004",NULL) : NULL;
}
static void GradeScene(IMatRenderContext *ctx,int w,int h) {
    ScpGrade g={};
    g.width=w; g.height=h; g.aces=r_aces.GetFloat();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if(ScpLocal::active && !g.aces) g.aces=1.f;
    // ---> Chest-Software
    // Negative multiplier disables MRT recovery while keeping the v003 payload layout.
    if(!r_hdr.GetBool()) g.aces=-g.aces;
    g.dither=r_blue_noise.GetFloat();
    const char *name=r_grade_lut.GetString();
    char map[128];
    if(!Q_stricmp(name,"@map")) {
        Q_FileBase(engine->GetLevelName(),map,sizeof(map));
        name=map;
    }
    if(*name && !Q_strstr(name,"..") && !strchr(name,'/') && !strchr(name,'\\') && !strchr(name,':')) {
        Q_snprintf(g.path,sizeof(g.path),"%s/luts/%s.cube",engine->GetGameDirectory(),name);
        g.mix=r_grade_amount.GetFloat();
    }
    if(!g.aces && !g.dither && !g.mix) return;
    IScpScreenFX *fx=GradeFX();
    if(!fx) return;
    ctx->Flush(false);
    if(ICallQueue *q=ctx->GetCallQueue()) q->QueueCall(fx,&IScpScreenFX::Grade,g);
    else fx->Grade(g);
}
static ConVar r_framegen("r_framegen","0",FCVAR_ARCHIVE,"0 off, 1 classic, 2 Flux 2x, 4 Flux 4x");
static ConVar r_reflex("r_reflex","0",FCVAR_ARCHIVE,"0 off, 1 NVAPI markers, 2 low latency. Paused with software FG",true,0,true,2);
void SCPReflex(int stage) {
    static unsigned id=0;
    static int mode=0;
    static bool sampled=false,submitted=false;
    if(stage==0) {
        int prior=mode;
        submitted=false;
        mode=(r_framegen.GetBool() || !engine->IsInGame() || engine->IsDrawingLoadingImage() ||
              engine->IsLevelMainMenuBackground())?0:r_reflex.GetInt();
        ++id;
        sampled=false;
        if(!mode && !prior) return;
    } else if(!mode || submitted) return;
    IScpScreenFX *fx=GradeFX();
    if(!fx) return;
    if(stage==6) {
        if(sampled) return;
        sampled=true;
    }
    fx->Latency(stage,id,mode);
    if(stage==1) {
        submitted=true;
        sampled=true;
        CMatRenderContextPtr ctx(materials);
        if(ICallQueue *q=ctx->GetCallQueue()) q->QueueCall(fx,&IScpScreenFX::Latency,2,id,mode);
        else fx->Latency(2,id,mode);
    }
}
static ConVar r_bloom_pyramid("r_bloom_pyramid","1",FCVAR_ARCHIVE,"Linear multiscale bloom");
static ConVar r_gtao_enable("r_gtao_enable","1",FCVAR_ARCHIVE);
static ConVar r_gtao_quality("r_gtao_quality","2",FCVAR_ARCHIVE,"0..3",true,0,true,3);
static ConVar r_gtao_radius("r_gtao_radius","75",FCVAR_ARCHIVE,"Source units",true,1,true,512);
static ConVar r_gtao_intensity("r_gtao_intensity","0.75",FCVAR_ARCHIVE,"AO strength",true,0,true,2);
static ConVar r_gtao_falloff("r_gtao_falloff","0.48",FCVAR_ARCHIVE,"Start fading at this radius fraction",true,0,true,0.99f);
static ConVar r_gtao_halfres("r_gtao_halfres","1",FCVAR_ARCHIVE);
static ConVar r_gtao_temporal("r_gtao_temporal","0",FCVAR_ARCHIVE);
static ConVar r_gtao_debug("r_gtao_debug","0",0,"1 visibility, 2 depth, 3 view normals");
static ConVar r_volumetric_enable("r_volumetric_enable","1",FCVAR_ARCHIVE);
static ConVar r_volumetric_quality("r_volumetric_quality","2",FCVAR_ARCHIVE,"0 eighth, 1 quarter, 2 half (third with dynamic lights), 3 full",true,0,true,3);
static ConVar r_volumetric_steps("r_volumetric_steps","16",FCVAR_ARCHIVE,"8/16/32/64",true,8,true,64);
static ConVar r_volumetric_density("r_volumetric_density","0.000085",FCVAR_ARCHIVE,"Extinction per unit",true,0,true,0.1f);
static ConVar r_volumetric_distance("r_volumetric_distance","2400",FCVAR_ARCHIVE,"Source units",true,1,true,32768);
static ConVar r_volumetric_anisotropy("r_volumetric_anisotropy","0.48",FCVAR_ARCHIVE,"HG g",true,-0.95f,true,0.95f);
static ConVar r_volumetric_intensity("r_volumetric_intensity","1.15",FCVAR_ARCHIVE,"Scattering scale",true,0,true,16);
static ConVar r_volumetric_shadows("r_volumetric_shadows","1",FCVAR_ARCHIVE);
static ConVar r_volumetric_temporal("r_volumetric_temporal","0",FCVAR_ARCHIVE);
static ConVar r_volumetric_debug("r_volumetric_debug","0",0,"1 scattering, 2 transmittance");
static ConVar r_volumetric_height("r_volumetric_height","-1600",FCVAR_ARCHIVE,"Base plane Z");
static ConVar r_volumetric_decay("r_volumetric_decay","0.001",FCVAR_ARCHIVE,"Density decay above base",true,0,true,1);
static ConVar r_volumetric_lights("r_volumetric_lights","4",FCVAR_ARCHIVE,"Maximum local lights",true,0,true,4);
static ConVar r_screenfx_profile("r_screenfx_profile","0",FCVAR_ARCHIVE,"0 off, 1 console, 2 console + HUD",true,0,true,2);

static void ProfilePass(int tag) {
    if(!r_screenfx_profile.GetBool()) return;
    if(IScpScreenFX *fx=GradeFX()) {
        CMatRenderContextPtr ctx(materials);
        ctx->Flush(false);
        if(ICallQueue *q=ctx->GetCallQueue()) q->QueueCall(fx,&IScpScreenFX::Mark,tag);
        else fx->Mark(tag);
    }
}
static ConVar r_frame_pacing("r_frame_pacing","0",FCVAR_ARCHIVE,"DXGI queue depth one, or skip artificial FG sleep");
static ConVar r_dynamic_resolution("r_dynamic_resolution","0",FCVAR_ARCHIVE,"GPU-driven viewport scale",true,0,true,1);
static void LegacyDRS(IConVar *var,const char *,float) {
    r_dynamic_resolution.SetValue(static_cast<ConVar*>(var)->GetBool()?1:0);
}
static ConVar r_drs("r_drs","0",FCVAR_HIDDEN,"Deprecated, use r_dynamic_resolution",LegacyDRS);
static ConVar r_drs_load("r_drs_load","0.92",FCVAR_ARCHIVE,"Fraction of the real frame budget for GPU work",true,.5,true,1);
static ConVar r_drs_target("r_drs_target","60",FCVAR_ARCHIVE,"Real frames/sec",true,20,true,240);
static ConVar r_drs_min("r_drs_min","0.67",FCVAR_ARCHIVE,"Lower scale",true,.5,true,1);
static ConVar r_drs_max("r_drs_max","1",FCVAR_ARCHIVE,"Upper scale",true,.5,true,1);
float SCPViewportScale(float manual) {
    static float scale=1,filtered=0;
    static unsigned previous=0;
    static int hold=0,pressure=0;
    IScpScreenFX *fx=GradeFX();
    if(!fx) return manual;
    if(r_screenfx_profile.GetInt()==2) {
        ScpMetrics m={};
        if(fx->Metrics(&m)) {
            engine->Con_NPrintf(3,"DX11   %ux%u   MSAA %ux   VSync %u    %.1f FPS",m.width,m.height,m.samples,m.vsync,m.cpu>0?1000.f/m.cpu:0);
            engine->Con_NPrintf(4,"CPU %.2f   GPU %.2f   Present %.2f ms   variance %.2f ms^2",m.cpu,m.ms[ScpFrameGPU],m.present,m.variance);
            engine->Con_NPrintf(5,"VRAM %.0f / %.0f MiB   RT %u   draws %u   switches %u",m.vram,m.budget,m.targets,m.draws,m.switches);
            engine->Con_NPrintf(6,"Shadow %.2f   opaque %.2f   GTAO %.2f   fog %.2f   Bloom %.2f   grade %.2f",m.ms[ScpShadow],m.ms[ScpForward],m.ms[ScpAO],m.ms[ScpFog],m.ms[ScpBloomPass],m.ms[ScpTone]);
        }
    }
    bool dynamic=r_dynamic_resolution.GetBool() && mat_viewportupscale.GetBool() && !UseVR();
    unsigned packed=fx->Timing((r_screenfx_profile.GetBool()?1:0)|(dynamic?2:0)|(r_frame_pacing.GetBool()?(r_framegen.GetBool()?8:4):0));
    if(!dynamic) {
        scale=manual; previous=0; filtered=0; hold=pressure=0;
        return manual;
    }
    float upper=r_drs_max.GetFloat(),lower=MIN(upper,r_drs_min.GetFloat());
    scale=clamp(scale,lower,upper);
    if(!packed) { filtered=0; pressure=hold=0; previous=0; return scale; }
    if(previous==packed) return scale;
    previous=packed;
    float ms=(packed&0xfffff)*.001f;
    if(ms<=0 || ms>150) return scale;
    float target=1000.f*r_drs_load.GetFloat()/r_drs_target.GetFloat();
    if(hold>0) { --hold; return scale; }
    // Suppress isolated stalls and ignore old queued measurements after resize.
    ms=MIN(ms,2.f*target);
    filtered=filtered>0?filtered+.12f*(ms-filtered):ms;
    int direction=filtered>target*1.05f?-1:filtered<target*.85f?1:0;
    pressure=!direction?0:(pressure*direction<0?direction:pressure+direction);
    if(pressure<=-6 || pressure>=18) {
        scale=clamp(scale+direction/32.f,lower,upper);
        pressure=0; hold=24; filtered=target;
    }
    return scale;
}
static IScpScreenFX *ScreenFX()
{
    CreateInterfaceFn factory = Sys_GetFactory("shaderapidx11.dll");
    return factory ? (IScpScreenFX*)factory("ScpScreenFX002",NULL) : NULL;
}

bool SCPUsePyramid() { return r_bloom_pyramid.GetBool() && ScreenFX()!=NULL; }

// LDR maps bake most lamps into the lightmap. Scatter only bright
// surfaces through the existing pyramid instead of lifting every dark pixel.
static ConVar r_volumetric_glow("r_volumetric_glow","0.65",FCVAR_ARCHIVE,
    "Glow around bright surfaces in LDR fog (0 disables)",true,0,true,2);
float SCPAtmosphereGlow()
{
    if (!r_volumetric_enable.GetBool() || !r_bloom_pyramid.GetBool() ||
        r_gtao_debug.GetInt() || r_volumetric_debug.GetInt()) return 0.f;
    float scattering = r_volumetric_density.GetFloat() * r_volumetric_distance.GetFloat()
                     * r_volumetric_intensity.GetFloat();
    return r_volumetric_glow.GetFloat() * clamp(scattering * 4.f, 0.f, 1.f);
}

bool SCPBloom(IMatRenderContext *ctx,int w,int h,float strength)
{
    if (!r_bloom_pyramid.GetBool()) return false;
    IScpScreenFX *fx=ScreenFX();
    if (!fx) return false;
    float exposure=g_pMaterialSystemHardwareConfig->GetHDRType()==HDR_TYPE_NONE?1.f:ctx->GetToneMappingScaleLinear().x;
    ctx->Flush(false);
    if(ICallQueue *q=ctx->GetCallQueue()) q->QueueCall(fx,&IScpScreenFX::Bloom,w,h,strength,exposure);
    else fx->Bloom(w,h,strength,exposure);
    return true;
}

static void ReleaseScreenFX()
{
    IScpScreenFX *fx = ScreenFX();
    if (!fx) return;
    CMatRenderContextPtr ctx(materials);
    if (ICallQueue *q = ctx->GetCallQueue()) q->QueueCall(fx,&IScpScreenFX::ReleaseFX);
    else fx->ReleaseFX();
}

static ScpLight pendingSpot;
void SCPSetVolumeSpot(const FlashlightState_t *s)
{
    pendingSpot = ScpLight();
    if (!s || !r_volumetric_enable.GetBool()) return;
    for (int i=0;i<3;++i) {
        pendingSpot.position[i]=s->m_vecLightOrigin[i];
        pendingSpot.color[i]=s->m_Color[i];
    }
    pendingSpot.position[3]=s->m_FarZ;
    pendingSpot.attenuation[0]=s->m_fConstantAtten;
    pendingSpot.attenuation[1]=s->m_fLinearAtten;
    pendingSpot.attenuation[2]=s->m_fQuadraticAtten;
}

void SCPUnshadowedSpot(const FlashlightState_t &s,const VMatrix &texture)
{
    IScpScreenFX *fx=ScreenFX();
    if (!fx) return;
    SCPSetVolumeSpot(&s);
    ScpLight spot=pendingSpot;
    SCPSetVolumeSpot(NULL);
    // MatrixBuildPerspective returns UV coordinates. Undo its texture remap.
    memcpy(spot.clip,&texture[0][0],64);
    for(int i=0;i<4;i++) {
        spot.clip[i]=2*texture[0][i]-texture[3][i];
        spot.clip[4+i]=texture[3][i]-2*texture[1][i];
    }
    spot.attenuation[3]=1;
    CMatRenderContextPtr ctx(materials);
    if(ICallQueue *q=ctx->GetCallQueue()) q->QueueCall(fx,&IScpScreenFX::Capture,spot);
    else fx->Capture(spot);
}

static void DrawScreenFX(const CViewSetup &v)
{
    static bool active=false;
    if (!r_gtao_enable.GetBool() && !r_volumetric_enable.GetBool() && !r_framegen.GetBool()) {
        if (active) ReleaseScreenFX();
        active=false;
        return;
    }
    if (v.x || v.y || v.width<=0 || v.height<=0 || v.m_bOrtho || building_cubemaps.GetBool()) return;
    IScpScreenFX *fx=ScreenFX();
    if (!fx) return;
    active=true;
    VMatrix world,proj,clip,pixel,inv;
    render->GetMatricesForView(v,&world,&proj,&clip,&pixel);
    if (!MatrixInverseGeneral(clip,inv)) return;
    ScpFrame f={};
    memcpy(f.inverse,&inv[0][0],64);
    memcpy(f.clip,&clip[0][0],64);
    for(int i=0;i<3;i++) f.camera[i]=v.origin[i];
    f.camera[3]=v.zFar;
    f.viewport[0]=v.width; f.viewport[1]=v.height;
    f.viewport[2]=fabsf(proj[0][0]); f.viewport[3]=fabsf(proj[1][1]);
    f.ao[0]=r_gtao_radius.GetFloat(); f.ao[1]=r_gtao_intensity.GetFloat();
    f.ao[2]=r_gtao_falloff.GetFloat(); f.ao[3]=r_gtao_quality.GetInt();
    f.fog[0]=r_volumetric_density.GetFloat(); f.fog[1]=r_volumetric_distance.GetFloat();
    f.fog[2]=r_volumetric_anisotropy.GetFloat(); f.fog[3]=r_volumetric_intensity.GetFloat();
    f.height[0]=r_volumetric_height.GetFloat(); f.height[1]=r_volumetric_decay.GetFloat();
    int n=r_volumetric_steps.GetInt();
    f.height[2]=n<=8?8:n<=16?16:n<=32?32:64;
    f.height[3]=r_volumetric_shadows.GetBool();
    f.modes[0]=r_gtao_enable.GetBool()?(r_gtao_halfres.GetBool()?2:1):0;
    f.modes[1]=r_volumetric_enable.GetBool()?(8>>r_volumetric_quality.GetInt()):0;
    // Keep all ray steps and lights. Depth-aware reconstruction allows a
    // coarser volume grid on High. Full resolution remains available.
    if(ScpLocal::active && f.modes[1]==2 && r_volumetric_lights.GetInt()>0)
        f.modes[1]=3;
    f.modes[2]=f.modes[0]?r_gtao_debug.GetInt():0;
    f.modes[3]=f.modes[1]?r_volumetric_debug.GetInt():0;
    f.temporal[0]=r_gtao_temporal.GetBool(); f.temporal[1]=r_volumetric_temporal.GetBool();
    f.temporal[2]=r_volumetric_lights.GetInt(); f.temporal[3]=r_screenfx_profile.GetBool();
    if (f.modes[1]) {
        extern void SCPVolumeSun(float *,float *);
        SCPVolumeSun(f.sun,f.sunColor);
        extern void SCPSubmitUnshadowedSpots();
        if (f.temporal[2]>0) SCPSubmitUnshadowedSpots();
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(ScpLocal::active) memcpy(f.points,ScpLocal::fogLights,sizeof(f.points));
        else {
        // ---> Chest-Software
        dlight_t *list[MAX_DLIGHTS];
        int count=effects->CL_GetActiveDLights(list), used=0;
        for(int j=0;j<count && used<4;++j) {
            const dlight_t &d=*list[j];
            if (d.radius<=0 || (d.flags&DLIGHT_NO_WORLD_ILLUMINATION)) continue;
            ScpLight &l=f.points[used++];
            for(int k=0;k<3;++k) l.position[k]=d.origin[k];
            l.position[3]=d.radius;
            float scale=ldexpf(1.f,d.color.exponent)/255.f;
            l.color[0]=d.color.r*scale; l.color[1]=d.color.g*scale; l.color[2]=d.color.b*scale;
        }
        }
    }
    CMatRenderContextPtr ctx(materials);
    if (f.modes[1]) f.sunColor[3]=g_pMaterialSystemHardwareConfig->GetHDRType()==HDR_TYPE_NONE?1.f:ctx->GetToneMappingScaleLinear().x;
    ctx->Flush(false);
    if (ICallQueue *q=ctx->GetCallQueue()) q->QueueCall(fx,&IScpScreenFX::Draw,f);
    else fx->Draw(f);
}
