// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
// Only pool stationary Site19 lamp glows. Animated, attached and other
// env_sprite entities still use the stock class and replication.
static const char kLampMaterial[] = "scp/light_sprite.vmt";
static bool Site19PoolCandidate(CEntityMapData &data)
{
    if (Q_stricmp(STRING(gpGlobals->mapname), "rp_scp_site19")) return false;
    char v[MAPKEY_MAXLENGTH];
    if (!data.ExtractValue("model",v) || Q_stricmp(v,kLampMaterial)) return false;
    if (data.ExtractValue("parentname",v) && *v) return false;
    if (data.ExtractValue("framerate",v) && atof(v)!=0) return false;
    if (data.ExtractValue("renderfx",v) && atoi(v)!=0) return false;
    return data.ExtractValue("rendermode",v) && atoi(v)==9;
}

class CSiteLamp : public CServerOnlyPointEntity
{
public:
    DECLARE_CLASS(CSiteLamp,CServerOnlyPointEntity);
    DECLARE_DATADESC();
    bool enabled;
    float scale, glow;
    void Spawn() override;
    void OnRestore() override;
    void Show(inputdata_t &) { enabled=true; }
    void Hide(inputdata_t &) { enabled=false; }
    void Toggle(inputdata_t &) { enabled=!enabled; }
};
LINK_ENTITY_TO_CLASS(site19_lamp,CSiteLamp);
BEGIN_DATADESC(CSiteLamp)
    DEFINE_FIELD(enabled, FIELD_BOOLEAN),
    DEFINE_KEYFIELD(scale, FIELD_FLOAT, "scale"),
    DEFINE_KEYFIELD(glow, FIELD_FLOAT, "GlowProxySize"),
    DEFINE_INPUTFUNC(FIELD_VOID,"ShowSprite",Show),
    DEFINE_INPUTFUNC(FIELD_VOID,"HideSprite",Hide),
    DEFINE_INPUTFUNC(FIELD_VOID,"ToggleSprite",Toggle),
END_DATADESC()

