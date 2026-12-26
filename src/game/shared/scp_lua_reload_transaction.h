// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef SCP_LUA_RELOAD_TRANSACTION_H
#define SCP_LUA_RELOAD_TRANSACTION_H

#include "lua.hpp"

namespace SCPLuaReload
{
inline int Index(lua_State *state, int index)
{
    return index > 0 || index <= LUA_REGISTRYINDEX ? index : lua_gettop(state) + index + 1;
}

// Copies bindings, not the contents of arbitrary user-owned state tables.
inline int CopyTable(lua_State *state, int source, bool copyChildren = false)
{
    source = Index(state, source);
    lua_newtable(state);
    const int copy = lua_gettop(state);
    if (!lua_istable(state, source))
        return copy;

    lua_pushnil(state);
    while (lua_next(state, source))
    {
        lua_pushvalue(state, -2);
        if (copyChildren && lua_istable(state, -2))
            CopyTable(state, -2);
        else
            lua_pushvalue(state, -2);
        lua_rawset(state, copy);
        lua_pop(state, 1);
    }
    return copy;
}

inline void RestoreTable(lua_State *state, int target, int snapshot)
{
    target = Index(state, target);
    snapshot = Index(state, snapshot);
    lua_pushnil(state);
    while (lua_next(state, target))
    {
        lua_pop(state, 1);
        lua_pushvalue(state, -1);
        lua_pushnil(state);
        lua_rawset(state, target);
    }
    lua_pushnil(state);
    while (lua_next(state, snapshot))
    {
        lua_pushvalue(state, -2);
        lua_pushvalue(state, -2);
        lua_rawset(state, target);
        lua_pop(state, 1);
    }
}

inline int PushHookTable(lua_State *state)
{
    const int base = lua_gettop(state);
    lua_getglobal(state, "hook");
    if (lua_istable(state, -1))
    {
        lua_getfield(state, -1, "gethooks");
        if (lua_isfunction(state, -1) && lua_pcall(state, 0, 1, 0) == 0 && lua_istable(state, -1))
        {
            lua_remove(state, -2);
            return base + 1;
        }
    }
    lua_settop(state, base);
    lua_pushnil(state);
    return base + 1;
}

inline void DropOwnedHooks(lua_State *state, int hooks, int owned)
{
    if (!lua_istable(state, hooks) || !lua_istable(state, owned))
        return;

    lua_pushnil(state);
    while (lua_next(state, owned))
    {
        const int group = lua_gettop(state);
        lua_pushvalue(state, -2);
        lua_rawget(state, hooks);
        const int target = lua_gettop(state);
        if (lua_istable(state, group) && lua_istable(state, target))
        {
            lua_pushnil(state);
            while (lua_next(state, group))
            {
                lua_pushvalue(state, -2);
                lua_rawget(state, target);
                const bool stillOwned = lua_rawequal(state, -1, -2) != 0;
                lua_pop(state, 2);
                if (stillOwned)
                {
                    lua_pushvalue(state, -1);
                    lua_pushnil(state);
                    lua_rawset(state, target);
                }
            }
        }
        lua_pop(state, 2);
    }
}

inline int PushChangedHooks(lua_State *state, int hooks, int baseline)
{
    lua_newtable(state);
    const int owned = lua_gettop(state);
    if (!lua_istable(state, hooks))
        return owned;

    lua_pushnil(state);
    while (lua_next(state, hooks))
    {
        const int group = lua_gettop(state);
        if (lua_istable(state, group))
        {
            lua_pushvalue(state, -2);
            lua_rawget(state, baseline);
            const int previous = lua_gettop(state);
            lua_newtable(state);
            const int changes = lua_gettop(state);
            bool changed = false;
            lua_pushnil(state);
            while (lua_next(state, group))
            {
                if (lua_istable(state, previous))
                {
                    lua_pushvalue(state, -2);
                    lua_rawget(state, previous);
                }
                else
                    lua_pushnil(state);
                const bool same = lua_rawequal(state, -2, -1) != 0;
                lua_pop(state, 1);
                if (!same)
                {
                    lua_pushvalue(state, -2);
                    lua_pushvalue(state, -2);
                    lua_rawset(state, changes);
                    changed = true;
                }
                lua_pop(state, 1);
            }
            if (changed)
            {
                lua_pushvalue(state, group - 1);
                lua_pushvalue(state, changes);
                lua_rawset(state, owned);
            }
            lua_pop(state, 2);
        }
        lua_pop(state, 1);
    }
    return owned;
}

// The script runs on the game thread. Hooks and top-level bindings are restored
// on error. Engine calls and arbitrary mutations inside existing tables are not transactional.
class Transaction
{
public:
    Transaction(lua_State *state, int owned)
        : m_state(state), m_top(lua_gettop(state)), m_globals(CopyTable(state, LUA_GLOBALSINDEX))
    {
        lua_getglobal(state, "package");
        if (lua_istable(state, -1))
            lua_getfield(state, -1, "loaded");
        else
            lua_pushnil(state);
        m_loaded = lua_gettop(state);
        m_loadedSnapshot = CopyTable(state, m_loaded);
        m_hooks = PushHookTable(state);
        m_hookSnapshot = CopyTable(state, m_hooks, true);
        if (owned != LUA_NOREF)
            lua_rawgeti(state, LUA_REGISTRYINDEX, owned);
        else
            lua_pushnil(state);
        DropOwnedHooks(state, m_hooks, lua_gettop(state));
        lua_pop(state, 1);
        m_hookBaseline = CopyTable(state, m_hooks, true);
    }

    int Finish(bool success)
    {
        int result = LUA_NOREF;
        if (success)
        {
            PushChangedHooks(m_state, m_hooks, m_hookBaseline);
            result = luaL_ref(m_state, LUA_REGISTRYINDEX);
        }
        else
        {
            RestoreTable(m_state, LUA_GLOBALSINDEX, m_globals);
            if (lua_istable(m_state, m_loaded))
                RestoreTable(m_state, m_loaded, m_loadedSnapshot);
            if (lua_istable(m_state, m_hooks))
                RestoreTable(m_state, m_hooks, m_hookSnapshot);
        }
        lua_settop(m_state, m_top);
        return result;
    }

private:
    lua_State *m_state;
    int m_top, m_globals, m_loaded, m_loadedSnapshot, m_hooks, m_hookSnapshot, m_hookBaseline;
};
}

#endif // SCP_LUA_RELOAD_TRANSACTION_H
