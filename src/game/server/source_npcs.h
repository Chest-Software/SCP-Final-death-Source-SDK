// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#pragma once
#include "luamanager.h"
#include "lbaseentity_shared.h"
#include "ltakedamageinfo.h"

// A protected dispatch for all CAI subclasses. Never leave a result on the
// host stack (calls can be nested inside Lua Spawn or damage callbacks).
namespace SourceNPC {
void Open(lua_State *vm);
void Reset();
struct Call {
    int top;
    bool active;
    Call(CBaseEntity *actor, const char *event) : top(L ? lua_gettop(L) : 0), active(false) {
        if (!L || !g_bLuaInitialized || !lua_checkstack(L,24)) return;
        lua_getglobal(L,"_DispatchNPC");
        if (!lua_isfunction(L,-1)) return;
        lua_pushstring(L,actor->GetClassname());
        lua_pushstring(L,event);
        lua_pushentity(L,actor);
        active=true;
    }
    ~Call() { if (L) lua_settop(L,top); }
    Call &Arg(float v) { if(active) lua_pushnumber(L,v); return *this; }
    Call &Flag(bool v) { if(active) lua_pushboolean(L,v); return *this; }
    Call &Damage(const CTakeDamageInfo &v) {
        if(active) { CTakeDamageInfo copy(v); lua_pushdamageinfo(L,copy); }
        return *this;
    }
    bool Run(int results=1) {
        if(!active) return false;
        active=false;
        return !luasrc_pcall(L,lua_gettop(L)-top-1,results,0);
    }
    float Number(float fallback) {
        if(!Run() || !lua_isnumber(L,-1)) return fallback;
        float value=(float)lua_tonumber(L,-1);
        return IsFinite(value) ? value : fallback;
    }
};
}
// ---> Chest-Software