class CSiteLampPool : public CAutoGameSystemPerFrame
{
    enum { CAP=32 };
    CUtlVector<CHandle<CSiteLamp> > lamps;
    CHandle<CSprite> slots[CAP];
    CHandle<CSiteLamp> owners[CAP];
    float next;
    bool reported;
public:
    CSiteLampPool():CAutoGameSystemPerFrame("Site19Lamps"),next(0),reported(false){}
    void Report()
    {
        if(!lamps.Count()) return;
        int enabled=0,visible=0,allocated=0;
        for(int i=0;i<lamps.Count();++i) if(lamps[i].Get() && lamps[i]->enabled) ++enabled;
        for(int i=0;i<CAP;++i) if(slots[i].Get())
        {
            ++allocated;
            if(slots[i]->IsOn()) ++visible;
        }
        Msg("[Site19] Lamps: %d, enabled: %d, visible: %d, allocated: %d/%d\n",
            lamps.Count(),enabled,visible,allocated,int(CAP));
    }
    void Register(CSiteLamp *lamp)
    {
        for(int i=0;i<lamps.Count();++i) if(lamps[i].Get()==lamp) return;
        lamps.AddToTail(CHandle<CSiteLamp>(lamp));
    }
    void LevelShutdownPostEntity() override
    {
        lamps.Purge();
        for(int i=0;i<CAP;++i){slots[i]=NULL; owners[i]=NULL;}
        next=0; reported=false;
    }
    void FrameUpdatePostEntityThink() override
    {
        if((!lamps.Count() && !reported) || (gpGlobals->curtime<next && next-gpGlobals->curtime<0.3f)) return;
        next=gpGlobals->curtime+0.25f;
        int live=0;
        for(int i=0;i<CAP;++i) if(slots[i].Get()) ++live;
        // Reserve slots for players, weapons and transient effects.
        const int budget=clamp(MAX_EDICTS-72-gEntList.NumberOfEdicts()+live,0,int(CAP));
        CSiteLamp *wanted[CAP]={};
        int count=0,players=0;
        for(int i=1;i<=gpGlobals->maxClients;++i)
            if(UTIL_PlayerByIndex(i)) ++players;
        // Give each connected player a share of the pool.
        for(int p=1;p<=gpGlobals->maxClients && count<budget;++p)
        {
            CBasePlayer *player=UTIL_PlayerByIndex(p);
            if(!player) continue;
            const int share=(budget-count+players-1)/players;
            --players;
            CSiteLamp *best[CAP]={};
            float dist[CAP];
            for(int j=0;j<share;++j) dist[j]=1024.0f*1024.0f;
            for(int i=lamps.Count()-1;i>=0;--i)
            {
                CSiteLamp *l=lamps[i].Get();
                if(!l){lamps.FastRemove(i);continue;}
                if(!l->enabled || l->IsMarkedForDeletion()) continue;
                float d=(l->GetAbsOrigin()-player->EyePosition()).LengthSqr();
                if(d>=dist[share-1]) continue;
                int j=0;
                while(j<count && wanted[j]!=l) ++j;
                if(j<count) continue;
                j=share-1;
                while(j>0 && d<dist[j-1]){dist[j]=dist[j-1];best[j]=best[j-1];--j;}
                dist[j]=d;best[j]=l;
            }
            for(int j=0;j<share && best[j];++j) wanted[count++]=best[j];
        }
        // Keep the same edict for glows which remain visible.
        bool keep[CAP]={};
        for(int i=0;i<CAP;++i) if(slots[i].Get())
        {
            for(int j=0;j<count;++j) if(wanted[j] && owners[i].Get()==wanted[j])
            { keep[i]=true; wanted[j]=NULL; break; }
        }
        int k=0;
        for(int i=0;i<CAP;++i)
        {
            if(keep[i]) continue;
            while(k<count && !wanted[k]) ++k;
            CSprite *sprite=slots[i].Get();
            if(k>=count)
            {
                if(sprite && live>budget){UTIL_Remove(sprite);slots[i]=NULL;--live;}
                else if(sprite && sprite->IsOn()) sprite->TurnOff();
                owners[i]=NULL;
                continue;
            }
            CSiteLamp *l=wanted[k++];
            if(!sprite)
            {
                if(gEntList.NumberOfEdicts()>=MAX_EDICTS-72) continue;
                sprite=CSprite::SpriteCreate(kLampMaterial,l->GetAbsOrigin(),false);
                if(!sprite) continue;
                sprite->SetAsTemporary();
                slots[i]=sprite;
                ++live;
            }
            owners[i]=l;
            sprite->SetAbsOrigin(l->GetAbsOrigin());
            sprite->AddEffects(EF_NOINTERP);
            const color32 c=l->GetRenderColor();
            sprite->SetTransparency(kRenderWorldGlow,c.r,c.g,c.b,c.a,kRenderFxNone);
            sprite->SetGlowProxySize(l->glow);
            sprite->SetScale(l->scale);
            sprite->TurnOn();
        }
        if(!reported && gpGlobals->curtime>2.0f && UTIL_PlayerByIndex(1))
        {
            Msg("[Site19] Lamps: %d, nearby: %d, edicts: %d/%d\n",lamps.Count(),count,gEntList.NumberOfEdicts(),MAX_EDICTS);
            reported=true;
        }
    }
};
static CSiteLampPool g_SiteLampPool;
void Site19ReportLamps() { g_SiteLampPool.Report(); }
void CSiteLamp::Spawn()
{
    // ParseMapData reads the original env_sprite key. Keep the factory
    // name so a saved game restores this server-only class correctly.
    SetClassname("site19_lamp");
    PrecacheModel(kLampMaterial);
    enabled=GetEntityName()==NULL_STRING || (GetSpawnFlags()&1);
    g_SiteLampPool.Register(this);
}
void CSiteLamp::OnRestore()
{
    BaseClass::OnRestore();
    g_SiteLampPool.Register(this);
}
