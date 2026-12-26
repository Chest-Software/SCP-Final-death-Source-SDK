// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef SCP_LUA_RELOAD_RUNTIME_H
#define SCP_LUA_RELOAD_RUNTIME_H

#include "scp_lua_reload_transaction.h"

// The two game DLLs have separate instances of this watcher and Lua state.
namespace SCPLuaReload
{
constexpr int kMaxScriptBytes = 2 * 1024 * 1024;
constexpr int kMaxEntries = 256;
constexpr int kMaxDependencies = 128;
constexpr double kScanInterval = 0.5;

#ifdef CLIENT_DLL
constexpr const char *kRealm = "client";
#else
constexpr const char *kRealm = "server";
#endif

struct FileStamp
{
    uint64 hash = 0;
    int size = -1;

    bool operator!=(const FileStamp &other) const { return hash != other.hash || size != other.size; }
};

struct Source
{
    CUtlString path;
    FileStamp stamp;
};

struct Entry
{
    CUtlString path;
    CUtlVector<Source> files;
    CUtlString mode, modeDir, weapon;
    int ownedHooks = LUA_NOREF;
    int ownedDefinitions = LUA_NOREF;
    bool pending = false;
    uint64 pendingHash = 0;
};

static CUtlVector<Entry *> s_entries;
static char s_gameDir[MAX_PATH];
static char s_modeLuaDir[MAX_PATH];
static double s_nextScan = 0;
static int s_liveWeapons = LUA_NOREF;
static Entry *s_running = nullptr;
static CUtlVector<Source> s_read;

inline bool Enabled()
{
    return s_gameDir[0] != '\0';
}

inline void Reset()
{
    FOR_EACH_VEC(s_entries, idx)
        delete s_entries[idx];
    s_entries.Purge();
    s_read.Purge();
    s_running = nullptr;
    s_gameDir[0] = s_modeLuaDir[0] = '\0';
    s_nextScan = 0;
    s_liveWeapons = LUA_NOREF;
}

inline bool NormalPath(const char *input, char (&output)[MAX_PATH])
{
    if (!input || V_strlen(input) >= sizeof(output) || !V_IsAbsolutePath(input))
        return false;
    V_strncpy(output, input, sizeof(output));
    V_FixSlashes(output, '/');
    if ((output[0] == '/' && output[1] == '/') || !V_RemoveDotSlashes(output, '/'))
        return false;
    V_StripTrailingSlash(output);
    return true;
}

inline bool SamePath(const char *a, const char *b)
{
#ifdef _WIN32
    return V_stricmp(a, b) == 0;
#else
    return V_strcmp(a, b) == 0;
#endif
}

inline bool Below(const char *path, const char *root)
{
    const int len = V_strlen(root);
#ifdef _WIN32
    return len > 0 && !V_strnicmp(path, root, len) && path[len] == '/';
#else
    return len > 0 && !V_strncmp(path, root, len) && path[len] == '/';
#endif
}

inline void Configure(const char *gameDir)
{
    if (!gameDir || !gameDir[0])
        return;
    char absolute[MAX_PATH], path[MAX_PATH];
    V_MakeAbsolutePath(absolute, sizeof(absolute), gameDir);
    if (NormalPath(absolute, path))
        V_strncpy(s_gameDir, path, sizeof(s_gameDir));
}

inline void SetModeContent(const char *modeContent)
{
    s_modeLuaDir[0] = '\0';
    if (!Enabled() || !modeContent || !modeContent[0])
        return;
    char content[MAX_PATH];
    if (!NormalPath(modeContent, content) || !Below(content, s_gameDir))
        return;
    if (V_snprintf(s_modeLuaDir, sizeof(s_modeLuaDir), "%s/lua", content) >= sizeof(s_modeLuaDir))
        s_modeLuaDir[0] = '\0';
}

inline bool LuaSource(const char *path)
{
    return V_stricmp(V_GetFileExtensionSafe(path), "lua") == 0;
}

inline bool TrustedDependency(const char *path)
{
    if (!LuaSource(path) || !Below(path, s_gameDir) || V_strchr(path + V_strlen(s_gameDir), ':'))
        return false;
    char base[MAX_PATH];
    return (V_snprintf(base, sizeof(base), "%s/lua", s_gameDir) < sizeof(base) && Below(path, base)) ||
        Below(path, s_modeLuaDir);
}

inline bool EntryDirectory(const char *root, int slot, char (&output)[MAX_PATH])
{
    static const char *const paths[] = {
        "game/shared", "autorun",
#ifdef CLIENT_DLL
        "game/client", "autorun/client",
#else
        "game/server", "autorun/server",
#endif
    };
    return root[0] && slot >= 0 && slot < ARRAYSIZE(paths) &&
        V_snprintf(output, sizeof(output), "%s/%s", root, paths[slot]) < sizeof(output);
}

inline bool TrustedEntry(const char *path)
{
    if (!TrustedDependency(path))
        return false;
    char parent[MAX_PATH], base[MAX_PATH], directory[MAX_PATH];
    V_strncpy(parent, path, sizeof(parent));
    V_StripFilename(parent);
    if (V_snprintf(base, sizeof(base), "%s/lua", s_gameDir) >= sizeof(base))
        return false;
    for (int i = 0; i < 4; ++i)
        if ((EntryDirectory(base, i, directory) && SamePath(parent, directory)) ||
            (EntryDirectory(s_modeLuaDir, i, directory) && SamePath(parent, directory)))
            return true;
    return false;
}

// Contents rather than whole-second filesystem timestamps also catch same-size saves.
inline FileStamp ReadSource(const char *path, CUtlVector<char> &bytes)
{
    FileStamp result;
    FileHandle_t file = filesystem->Open(path, "rb", nullptr);
    if (!file)
        return result;
    const unsigned size = filesystem->Size(file);
    if (size <= kMaxScriptBytes)
    {
        bytes.SetCount(static_cast<int>(size));
        if (!size || filesystem->Read(bytes.Base(), static_cast<int>(size), file) == static_cast<int>(size))
        {
            result.size = static_cast<int>(size);
            result.hash = 14695981039346656037ull;
            FOR_EACH_VEC(bytes, i)
                result.hash = (result.hash ^ static_cast<unsigned char>(bytes[i])) * 1099511628211ull;
        }
    }
    filesystem->Close(file);
    return result;
}

inline bool Remember(CUtlVector<Source> &list, const char *path, FileStamp stamp)
{
    FOR_EACH_VEC(list, i)
        if (SamePath(list[i].path.Get(), path))
        {
            list[i].stamp = stamp;
            return true;
        }
    if (list.Count() >= kMaxDependencies)
        return false;
    const int i = list.AddToTail();
    list[i].path = path;
    list[i].stamp = stamp;
    return true;
}

inline int LoadWatched(lua_State *state, const char *path)
{
    CUtlVector<char> bytes;
    const FileStamp stamp = ReadSource(path, bytes);
    if (!Remember(s_read, path, stamp))
    {
        lua_pushliteral(state, "too many Lua include files for one reload entry");
        return LUA_ERRFILE;
    }
    if (stamp.size < 0)
    {
        lua_pushfstring(state, "cannot read %s (missing or larger than 2 MiB)", path);
        return LUA_ERRFILE;
    }
    if (stamp.size > 0 && bytes[0] == '\x1b')
    {
        lua_pushfstring(state, "expected Lua source text, not bytecode: %s", path);
        return LUA_ERRFILE;
    }
    char chunkName[MAX_PATH + 1];
    V_snprintf(chunkName, sizeof(chunkName), "@%s", path);
    const char *source = stamp.size ? bytes.Base() : "";
    int length = stamp.size;
    if (length && source[0] == '#') // match Lua 5.1's file loader for a shebang
    {
        while (length && *source != '\n')
        {
            ++source;
            --length;
        }
    }
    return luaL_loadbuffer(state, source, length, chunkName);
}

inline bool IsRunning(lua_State *state)
{
    return s_running && state == L;
}

inline int Include(lua_State *state, const char *caller, const char *relative)
{
    char folder[MAX_PATH], combined[MAX_PATH], path[MAX_PATH];
    if (!caller || caller[0] != '@' || !NormalPath(caller + 1, folder) || V_IsAbsolutePath(relative))
        return luaL_error(state, "invalid Lua include path");
    V_StripFilename(folder);
    if (V_snprintf(combined, sizeof(combined), "%s/%s", folder, relative) >= sizeof(combined) ||
        !NormalPath(combined, path) ||
        (!TrustedDependency(path) && !(LuaSource(path) && Below(path, s_running->modeDir.Get()))))
        return luaL_error(state, "Lua reload include is outside the local script roots: %s", relative);
    if (LoadWatched(state, path) != 0 || lua_pcall(state, 0, 0, 0) != 0)
        return lua_error(state);
    return 0;
}

inline Entry *Find(const char *path)
{
    FOR_EACH_VEC(s_entries, i)
        if (SamePath(path, s_entries[i]->path.Get()))
            return s_entries[i];
    return nullptr;
}

inline int PushRegisteredMode(lua_State *state, const char *name)
{
    const int base = lua_gettop(state);
    lua_getglobal(state, "gamemode");
    if (lua_istable(state, -1))
    {
        lua_getfield(state, -1, "get");
        if (lua_isfunction(state, -1))
        {
            lua_pushstring(state, name);
            if (lua_pcall(state, 1, 1, 0) == 0 && lua_istable(state, -1))
            {
                lua_remove(state, -2);
                return base + 1;
            }
        }
    }
    lua_settop(state, base);
    lua_pushnil(state);
    return base + 1;
}

inline int CaptureDefinitions(lua_State *state, const char *global, bool functionsOnly)
{
    const int base = lua_gettop(state);
    lua_getglobal(state, global);
    if (!lua_istable(state, -1))
    {
        lua_pop(state, 1);
        return LUA_NOREF;
    }

    lua_newtable(state);
    const int definitions = lua_gettop(state);
    lua_pushnil(state);
    while (lua_next(state, base + 1))
    {
        const int type = lua_type(state, -1);
        const char *name = lua_type(state, -2) == LUA_TSTRING ? lua_tostring(state, -2) : nullptr;
        if (name && V_strncmp(name, "__", 2) != 0 && V_strcmp(name, "BaseClass") != 0 &&
            (type == LUA_TFUNCTION || (!functionsOnly && (type == LUA_TNUMBER || type == LUA_TSTRING || type == LUA_TBOOLEAN))))
        {
            lua_pushvalue(state, -2);
            lua_pushvalue(state, -2);
            lua_rawset(state, definitions);
        }
        lua_pop(state, 1);
    }
    const int ref = luaL_ref(state, LUA_REGISTRYINDEX);
    lua_settop(state, base);
    return ref;
}

// Replace owned callbacks and unchanged scalars; don't reset game-time fields or tables.
inline void PatchMode(lua_State *state, int target, int previous, int next, int inherited)
{
    lua_pushnil(state);
    while (lua_next(state, previous))
    {
        lua_pushvalue(state, -2);
        lua_rawget(state, target);
        const bool stillOwned = lua_rawequal(state, -2, -1) != 0;
        lua_pop(state, 1);
        if (stillOwned)
        {
            lua_pushvalue(state, -2);
            lua_pushvalue(state, -1);
            lua_rawget(state, next);
            if (lua_isnil(state, -1) && (inherited != 0 && lua_istable(state, inherited)))
            {
                lua_pop(state, 1);
                lua_pushvalue(state, -1);
                lua_rawget(state, inherited);
            }
            lua_rawset(state, target);
        }
        lua_pop(state, 1);
    }

    lua_pushnil(state);
    while (lua_next(state, next))
    {
        lua_pushvalue(state, -2);
        lua_rawget(state, previous);
        const bool newKey = lua_isnil(state, -1);
        lua_pop(state, 1);
        if (newKey)
        {
            lua_pushvalue(state, -2);
            lua_rawget(state, target);
            if ((inherited != 0 && lua_istable(state, inherited)))
            {
                lua_pushvalue(state, -3);
                lua_rawget(state, inherited);
            }
            else
                lua_pushnil(state);
            const bool canSet = lua_isnil(state, -2) || lua_rawequal(state, -2, -1) != 0;
            lua_pop(state, 2);
            if (canSet)
            {
                lua_pushvalue(state, -2);
                lua_pushvalue(state, -2);
                lua_rawset(state, target);
            }
        }
        lua_pop(state, 1);
    }
}

inline void PatchRegisteredMode(lua_State *state, int target, int previous, int next)
{
    const int base = lua_gettop(state);
    if (previous != LUA_NOREF)
        lua_rawgeti(state, LUA_REGISTRYINDEX, previous);
    else
        lua_newtable(state);
    lua_rawgeti(state, LUA_REGISTRYINDEX, next);
    const int oldFields = base + 1, newFields = base + 2;
    lua_getfield(state, target, "BaseClass");
    const int inherited = base + 3;
    lua_getglobal(state, "_GAMEMODE");
    const int current = base + 4;
    if (lua_istable(state, current) && !lua_rawequal(state, current, target))
    {
        lua_getfield(state, current, "BaseClass");
        if (lua_rawequal(state, -1, target))
            PatchMode(state, current, oldFields, newFields, inherited);
        lua_pop(state, 1);
    }
    PatchMode(state, target, oldFields, newFields, inherited);
    lua_settop(state, base);
}

inline int PushWeaponDefinition(lua_State *state, const char *name, bool effective)
{
    const int base = lua_gettop(state);
    lua_getglobal(state, "weapon");
    if (lua_istable(state, -1))
    {
        lua_getfield(state, -1, effective ? "get" : "getweapons");
        if (lua_isfunction(state, -1))
        {
            if (effective)
                lua_pushstring(state, name);
            if (lua_pcall(state, effective ? 1 : 0, 1, 0) == 0 && lua_istable(state, -1))
            {
                if (!effective)
                {
                    lua_pushstring(state, name);
                    lua_rawget(state, -2);
                    lua_remove(state, -2);
                }
                lua_remove(state, -2);
                return base + 1;
            }
        }
    }
    lua_settop(state, base);
    lua_pushnil(state);
    return base + 1;
}

inline void RememberWeaponTable(lua_State *state, const char *name, int reference)
{
    if (!Enabled() || state != L || !name || !name[0] || reference < 0)
        return;

    if (s_liveWeapons == LUA_NOREF)
    {
        lua_newtable(state);
        lua_newtable(state);
        lua_pushliteral(state, "k");
        lua_setfield(state, -2, "__mode");
        lua_setmetatable(state, -2);
        s_liveWeapons = luaL_ref(state, LUA_REGISTRYINDEX);
    }
    lua_rawgeti(state, LUA_REGISTRYINDEX, s_liveWeapons);
    lua_rawgeti(state, LUA_REGISTRYINDEX, reference);
    if (lua_istable(state, -1))
    {
        lua_pushstring(state, name);
        lua_rawset(state, -3);
    }
    else
        lua_pop(state, 1);
    lua_pop(state, 1);
}

inline void PatchRegisteredWeapon(lua_State *state, int target, const char *name, int previous, int next)
{
    const int base = lua_gettop(state);
    if (previous != LUA_NOREF)
        lua_rawgeti(state, LUA_REGISTRYINDEX, previous);
    else
        lua_newtable(state);
    lua_rawgeti(state, LUA_REGISTRYINDEX, next);
    const int oldMethods = base + 1, newMethods = base + 2;
    lua_getfield(state, target, "__base");
    const char *baseName = lua_tostring(state, -1);
    int inherited = 0;
    if (baseName && V_strcmp(baseName, name) != 0)
        inherited = PushWeaponDefinition(state, baseName, true);

    if (s_liveWeapons != LUA_NOREF)
    {
        lua_rawgeti(state, LUA_REGISTRYINDEX, s_liveWeapons);
        const int instances = lua_gettop(state);
        lua_pushnil(state);
        while (lua_next(state, instances))
        {
            const char *className = lua_tostring(state, -1);
            if (className && V_stricmp(className, name) == 0)
                PatchMode(state, lua_gettop(state) - 1, oldMethods, newMethods, inherited);
            lua_pop(state, 1);
        }
    }
    // Never re-run factory registration or alter model/precaching fields mid-map.
    PatchMode(state, target, oldMethods, newMethods, 0);
    lua_settop(state, base);
}

inline bool Execute(lua_State *state, Entry &entry, bool announce, bool initialDefinition = false)
{
    s_read.RemoveAll();
    // Parse the entry before removing old hooks. A bad save can't interrupt them.
    const int status = LoadWatched(state, entry.path.Get());
    const int chunk = lua_gettop(state);
    bool ok = false;
    if (status == 0)
    {
        Transaction transaction(state, entry.ownedHooks);
        const bool modeEntry = !entry.mode.IsEmpty(), weaponEntry = !entry.weapon.IsEmpty();
        const bool patchMode = !initialDefinition && modeEntry;
        const bool patchWeapon = !initialDefinition && weaponEntry;
        const char *global = modeEntry ? "GM" : "SWEP";
        int registered = 0, prior = 0;
        if (patchMode || patchWeapon)
        {
            if (patchMode)
                registered = PushRegisteredMode(state, entry.mode.Get());
            else
                registered = PushWeaponDefinition(state, entry.weapon.Get(), false);

            lua_getglobal(state, global);
            prior = lua_gettop(state);
            lua_newtable(state);
            char folder[MAX_PATH];
            if (patchMode)
                V_snprintf(folder, sizeof(folder), "gamemodes\\%s", entry.mode.Get());
            else
            {
                V_snprintf(folder, sizeof(folder), "weapons\\%s", entry.weapon.Get());
                lua_pushliteral(state, LUA_BASE_WEAPON);
                lua_setfield(state, -2, "__base");
            }
            lua_pushstring(state, folder);
            lua_setfield(state, -2, "__folder");
            lua_setglobal(state, global);
        }

        if (!(patchMode || patchWeapon) || lua_istable(state, registered))
        {
            lua_pushvalue(state, chunk);
            s_running = &entry;
            ok = lua_pcall(state, 0, 0, 0) == 0;
            s_running = nullptr;
        }
        else
            lua_pushliteral(state, "the current gamemode or weapon is no longer registered");

        int newDefinitions = LUA_NOREF;
        if (ok && (modeEntry || weaponEntry))
        {
            newDefinitions = CaptureDefinitions(state, global, weaponEntry);
            if (newDefinitions == LUA_NOREF)
            {
                lua_pushliteral(state, "entry did not produce its GM/SWEP table");
                ok = false;
            }
            else if (patchMode || patchWeapon)
            {
                if (patchMode)
                    PatchRegisteredMode(state, registered, entry.ownedDefinitions, newDefinitions);
                else
                    PatchRegisteredWeapon(state, registered, entry.weapon.Get(), entry.ownedDefinitions, newDefinitions);
                lua_pushvalue(state, prior);
                lua_setglobal(state, global);
            }
        }
        if (!ok)
            Warning("[Lua reload/%s] kept previous code: %s\n", kRealm, lua_tostring(state, -1) ? lua_tostring(state, -1) : "script error");
        const int current = transaction.Finish(ok);
        if (ok)
        {
            luaL_unref(state, LUA_REGISTRYINDEX, entry.ownedHooks);
            entry.ownedHooks = current;
            luaL_unref(state, LUA_REGISTRYINDEX, entry.ownedDefinitions);
            entry.ownedDefinitions = newDefinitions;
        }
    }
    else
        Warning("[Lua reload/%s] kept previous code: %s\n", kRealm, lua_tostring(state, -1) ? lua_tostring(state, -1) : "script error");
    lua_pop(state, 1);

    // Keep failed dependencies too: fixing an error in an include retries its entry.
    if (ok)
        entry.files.Swap(s_read);
    else
        FOR_EACH_VEC(s_read, i)
            Remember(entry.files, s_read[i].path.Get(), s_read[i].stamp);
    entry.pending = false;
    if (ok && announce)
        Msg("[Lua reload/%s] %s\n", kRealm, entry.path.Get());
    return ok;
}

inline bool LoadEntry(lua_State *state, const char *fullPath, bool announce)
{
    char path[MAX_PATH];
    if (state != L || !Enabled() || !NormalPath(fullPath, path) || !TrustedEntry(path))
        return false;
    if (Find(path))
        return true;
    if (s_entries.Count() >= kMaxEntries)
        return false;
    Entry *entry = new Entry();
    entry->path = path;
    s_entries.AddToTail(entry);
    Execute(state, *entry, announce);
    return true;
}

inline int LoadGameMode(lua_State *state, const char *fullPath, const char *mode)
{
    char path[MAX_PATH], expected[MAX_PATH];
#ifdef CLIENT_DLL
    const char *entryName = "cl_init.lua";
#else
    const char *entryName = "init.lua";
#endif
    if (!Enabled() || state != L || !NormalPath(fullPath, path) ||
        V_snprintf(expected, sizeof(expected), "%s/gamemodes/%s/gamemode/%s", s_gameDir, mode, entryName) >= sizeof(expected) ||
        !SamePath(path, expected))
        return luasrc_dofile(state, fullPath);

    Entry *entry = Find(path);
    if (!entry)
    {
        if (s_entries.Count() >= kMaxEntries)
            return luasrc_dofile(state, fullPath);
        entry = new Entry();
        entry->path = path;
        entry->mode = mode;
        char directory[MAX_PATH];
        V_strncpy(directory, path, sizeof(directory));
        V_StripFilename(directory);
        entry->modeDir = directory;
        s_entries.AddToTail(entry);
    }
    return Execute(state, *entry, false, true) ? 0 : LUA_ERRRUN;
}

inline int LoadWeapon(lua_State *state, const char *fullPath, const char *className)
{
    char path[MAX_PATH], base[MAX_PATH], expected[MAX_PATH], directory[MAX_PATH];
    if (!Enabled() || state != L || !NormalPath(fullPath, path) || !TrustedDependency(path) ||
        V_snprintf(base, sizeof(base), "%s/lua", s_gameDir) >= sizeof(base))
        return luasrc_dofile(state, fullPath);

    V_strncpy(directory, path, sizeof(directory));
    V_StripFilename(directory);
    const bool local =
        (V_snprintf(expected, sizeof(expected), "%s/weapons/%s", base, className) < sizeof(expected) &&
         SamePath(expected, directory)) ||
        (s_modeLuaDir[0] &&
         V_snprintf(expected, sizeof(expected), "%s/weapons/%s", s_modeLuaDir, className) < sizeof(expected) &&
         SamePath(expected, directory));
    if (!local)
        return luasrc_dofile(state, fullPath);

    const int definition = PushWeaponDefinition(state, className, false);
    const bool alreadyRegistered = lua_istable(state, definition);
    lua_pop(state, 1);
    if (alreadyRegistered || s_entries.Count() >= kMaxEntries)
        return luasrc_dofile(state, fullPath);

    Entry *entry = Find(path);
    if (!entry)
    {
        entry = new Entry();
        entry->path = path;
        entry->weapon = className;
        s_entries.AddToTail(entry);
    }
    return Execute(state, *entry, false, true) ? 0 : LUA_ERRRUN;
}

inline void Discover(const char *directory, lua_State *state, bool announce = true)
{
    char pattern[MAX_PATH];
    if (V_snprintf(pattern, sizeof(pattern), "%s/*.lua", directory) >= sizeof(pattern))
        return;
    CUtlVector<CUtlString> files;
    FileFindHandle_t handle = FILESYSTEM_INVALID_FIND_HANDLE;
    for (const char *name = filesystem->FindFirstEx(pattern, nullptr, &handle); name; name = filesystem->FindNext(handle))
    {
        if (name[0] == '.' || filesystem->FindIsDirectory(handle))
            continue;
        char path[MAX_PATH];
        if (V_snprintf(path, sizeof(path), "%s/%s", directory, name) < sizeof(path))
            files.AddToTail(CUtlString(path));
    }
    if (handle != FILESYSTEM_INVALID_FIND_HANDLE)
        filesystem->FindClose(handle);
    files.Sort([](const CUtlString *a, const CUtlString *b) { return V_stricmp(a->Get(), b->Get()); });
    FOR_EACH_VEC(files, i)
        LoadEntry(state, files[i].Get(), announce);
}

inline void LoadBaseAutorun(lua_State *state)
{
    char base[MAX_PATH], directory[MAX_PATH];
    if (!Enabled() || V_snprintf(base, sizeof(base), "%s/lua", s_gameDir) >= sizeof(base))
        return;
    if (EntryDirectory(base, 1, directory))
        Discover(directory, state, false);
    if (EntryDirectory(base, 3, directory))
        Discover(directory, state, false);
}

inline void Update(lua_State *state)
{
    const double now = Plat_FloatTime();
    if (!Enabled() || !state || s_running || now < s_nextScan || lua_gettop(state) != 0)
        return;
    s_nextScan = now + kScanInterval;
    FOR_EACH_VEC(s_entries, i)
    {
        Entry &entry = *s_entries[i];
        bool changed = false;
        uint64 signature = 14695981039346656037ull;
        CUtlVector<Source> current;
        FOR_EACH_VEC(entry.files, j)
        {
            CUtlVector<char> bytes;
            const Source &old = entry.files[j];
            const FileStamp fresh = ReadSource(old.path.Get(), bytes);
            changed = changed || fresh != old.stamp;
            signature = (signature ^ fresh.hash ^ static_cast<uint64>(fresh.size)) * 1099511628211ull;
            Remember(current, old.path.Get(), fresh);
        }
        // Try only after the editor's saved version has been stable across two polls.
        if (changed && entry.pending && entry.pendingHash == signature)
        {
            entry.files.Swap(current);
            Execute(state, entry, true);
        }
        else
        {
            entry.pending = changed;
            entry.pendingHash = signature;
        }
    }
    char base[MAX_PATH], directory[MAX_PATH];
    if (V_snprintf(base, sizeof(base), "%s/lua", s_gameDir) >= sizeof(base))
        return;
    for (int i = 0; i < 4; ++i)
        if (EntryDirectory(base, i, directory))
            Discover(directory, state);
    for (int i = 0; i < 4; ++i)
        if (EntryDirectory(s_modeLuaDir, i, directory))
            Discover(directory, state);
}
}

#endif // SCP_LUA_RELOAD_RUNTIME_H
