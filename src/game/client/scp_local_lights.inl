// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// The entity list survives the 32-slot engine dlight allocator. Fetch the
// current transforms each view so parenting, styles and I/O remain live.
extern void ScpEntityLamps(CUtlVector<dlight_t> &out);
static ConVar scp_grid_mode("scp_grid_mode","0",FCVAR_REPLICATED,"Global power mode");
static ConVar scp_grid_time("scp_grid_time","0",FCVAR_REPLICATED,"Power sequence start");
static ConVar scp_light_preview("scp_light_preview","0",0,"Mallet test client lighting, not archived");
static ConVar r_scp_dynamic_light("r_scp_dynamic_light","0",FCVAR_ARCHIVE,
    "DX11 per-pixel map and entity lights",true,0,true,1);
static ConVar r_scp_soft_shadows("r_scp_soft_shadows","1",FCVAR_ARCHIVE,"Dynamic soft shadow proxies",true,0,true,1);
static ConVar r_scp_contact("r_scp_contact","1",FCVAR_ARCHIVE,"Depth contact shadows",true,0,true,1);
static ConVar r_scp_ssgi("r_scp_ssgi","1",FCVAR_ARCHIVE,"Screen space colour bounce",true,0,true,1);
static ConVar r_scp_balance("r_scp_balance","1",FCVAR_ARCHIVE,"Balance overlapping lights",true,0,true,1);
static ConVar r_scp_light_stats("r_scp_light_stats","0",0,"Report selected DX11 lights once per second");
namespace ScpLocal
{
static CUtlVector<dworldlight_t> baked;
static char level[MAX_PATH];
static bool active=false, submitted=false;
static ScpLight fogLights[4];
struct RoomBounds { Vector origin,lo,hi; float radius,expiry; };
// Keep bounds across ranking changes. A new light can replace the oldest
// entry in its bucket without invalidating the other 95 visible lamps.
static RoomBounds rooms[128][4];
static RoomBounds &BoundsFor(const Vector &p,float radius) {
    unsigned hash=2166136261u;
    for(int k=0;k<3;k++)hash=(hash^unsigned(int(clamp(p[k],-65536.f,65536.f)*.25f)))*16777619u;
    auto &bucket=rooms[(hash^(hash>>12))&127];
    RoomBounds *oldest=&bucket[0];
    for(auto &r:bucket){
        if(r.radius==radius && r.origin==p)return r;
        if(!r.radius || r.expiry<oldest->expiry)oldest=&r;
    }
    return *oldest;
}
static void ClearBounds(){ for(auto &bucket:rooms)for(auto &r:bucket)r.radius=0; }
static void Load(const char *name) {
    if(!Q_stricmp(level,name)) return;
    baked.Purge();
    ClearBounds();
    Q_strncpy(level,name,sizeof(level));
    FileHandle_t f=filesystem->Open(name,"rb","GAME");
    if(!f) return;
    dheader_t header;
    const int size=filesystem->Size(f);
    if(filesystem->Read(&header,sizeof(header),f)==sizeof(header) && header.ident==IDBSPHEADER &&
       header.version>=MINBSPVERSION && header.version<=BSPVERSION) {
        const bool hdr=g_pMaterialSystemHardwareConfig->GetHDRType()!=HDR_TYPE_NONE;
        for(int i=0;i<2;++i) {
            const lump_t &l=header.lumps[(hdr!=(i!=0))?LUMP_WORLDLIGHTS_HDR:LUMP_WORLDLIGHTS];
            if(l.fileofs<0 || l.filelen<=0 || l.filelen>size || l.fileofs>size-l.filelen ||
                l.version || l.uncompressedSize || l.filelen%sizeof(dworldlight_t) ||
                l.filelen/sizeof(dworldlight_t)>MAX_MAP_WORLDLIGHTS) continue;
            baked.SetCount(l.filelen/sizeof(dworldlight_t));
            filesystem->Seek(f,l.fileofs,FILESYSTEM_SEEK_HEAD);
            if(filesystem->Read(baked.Base(),l.filelen,f)==l.filelen) break;
            baked.Purge();
        }
    }
    filesystem->Close(f);
}
struct Candidate {
    Vector pos,rgb,axis;
    float radius,inner,outer,rank,area;
    int flags;
};
static bool Brighter(const Candidate &a,const Candidate &b){return a.rank>b.rank;}
static float Style(int s) { return s>0&&s<MAX_LIGHTSTYLES?clamp(engine->LightStyleValue(s),0.f,4.f):1.f; }
static void Send(IScpLocalLights *api,const ScpLocalFrame &frame) {
    CMatRenderContextPtr ctx(materials);
    ctx->Flush(false);
    if(ICallQueue *q=ctx->GetCallQueue()) q->QueueCall(api,&IScpLocalLights::Submit,frame);
    else api->Submit(frame);
}
static IScpLocalLights *API() {
    CreateInterfaceFn factory=Sys_GetFactory("shaderapidx11.dll");
    return factory?(IScpLocalLights*)factory("ScpLocalLights002",NULL):NULL;
}
static void Reset(){
    if(submitted) { if(IScpLocalLights *api=API()) {ScpLocalFrame zero={}; Send(api,zero);} }
    submitted=active=false; ClearBounds();
}
static void Shutdown(){Reset();level[0]=0;baked.Purge();}
static void Begin(const CViewSetup &v) {
    const bool relight=r_scp_dynamic_light.GetBool() || scp_light_preview.GetBool();
    // Keep material highlights when the screen trace is disabled. In baked
    // mode only send nearby BSP lamps, leaving Source's own lights active.
    static ConVarRef reflections("r_scp_reflections",true);
    static ConVarRef hdr("r_hdr",true), ao("r_gtao_enable",true), aces("r_aces",true);
    const bool highlights=reflections.IsValid() && (reflections.GetFloat()<=0 ||
        (hdr.IsValid() && !hdr.GetBool()) || (ao.IsValid() && !ao.GetBool()) ||
        (!relight && aces.IsValid() && aces.GetFloat()<=0));
    if((!relight && !highlights) || !engine->IsInGame() || engine->IsLevelMainMenuBackground() ||
        building_cubemaps.GetBool() || v.m_bOrtho) { Reset(); return; }
    IScpLocalLights *api=API();
    if(!api) {active=false;return;}
    Load(engine->GetLevelName());
    ScpLocalFrame frame={};
    frame.enabled=relight?(highlights?2.f:1.f):0.f;
    const int powerMode=clamp(scp_grid_mode.GetInt(),0,3);
    const float seconds=MAX(0.f,gpGlobals->curtime-scp_grid_time.GetFloat());
    frame.effects[3]=float(powerMode);
    if(powerMode)frame.hasWorld=1;
    static CUtlVector<Candidate> pool;pool.RemoveAll();
    Vector view;AngleVectors(v.angles,&view);
    auto add=[&](Vector p,Vector rgb,float radius,Vector axis,float inner,float outer,int flags,float priority,float area=0.f){
        if(!p.IsValid()||!rgb.IsValid()||!axis.IsValid()||!IsFinite(radius)||radius<1||
           !IsFinite(inner)||!IsFinite(outer))return;
        const Vector delta=p-v.origin;
        const float dist=delta.Length();
        if(dist>radius+(relight?2200:640) || DotProduct(delta,view)<-radius-.4f*dist)return;
        const float peak=MAX(rgb.x,MAX(rgb.y,rgb.z));
        if(peak<.001f || !IsFinite(peak))return;
        Candidate c;
        c.area=area;c.pos=p;c.rgb=rgb;c.radius=radius;c.axis=axis;c.outer=outer;c.inner=inner;c.flags=flags;
        c.rank=priority*peak*radius/(64+dist);
        if(IsFinite(c.rank))pool.AddToTail(c);
    };
    for(int i=0;i<baked.Count();++i){
        const dworldlight_t &w=baked[i];
        if(w.type!=emit_point && w.type!=emit_spotlight && w.type!=emit_surface && w.type!=emit_quakelight) continue;
        if(!w.origin.IsValid()||!w.intensity.IsValid())continue;
        frame.hasWorld=1;
        if((w.origin-v.origin).LengthSqr()>3600.f*3600.f)continue;
        float peak=MAX(w.intensity.x,MAX(w.intensity.y,w.intensity.z));
        if(peak<=0)continue;
        float atten=w.constant_attn+128*w.linear_attn+16384*w.quadratic_attn;
        float e=peak/(atten>0?atten:16384.f);
        float power=clamp(sqrtf(e*1.9f),.05f,1.8f);
        if(!relight && (power<.2f || w.origin.z<v.origin.z-24.f))continue;
        Vector rgb=w.intensity*(power*Style(w.style)/peak);
        if(powerMode){
            if(powerMode==1)continue;
            // Emergency circuit for old maps without switchable fixtures.
            float phase=seconds-.32f*(abs(w.cluster%7));
            if(powerMode==2 || phase>=1.65f){
                if(w.type==emit_surface)continue;
                float pulse=(i%3==0?1.f:.44f)*(.66f+.32f*sinf(seconds*4.6f));
                rgb=Vector(1,.032f,.009f)*power*pulse;
            }else if(phase>=0 && (phase<.12f || phase>.26f))continue;
        }
        float radius=w.radius>0?MIN(w.radius,1350.f):clamp(410*sqrtf(power),120.f,740.f);
        bool cone=w.type==emit_spotlight||w.type==emit_surface;
        add(w.origin,rgb,radius,cone?w.normal:vec3_origin,w.type==emit_surface?.88f:w.stopdot,
            cone?w.stopdot2:-2.f,0,1,w.type==emit_surface?18.f:0.f);
    }
    static CUtlVector<dlight_t> lamps;lamps.RemoveAll();
    if(relight)ScpEntityLamps(lamps);
    int entities=lamps.Count();
    // A dynamic-only VMF may have white placeholder lightmaps. Avoid
    // changing exposure when the last switchable lamp is turned off.
    if(!baked.Count() && entities) frame.hasWorld=1;
    dlight_t *live[MAX_DLIGHTS];
    int count=relight?effects->CL_GetActiveDLights(live):0;
    for(int i=0;i<count;i++){
        const dlight_t &d=*live[i];
        if(d.radius<=0||d.die<gpGlobals->curtime||(d.flags&DLIGHT_DISPLACEMENT_MASK))continue;
        bool duplicate=false;
        for(int j=0;j<entities;++j)if(d.key==lamps[j].key||d.key==-lamps[j].key){duplicate=true;break;}
        if(!duplicate)lamps.AddToTail(d);
    }
    for(int i=0;i<lamps.Count();++i){
        const dlight_t &d=lamps[i];
        if((d.flags&3)==3 || d.radius<=0)continue;
        float intensity=clamp(ldexpf(1.f,clamp((int)d.color.exponent,-12,12))*.15f,.01f,3.f)*Style(d.style);
        Vector rgb=Vector(d.color.r,d.color.g,d.color.b)*(intensity/255.f);
        // Entity rendercolor is authored in display RGB.
        if(i<entities){
            rgb.x*=d.color.r/255.f;rgb.y*=d.color.g/255.f;rgb.z*=d.color.b/255.f;
        }
        bool spot=d.m_OuterAngle>0;
        add(d.origin,rgb,MIN(d.radius,2048.f),(spot||i<entities)?d.m_Direction:vec3_origin,
            spot?cosf(DEG2RAD(d.m_InnerAngle*.5f)):1,spot?cosf(DEG2RAD(d.m_OuterAngle*.5f)):-2.f,d.flags&3,2,i<entities?d.minlight:0.f);
    }
    C_BasePlayer *player=C_BasePlayer::GetLocalPlayer();
    if(relight&&player&&player->IsEffectActive(EF_DIMLIGHT))
        add(v.origin,Vector(1.3f,1.24f,1.12f),960,view,.994f,.941f,0,100);
    const int n=MIN(pool.Count(),(relight?int(ScpLocalFrame::Capacity):16));
    if(n)std::partial_sort(pool.Base(),pool.Base()+n,pool.Base()+pool.Count(),Brighter);
    frame.count=float(n);
    frame.shadows=relight && r_scp_soft_shadows.GetBool();
    frame.effects[0]=r_scp_contact.GetBool();
    frame.effects[1]=r_scp_ssgi.GetBool();
    frame.effects[2]=r_scp_balance.GetBool();
    frame.screen[0]=float(v.x); frame.screen[1]=float(v.y);
    frame.screen[2]=16.f/MAX(1,v.width); frame.screen[3]=9.f/MAX(1,v.height);
    memset(fogLights,0,sizeof(fogLights));
    VMatrix world,proj,clip,pixel;
    render->GetMatricesForView(v,&world,&proj,&clip,&pixel);
    int casterCount=0;
    if(n && frame.shadows){
        struct Body {Vector center,box;float score; bool actor;};
        static CUtlVector<Body> bodies;bodies.RemoveAll();
        for(C_BaseEntity *e=cl_entitylist->FirstBaseEntity();e;e=cl_entitylist->NextBaseEntity(e)){
            if(e->entindex()<=0||e->IsDormant()||!e->IsSolid()||!e->GetModel()||e->IsEffectActive(EF_NODRAW))continue;
            bool actor=e->IsPlayer()||e->IsNPC();
            if(!actor && e->GetMoveType()==MOVETYPE_NONE)continue;
            Vector a,b;e->CollisionProp()->WorldSpaceAABB(&a,&b);
            Body body;body.center=(a+b)*.5f;body.box=(b-a)*.5f;body.actor=actor;
            body.score=(body.center-v.origin).LengthSqr();
            if(body.score>900*900||body.box.LengthSqr()<36||body.box.LengthSqr()>300*300)continue;
            if(actor)body.score*=.4f;
            bodies.AddToTail(body);
        }
        casterCount=MIN(bodies.Count(),int(ScpLocalFrame::Casters));
        if(casterCount)std::partial_sort(bodies.Base(),bodies.Base()+casterCount,bodies.Base()+bodies.Count(),
          [](const Body &a,const Body &b){return a.score<b.score;});
        for(int j=0;j<casterCount;++j){
            auto &b=frame.blockers[j];const auto &body=bodies[j];
            for(int k=0;k<3;++k){b.center[k]=body.center[k];b.extent[k]=MAX(1.f,body.box[k]);}
            b.center[3]=body.actor?1.f:0.f;
        }
    }
    int fogCount=0, tileReferences=0;
    // Tile frustum planes also reject lights behind the eye. Normals point
    // inwards on the left/top sides; the right/bottom sides use their negative.
    Vector4D planes[2][17];
    for(int a=0;a<2;++a)for(int t=0;t<=(a?9:16);++t)
        for(int k=0;k<4;++k)planes[a][t][k]=(a?-1.f:1.f)*clip[a][k]+(1-2.f*t/(a?9:16))*clip[3][k];
    // For sphere tests, convert the world radius to each plane's units.
    float planeLength[2][17];
    for(int a=0;a<2;++a)for(int t=0;t<=(a?9:16);++t){
        const Vector4D &p=planes[a][t];
        planeLength[a][t]=sqrtf(p.x*p.x+p.y*p.y+p.z*p.z);
    }
    // The spare tile word packs 3 axes x 16 slabs x 3 light banks.
    // Clamp at both ends so distant geometry cannot lose any lights.
    const bool clustered=n>=10;
    if(clustered){
        for(int k=0;k<3;++k)frame.lights[0].extra[1+k]=v.origin[k];
        frame.lights[1].extra[1]=1;
    }
    for(int i=0;i<n;++i){
        const Candidate &c=pool[i];ScpLocalLamp &l=frame.lights[i];
        l.position[3]=c.radius;l.energy[3]=c.outer;l.axis[3]=c.inner;l.lo[3]=float(c.flags);
        l.hi[3]=c.area;
        if(relight && fogCount<4 && !(c.flags&1) && (c.pos-v.origin).LengthSqr()>1){
            ScpLight &f=fogLights[fogCount++];
            for(int k=0;k<3;++k){
                f.position[k]=c.pos[k];f.color[k]=c.rgb[k]*5.5f;f.attenuation[k]=c.axis[k];
            }
            f.position[3]=c.radius;f.attenuation[3]=c.outer;f.color[3]=c.inner;
        }
        unsigned blockers=0;
        if(i<12)for(int j=0;j<casterCount;++j){
            auto &b=frame.blockers[j];
            Vector d=c.pos-Vector(b.center[0],b.center[1],b.center[2]),extent(b.extent[0],b.extent[1],b.extent[2]);
            if(fabsf(d.x)<extent.x && fabsf(d.y)<extent.y && fabsf(d.z)<extent.z)continue;
            if(d.Length()<c.radius+extent.Length())blockers|=1u<<j;
        }
        l.extra[0]=float(blockers);
        // Refresh stationary room extents at 5 Hz. Moving lights cannot
        // reuse them. Stagger refresh to limit the cost of crowded views.
        RoomBounds &r=BoundsFor(c.pos,c.radius);
        bool refresh=r.radius!=c.radius || r.origin!=c.pos || r.expiry<=gpGlobals->curtime;
        if(refresh){
            r.radius=c.radius; r.origin=c.pos;
            r.expiry=gpGlobals->curtime+.16f+.002f*i;
        }
        for(int k=0;k<3;k++){
            l.position[k]=c.pos[k];l.energy[k]=c.rgb[k];l.axis[k]=c.axis[k];
            if(refresh)for(int sign=-1;sign<=1;sign+=2){
                Vector end=c.pos;end[k]+=sign*c.radius;
                trace_t hit;
                UTIL_TraceLine(c.pos,end,MASK_SOLID_BRUSHONLY,player,COLLISION_GROUP_NONE,&hit);
                (sign<0?r.lo:r.hi)[k]=hit.startsolid?end[k]:hit.endpos[k];
            }
            l.lo[k]=r.lo[k]; l.hi[k]=r.hi[k];
        }
        if(clustered)for(int k=0;k<3;k++){
            float scale=k==2?1.f/48.f:1.f/96.f;
            int begin=clamp(int((l.lo[k]-13-v.origin[k])*scale+8),0,15);
            int end=clamp(int((l.hi[k]+13-v.origin[k])*scale+8),0,15);
            for(int slab=begin;slab<=end;slab++)
                frame.tiles[k*48+slab*3+i/32][3]|=1u<<(i%32);
        }
        unsigned mask[2]={};
        for(int a=0;a<2;++a)for(int t=0;t<(a?9:16);++t){
            const Vector4D &left=planes[a][t], &right=planes[a][t+1];
            float x=left.w,y=-right.w;
            float sx=x+(c.radius+1)*planeLength[a][t];
            float sy=y+(c.radius+1)*planeLength[a][t+1];
            for(int k=0;k<3;++k){
                sx+=left[k]*c.pos[k];sy-=right[k]*c.pos[k];
                float lo=l.lo[k]-12,hi=l.hi[k]+12;
                x+=left[k]*(left[k]>0?hi:lo);
                y-=right[k]*(right[k]<0?hi:lo);
            }
            if(sx>=0&&sy>=0&&x>=0&&y>=0)mask[a]|=1u<<t;
        }
        for(int y=0;y<9;++y)if(mask[1]&(1u<<y))
            for(int x=0;x<16;++x)if(mask[0]&(1u<<x)){
                frame.tiles[16*y+x][i/32]|=1u<<(i%32);++tileReferences;
            }
    }
    Send(api,frame);submitted=true;active=relight;
    if(r_scp_light_stats.GetBool()){
        static float next=0;
        if(gpGlobals->realtime>=next){next=gpGlobals->realtime+1;
            Msg("DX11 lights: %d BSP, %d entities, %d selected of %d, %.1f per tile, %d casters, %d fog\n",baked.Count(),entities,n,pool.Count(),tileReferences/144.f,casterCount,fogCount);}
    }
}
}
bool ScpUsingLocalLights(){return ScpLocal::active;}
// ---> Chest-Software
