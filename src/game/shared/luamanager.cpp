//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose: Contains the implementation of Lua for scripting.
//
//===========================================================================//

#include "cbase.h"
#include "filesystem.h"
#ifndef CLIENT_DLL
#include "gameinterface.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "source_npcs.h"
// ---> Chest-Software
#endif
#include "steam/isteamfriends.h"
#include "networkstringtabledefs.h"
#ifndef CLIENT_DLL
#include "basescriptedtrigger.h"
#endif
#include "basescripted.h"
#include "hl2mp/weapon_hl2mpbase_scriptedweapon.h"
#include "luamanager.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "scp_gamemode_content.h"
#include "tier1/utlstring.h"
#ifdef CLIENT_DLL
#include "vgui_int.h"
namespace SourceUI { void Shutdown(lua_State *); }
#include "vgui_controls/Panel.h"
#endif
// ---> Chest-Software
#include "luasrclib.h"
#include "luacachefile.h"
#include "lconvar.h"
#include "licvar.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "scp_lua_reload_runtime.h"
// ---> Chest-Software

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
ConVar gamemode( "gamemode", "campaign", FCVAR_REPLICATED );
// ---> Chest-Software
static char contentSearchPath[MAX_PATH];
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
static char contentRelativePath[MAX_PATH];
// ---> Chest-Software

static void tag_error (lua_State *L, int narg, int tag) {
  luaL_typerror(L, narg, lua_typename(L, tag));
}


LUALIB_API int luaL_checkboolean (lua_State *L, int narg) {
  int d = lua_toboolean(L, narg);
  if (d == 0 && !lua_isboolean(L, narg))  /* avoid extra test when d is not 0 */
    tag_error(L, narg, LUA_TBOOLEAN);
  return d;
}


LUALIB_API int luaL_optboolean (lua_State *L, int narg,
                                              int def) {
  return luaL_opt(L, luaL_checkboolean, narg, def);
}


#ifdef CLIENT_DLL
lua_State *LGameUI;
#endif

lua_State *L;

// Lua system
bool g_bLuaInitialized;

static int luasrc_print (lua_State *L) {
  int n = lua_gettop(L);  /* number of arguments */
  int i;
  lua_getglobal(L, "tostring");
  for (i=1; i<=n; i++) {
    const char *s;
    lua_pushvalue(L, -1);  /* function to be called */
    lua_pushvalue(L, i);   /* value to print */
    lua_call(L, 1, 1);
    s = lua_tostring(L, -1);  /* get result */
    if (s == NULL)
      return luaL_error(L, LUA_QL("tostring") " must return a string to "
                           LUA_QL("print"));
    if (i>1) Msg("\t");
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    Msg("%s",s);
    // ---> Chest-Software
    lua_pop(L, 1);  /* pop result */
  }
  Msg("\n");
  return 0;
}


static int luasrc_type (lua_State *L) {
  luaL_checkany(L, 1);
  if (lua_getmetatable(L, 1)) {
    lua_pushstring(L, "__type");
	lua_rawget(L, -2);
	lua_remove(L, -2);
	if (!lua_isstring(L, -1))
	  lua_pop(L, 1);
	else
	  return 1;
  }
  lua_pushstring(L, luaL_typename(L, 1));
  return 1;
}


static int luasrc_include (lua_State *L) {
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  lua_Debug caller;
  if (!lua_getstack(L, 1, &caller) || !lua_getinfo(L, "S", &caller) || !caller.source || caller.source[0] != '@')
    return luaL_error(L, "include must be called from a Lua file");
  if (SCPLuaReload::IsRunning(L))
    return SCPLuaReload::Include(L, caller.source, luaL_checkstring(L, 1));
  int iLength = Q_strlen( caller.source );
  // ---> Chest-Software
  char source[MAX_PATH];
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  Q_StrRight( caller.source, iLength-1, source, sizeof( source ) );
  // ---> Chest-Software
  Q_StripFilename( source );
  char filename[MAX_PATH];
  Q_snprintf( filename, sizeof( filename ), "%s\\%s", source, luaL_checkstring(L, 1) );
  luasrc_dofile(L, filename);
  return 0;
}


static const luaL_Reg base_funcs[] = {
  {"print", luasrc_print},
  {"type", luasrc_type},
  {"include", luasrc_include},
  {NULL, NULL}
};


static void base_open (lua_State *L) {
  /* set global _R */
  lua_pushvalue(L, LUA_REGISTRYINDEX);
  lua_setglobal(L, "_R");
  /* open lib into global table */
  luaL_register(L, "_G", base_funcs);
  lua_pop(L, 1);
  /* set global _E */
  lua_newtable(L);
  lua_setglobal(L, "_E");
#ifdef CLIENT_DLL
  lua_pushboolean(L, 1);
  lua_setglobal(L, "_CLIENT");  /* set global _CLIENT */
#else
  lua_pushboolean(L, 1);
  lua_setglobal(L, "_GAME");  /* set global _GAME */
#endif
}


void luasrc_setmodulepaths(lua_State *L) {
  lua_getglobal(L, LUA_LOADLIBNAME);
#ifdef CLIENT_DLL
	const char *gamePath = engine->GetGameDirectory();
#else
	char gamePath[ 256 ];
	engine->GetGameDir( gamePath, 256 );
#endif

  //Andrew; set package.cpath.
  lua_getfield(L, -1, "cpath");
  //MAX_PATH + package.cpath:len();
  char lookupCPath[MAX_PATH+99];
  Q_snprintf( lookupCPath, sizeof( lookupCPath ), "%s\\%s;%s", gamePath,
#ifdef _WIN32
    LUA_PATH_MODULES "\\?.dll",
#elif _LINUX
    LUA_PATH_MODULES "\\?.so",
#endif
	luaL_checkstring(L, -1) );
  Q_strlower( lookupCPath );
  Q_FixSlashes( lookupCPath );
  lua_pop(L, 1);  /* pop result */
  lua_pushstring(L, lookupCPath);
  lua_setfield(L, -2, "cpath");

  //Andrew; set package.path.
  lua_getfield(L, -1, "path");
  //MAX_PATH + package.path:len();
  char lookupPath[MAX_PATH+197];
  Q_snprintf( lookupPath, sizeof( lookupPath ), "%s\\%s;%s", gamePath, LUA_PATH_MODULES "\\?.lua", luaL_checkstring(L, -1) );
  Q_strlower( lookupPath );
  Q_FixSlashes( lookupPath );
  lua_pop(L, 1);  /* pop result */
  lua_pushstring(L, lookupPath);
  lua_setfield(L, -2, "path");

  lua_pop(L, 1);  /* pop result */
}

#ifdef CLIENT_DLL
void luasrc_init_gameui (void) {
  LGameUI = luaL_newstate();

  luaL_openlibs(LGameUI);
  base_open(LGameUI);
  lua_pushboolean(LGameUI, 1);
  lua_setglobal(LGameUI, "_GAMEUI");  /* set global _GAMEUI */

  luasrc_setmodulepaths(LGameUI);

  lua_pushboolean(LGameUI,1);
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  lua_setglobal(LGameUI,"CLIENT");
  // ---> Chest-Software
  luaopen_ConCommand(LGameUI);
  luaopen_dbg(LGameUI);
  luaopen_engine(LGameUI);
  luaopen_enginevgui(LGameUI);
  luaopen_FCVAR(LGameUI);
  luaopen_KeyValues(LGameUI);
  luaopen_Panel(LGameUI);
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  luaopen_HFont(LGameUI);
  luaopen_FONTFLAG(LGameUI);
  // ---> Chest-Software
  luaopen_surface(LGameUI);
  luaopen_vgui(LGameUI);
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  lua_settop(LGameUI,0);
  // ---> Chest-Software
}

void luasrc_shutdown_gameui (void) {
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  SourceUI::Shutdown(LGameUI);
  // ---> Chest-Software
  ResetGameUIConCommandDatabase();

  lua_close(LGameUI);
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  LGameUI=nullptr;
  // ---> Chest-Software
}
#endif

void luasrc_init (void) {
  if (g_bLuaInitialized)
	  return;
  g_bLuaInitialized = true;

  L = lua_open();
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#ifdef CLIENT_DLL
  SCPLuaReload::Configure(engine->GetGameDirectory());
#else
  char gameDir[MAX_PATH];
  engine->GetGameDir(gameDir, sizeof(gameDir));
  SCPLuaReload::Configure(gameDir);
#endif
// ---> Chest-Software

  luaL_openlibs(L);
  base_open(L);
  lua_pushboolean(L,1);
#ifdef CLIENT_DLL
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  lua_setglobal(L,"CLIENT");
#else
  lua_setglobal(L,"SERVER");
#endif
  // ---> Chest-Software
  lcf_open(L);

  // Andrew; Someone set us up the path for great justice
  luasrc_setmodulepaths(L);

  luasrc_openlibs(L);
#ifndef CLIENT_DLL
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  SourceNPC::Open(L);
#endif
  // ---> Chest-Software
#ifdef CLIENT_DLL
  Msg("Client Lua initialized (" LUA_VERSION ")\n");
#else
  Msg("Server Lua initialized (" LUA_VERSION ")\n");
#endif

  
}

void luasrc_shutdown (void) {
  if (!g_bLuaInitialized)
	  return;

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#ifdef CLIENT_DLL
  SourceUI::Shutdown(L);
  vgui::Panel *roots[]={VGui_GetClientLuaRootPanel(),VGui_GetINGamePanel()};
  for(int i=0;i<2;++i) if(roots[i])
      while(roots[i]->GetChildCount()) roots[i]->GetChild(0)->DeletePanel();
#endif
// ---> Chest-Software
  g_bLuaInitialized = false;

  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  SCPUnmountGamemodeContent(filesystem,contentSearchPath);
  contentRelativePath[0]=0;
  // ---> Chest-Software

  ResetConCommandDatabase();

  RemoveGlobalChangeCallbacks();
  ResetConVarDatabase();

#ifndef CLIENT_DLL
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  SourceNPC::Reset();
  // ---> Chest-Software
  ResetTriggerFactoryDatabase();
#endif
  ResetEntityFactoryDatabase();
  ResetWeaponFactoryDatabase();

  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  SCPLuaReload::Reset();
  // ---> Chest-Software
  lcf_close(L);
  lua_close(L);
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  L=nullptr;
  // ---> Chest-Software
}

LUA_API int luasrc_dostring (lua_State *L, const char *string) {
  int iError = luaL_dostring(L, string);
  if (iError != 0) {
    Warning( "%s\n", lua_tostring(L, -1) );
    lua_pop(L, 1);
  }
  return iError;
}

LUA_API int luasrc_dofile (lua_State *L, const char *filename) {
  int iError = luaL_dofile(L, filename);
  if (iError != 0) {
    Warning( "%s\n", lua_tostring(L, -1) );
    lua_pop(L, 1);
  }
  return iError;
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
LUA_API void luasrc_dofolder(lua_State *state,const char *path)
{
    CUtlVector<CUtlString> files;
    char pattern[MAX_PATH]; V_snprintf(pattern,sizeof(pattern),"%s/*.lua",path);
    FileFindHandle_t find;
    for(const char *name=filesystem->FindFirstEx(pattern,"MOD",&find);name;name=filesystem->FindNext(find)) {
        if(name[0]=='.' || filesystem->FindIsDirectory(find)) continue;
        char relative[MAX_PATH],full[MAX_PATH];
        if(V_snprintf(relative,sizeof(relative),"%s/%s",path,name)>=sizeof(relative)) continue;
        if(!filesystem->RelativePathToFullPath(relative,"MOD",full,sizeof(full))) continue;
        bool duplicate=false;
        FOR_EACH_VEC(files,i) if(!V_stricmp(files[i].Get(),full)) duplicate=true;
        if(!duplicate) files.AddToTail(CUtlString(full));
    }
    filesystem->FindClose(find);
    files.Sort([](const CUtlString *a,const CUtlString *b){return V_stricmp(a->Get(),b->Get());});
    FOR_EACH_VEC(files, i)
    {
        const int top = lua_gettop(state);
        if (!SCPLuaReload::LoadEntry(state, files[i].Get(), false))
            luasrc_dofile(state, files[i].Get());
        lua_settop(state, top);
    }
}

void luasrc_UpdateReload()
{
    SCPLuaReload::Update(L);
}

void luasrc_TrackWeaponTable(lua_State *state, const char *className, int reference)
{
    SCPLuaReload::RememberWeaponTable(state, className, reference);
}

void luasrc_MountGamemodeContent(const char *id)
{
    contentRelativePath[0]=0;
#ifdef CLIENT_DLL
    const char *directory=engine->GetGameDirectory();
#else
    char directory[MAX_PATH]; engine->GetGameDir(directory,sizeof(directory));
#endif
    const bool mounted = SCPMountGamemodeContent(filesystem,directory,id,contentSearchPath,sizeof(contentSearchPath));
    SCPLuaReload::SetModeContent(contentSearchPath);
    if (!mounted) return;
    V_snprintf(contentRelativePath,sizeof(contentRelativePath),"gamemodes/%s/content/",id);
    lua_getglobal(L,"package");
    if(lua_istable(L,-1)) {
        lua_getfield(L,-1,"path");
        char paths[4096];
        V_snprintf(paths,sizeof(paths),"%s/lua/includes/modules/?.lua;%s/lua/?.lua;%s",contentSearchPath,contentSearchPath,lua_tostring(L,-1));
        V_FixSlashes(paths); lua_pop(L,1); lua_pushstring(L,paths); lua_setfield(L,-2,"path");
    }
    lua_pop(L,1);
}
static void LoadModeFolder(const char *folder)
{
    if(!contentRelativePath[0]) return;
    char path[MAX_PATH]; V_snprintf(path,sizeof(path),"%slua/%s",contentRelativePath,folder);
    luasrc_dofolder(L,path);
}
static void LoadModeContent()
{
    if(!contentRelativePath[0]) return;
    LoadModeFolder("includes/extensions");
    LoadModeFolder("includes/modules");
#ifdef CLIENT_DLL
    LoadModeFolder("vgui");
#else
    LoadModeFolder("npcs");
#endif
    luasrc_LoadWeapons(contentRelativePath);
#ifdef CLIENT_DLL
    if (gpGlobals->maxClients>1) {
        char cache[MAX_PATH]; V_snprintf(cache,sizeof(cache),LUA_PATH_CACHE "/%s",contentRelativePath);
        luasrc_LoadWeapons(cache);
    }
#endif
    luasrc_LoadEntities(contentRelativePath);
    LoadModeFolder("game/shared");
    LoadModeFolder("autorun");
#ifdef CLIENT_DLL
    LoadModeFolder("game/client");
    LoadModeFolder("autorun/client");
#else
    LoadModeFolder("game/server");
    LoadModeFolder("autorun/server");
#endif
// ---> Chest-Software
}

LUA_API int luasrc_pcall (lua_State *L, int nargs, int nresults, int errfunc) {
  int iError = lua_pcall(L, nargs, nresults, errfunc);
  if (iError != 0) {
	Warning( "%s\n", lua_tostring(L, -1) );
	lua_pop(L, 1);
  }
  return iError;
}

LUA_API void luasrc_print(lua_State *L, int narg) {
  lua_getglobal(L, "tostring");
  const char *s;
  lua_pushvalue(L, -1);  /* function to be called */
  lua_pushvalue(L, narg);   /* value to print */
  lua_call(L, 1, 1);
  s = lua_tostring(L, -1);  /* get result */
  Msg( " %d:\t%s\n", narg, s );
  lua_pop(L, 1);  /* pop result */
  lua_pop(L, 1);  /* pop function */
}

LUA_API void luasrc_dumpstack(lua_State *L) {
  int n = lua_gettop(L);  /* number of objects */
  int i;
  lua_getglobal(L, "tostring");
  for (i=1; i<=n; i++) {
	const char *s;
	lua_pushvalue(L, -1);  /* function to be called */
	lua_pushvalue(L, i);   /* value to print */
	lua_call(L, 1, 1);
	s = lua_tostring(L, -1);  /* get result */
	Msg( " %d:\t%s\n", i, s );
	lua_pop(L, 1);  /* pop result */
  }
  lua_pop(L, 1);  /* pop function */
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
static bool IsModeContentInBaseScan( const char *path, char *fullpath )
{
    if ( path[0] || !contentSearchPath[0] )
        return false;
    char mountedPrefix[MAX_PATH];
    V_snprintf( mountedPrefix, sizeof( mountedPrefix ), "%s/", contentSearchPath );
    V_FixSlashes( mountedPrefix, '/' );
    V_FixSlashes( fullpath, '/' );
    return !V_strnicmp( fullpath, mountedPrefix, V_strlen( mountedPrefix ) );
}
// ---> Chest-Software

void luasrc_LoadEntities (const char *path)
{
	FileFindHandle_t fh;

	if ( !path )
	{
		path = "";
	}

	char root[ MAX_PATH ] = { 0 };

	char filename[ MAX_PATH ] = { 0 };
	char fullpath[ MAX_PATH ] = { 0 };
	char className[ 255 ] = { 0 };

	Q_snprintf( root, sizeof( root ), "%s" LUA_PATH_ENTITIES "\\*", path );

	char const *fn = g_pFullFileSystem->FindFirstEx( root, "MOD", &fh );
	while ( fn )
	{
		// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
		if ( V_strlen(fn) >= sizeof(className) ) { fn=filesystem->FindNext(fh); continue; }
        Q_strncpy( className, fn, sizeof(className) );
		// ---> Chest-Software
		Q_strlower( className );
		if ( fn[0] != '.' )
		{
			if ( g_pFullFileSystem->FindIsDirectory( fh ) )
			{
#ifdef CLIENT_DLL
				Q_snprintf( filename, sizeof( filename ), "%s" LUA_PATH_ENTITIES "\\%s\\cl_init.lua", path, className );
#else
				Q_snprintf( filename, sizeof( filename ), "%s" LUA_PATH_ENTITIES "\\%s\\init.lua", path, className );
#endif
				if ( filesystem->FileExists( filename, "MOD" ) )
				{
					filesystem->RelativePathToFullPath( filename, "MOD", fullpath, sizeof( fullpath ) );
                    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                    if ( IsModeContentInBaseScan( path, fullpath ) )
                    {
                        fn = filesystem->FindNext( fh );
                        continue;
                    }
                    // ---> Chest-Software
					lua_newtable( L );
					char entDir[ MAX_PATH ];
					Q_snprintf( entDir, sizeof( entDir ), "entities\\%s", className );
					lua_pushstring( L, entDir );
					lua_setfield( L, -2, "__folder" );
					lua_pushstring( L, LUA_BASE_ENTITY_CLASS );
					lua_setfield( L, -2, "__base" );
					lua_pushstring( L, LUA_BASE_ENTITY_FACTORY );
					lua_setfield( L, -2, "__factory" );
					lua_setglobal( L, "ENT" );
					if ( luasrc_dofile( L, fullpath ) == 0 )
					{
						lua_getglobal( L, "entity" );
						if ( lua_istable( L, -1 ) )
						{
							lua_getfield( L, -1, "register" );
							if ( lua_isfunction( L, -1 ) )
							{
								lua_remove( L, -2 );
								lua_getglobal( L, "ENT" );
								lua_pushstring( L, className );
								luasrc_pcall( L, 2, 0, 0 );
								lua_getglobal( L, "ENT" );
								if ( lua_istable( L, -1 ) )
								{
									lua_getfield( L, -1, "__factory" );
									if ( lua_isstring( L, -1 ) )
									{
										const char *pszClassname = lua_tostring( L, -1 );
										if (Q_strcmp(pszClassname, "CBaseAnimating") == 0)
											RegisterScriptedEntity( className );
#ifndef CLIENT_DLL
										else if (Q_strcmp(pszClassname, "CBaseTrigger") == 0)
											RegisterScriptedTrigger( className );
#endif
									}
									lua_pop( L, 2 );
								}
								else
								{
									lua_pop( L, 1 );
								}
							}
							else
							{
								lua_pop( L, 2 );
							}
						}
						else
						{
							lua_pop( L, 1 );
						}
					}
					lua_pushnil( L );
					lua_setglobal( L, "ENT" );
				}
			}
		}

		fn = g_pFullFileSystem->FindNext( fh );
	}
	g_pFullFileSystem->FindClose( fh );
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
static bool SWEPModels(lua_State *state,int definition)
{
    lua_getfield(state,definition,"swep_config");
    const bool scripted=lua_istable(state,-1); lua_pop(state,1);
    if(!scripted) return true;
    const char *fields[]={"viewmodel","playermodel","hands_model","hands_rig_model"};
    for(int i=0;i<ARRAYSIZE(fields);++i) {
        lua_getfield(state,definition,fields[i]); const char *path=lua_tostring(state,-1);
        if(path && path[0]) {
            // Read only the common MDL header prefix, not the entire model.
            int header[41]={0};
            FileHandle_t file=filesystem->Open(path,"rb","GAME");
            int bytes=file ? filesystem->Read(header,sizeof(header),file) : 0;
            if(file) filesystem->Close(file);
            if(bytes!=sizeof(header) || memcmp(header,"IDST",4)!=0 || header[39]<0 || header[39]>MAXSTUDIOBONES) {
                Warning("SCP weapon rejected: unsupported or missing model %s (bones %d, maximum %d)\n",path,header[39],MAXSTUDIOBONES);
                lua_pop(state,1); return false;
            }
#ifndef CLIENT_DLL
            // In single player the weapon entity precaches its own view and
            // world models when spawned. Only hands need separate loading.
            if ( gpGlobals->maxClients > 1 || engine->IsDedicatedServer() ||
                 !V_stricmp( fields[i], "hands_model" ) || !V_stricmp( fields[i], "hands_rig_model" ) )
                CBaseEntity::PrecacheModel(path);
#endif
        }
        lua_pop(state,1);
    }
#ifndef CLIENT_DLL
    lua_getfield(state,definition,"resources");
    if (lua_istable(state,-1))
    {
        for (int n=1;n<=(int)lua_objlen(state,-1);++n)
        {
            lua_rawgeti(state,-1,n);
            const char *resource=lua_tostring(state,-1);
            bool sent=resource && luasrc_QueueClientFile(resource);
            lua_pop(state,1);
            if (!sent) { lua_pop(state,1); return false; }
        }
    }
    lua_pop(state,1);
#endif
    return true;
}
// ---> Chest-Software
void luasrc_LoadWeapons (const char *path)
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // The title scene has no scripted weapons. They are loaded again
    // during level initialization when entering a playable map.
#ifdef CLIENT_DLL
    if ( engine->IsLevelMainMenuBackground() )
#else
    if ( !engine->IsDedicatedServer() && FStrEq( STRING( gpGlobals->mapname ), "background_scp049" ) )
#endif
        return;
    // ---> Chest-Software

	FileFindHandle_t fh;

	if ( !path )
	{
		path = "";
	}

	char root[ MAX_PATH ] = { 0 };

	char filename[ MAX_PATH ] = { 0 };
	char fullpath[ MAX_PATH ] = { 0 };
	char className[ MAX_WEAPON_STRING ] = { 0 };

	Q_snprintf( root, sizeof( root ), "%s" LUA_PATH_WEAPONS "\\*", path );

	char const *fn = g_pFullFileSystem->FindFirstEx( root, "MOD", &fh );
	while ( fn )
	{
		// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
		if ( V_strlen(fn) >= sizeof(className) ) { fn=filesystem->FindNext(fh); continue; }
        Q_strncpy( className, fn, sizeof(className) );
		// ---> Chest-Software
		Q_strlower( className );
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        // c_deagle.mdl crashes StudioRender during level precache.
        // Skip the definition before Lua registers its models on either side.
        if ( !V_stricmp( className, "scp_deagle" ) )
        {
            fn = g_pFullFileSystem->FindNext( fh );
            continue;
        }
        // ---> Chest-Software
		if ( fn[0] != '.' )
		{
			if ( g_pFullFileSystem->FindIsDirectory( fh ) )
			{
#ifdef CLIENT_DLL
				Q_snprintf( filename, sizeof( filename ), "%s" LUA_PATH_WEAPONS "\\%s\\cl_init.lua", path, className );
#else
				Q_snprintf( filename, sizeof( filename ), "%s" LUA_PATH_WEAPONS "\\%s\\init.lua", path, className );
#endif
				// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
				if(!filesystem->FileExists(filename,"MOD"))
                    Q_snprintf(filename,sizeof(filename),"%s" LUA_PATH_WEAPONS "\\%s\\shared.lua",path,className);
				// ---> Chest-Software
				if ( filesystem->FileExists( filename, "MOD" ) )
				{
					filesystem->RelativePathToFullPath( filename, "MOD", fullpath, sizeof( fullpath ) );
                    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                    if ( IsModeContentInBaseScan( path, fullpath ) )
                    {
                        fn = filesystem->FindNext( fh );
                        continue;
                    }
                    // ---> Chest-Software
					lua_newtable( L );
					char entDir[ MAX_PATH ];
					Q_snprintf( entDir, sizeof( entDir ), "weapons\\%s", className );
					lua_pushstring( L, entDir );
					lua_setfield( L, -2, "__folder" );
					lua_pushstring( L, LUA_BASE_WEAPON );
					lua_setfield( L, -2, "__base" );
					lua_setglobal( L, "SWEP" );
					// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
					if ( SCPLuaReload::LoadWeapon( L, fullpath, className ) == 0 )
					{
                        lua_getglobal(L,"SWEP");
                        bool valid=SWEPModels(L,lua_gettop(L));
#ifndef CLIENT_DLL
                        lua_getfield(L,-1,"swep_config"); bool scripted=lua_istable(L,-1); lua_pop(L,1);
                        if (valid && scripted) valid=luasrc_QueueClientFile(filename);
#endif
                        lua_pop(L,1);
                        if(!valid) { lua_pushnil(L); lua_setglobal(L,"SWEP"); fn=filesystem->FindNext(fh); continue; }
					// ---> Chest-Software
						lua_getglobal( L, "weapon" );
						if ( lua_istable( L, -1 ) )
						{
							lua_getfield( L, -1, "register" );
							if ( lua_isfunction( L, -1 ) )
							{
								lua_remove( L, -2 );
								lua_getglobal( L, "SWEP" );
								lua_pushstring( L, className );
								luasrc_pcall( L, 2, 0, 0 );
								RegisterScriptedWeapon( className );
							}
							else
							{
								lua_pop( L, 2 );
							}
						}
						else
						{
							lua_pop( L, 1 );
						}
					}
					lua_pushnil( L );
					lua_setglobal( L, "SWEP" );
				}
			}
		}

		fn = g_pFullFileSystem->FindNext( fh );
	}
	g_pFullFileSystem->FindClose( fh );
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Resolve inheritance only after the reload transaction has completed.
// Each parent is loaded under its own script root and never mounts its assets.
static bool LoadModeDefinition(const char *gamemode, const char **chain, int depth) {
  if(!SCPGamemodeIdentifier(gamemode) || depth>=16) return false;
  for(int i=0;i<depth;++i)
      if(!V_stricmp(chain[i],gamemode)) {
          Warning("Circular gamemode inheritance at %s\n",gamemode);
// ---> Chest-Software
          return false;
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      }
  chain[depth]=gamemode;
  SCPLuaReload::PushRegisteredMode(L,gamemode);
  const bool loaded=lua_istable(L,-1);
      // ---> Chest-Software
  lua_pop(L,1);
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  if(loaded) return true;
  // ---> Chest-Software
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  if(!SCPGamemodeIdentifier(gamemode)) return false;
  // ---> Chest-Software
  lua_newtable(L);
  lua_pushstring(L, "__folder");
  char gamemodepath[MAX_PATH];
  Q_snprintf( gamemodepath, sizeof( gamemodepath ), "gamemodes\\%s", gamemode );
  lua_pushstring(L, gamemodepath);
  lua_settable(L, -3);
  lua_setglobal(L, "GM");
  char filename[MAX_PATH];
  char fullpath[MAX_PATH];
#ifdef CLIENT_DLL
  Q_snprintf( filename, sizeof( filename ), "%s\\gamemode\\cl_init.lua", gamemodepath );
#else
  Q_snprintf( filename, sizeof( filename ), "%s\\gamemode\\init.lua", gamemodepath );
#endif
  if ( filesystem->FileExists( filename, "MOD" ) )
  {
    filesystem->RelativePathToFullPath( filename, "MOD", fullpath, sizeof( fullpath ) );
	// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
	if (SCPLuaReload::LoadGameMode(L, fullpath, gamemode) == 0) {
	// ---> Chest-Software
      lua_getglobal(L,"GM");
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      if(!lua_istable(L,-1)) { lua_pop(L,1); return false; }
      lua_getfield(L,-1,"__base");
      if(!lua_isnil(L,-1)) {
          const char *name=lua_tostring(L,-1);
          if(!SCPGamemodeIdentifier(name)) {
      // ---> Chest-Software
              lua_pop(L,2);
              // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
              lua_pushnil(L); lua_setglobal(L,"GM");
              // ---> Chest-Software
              return false;
          // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
          }
          char parent[64]; V_strncpy(parent,name,sizeof(parent));
          // ---> Chest-Software
          lua_pop(L,1);
          // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
          const int child=luaL_ref(L,LUA_REGISTRYINDEX);
          bool ok=LoadModeDefinition(parent,chain,depth+1);
          if(ok) lua_rawgeti(L,LUA_REGISTRYINDEX,child); else lua_pushnil(L);
          // ---> Chest-Software
          lua_setglobal(L,"GM");
          // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
          luaL_unref(L,LUA_REGISTRYINDEX,child);
          if(!ok) { Warning("Could not load base %s for %s\n",parent,gamemode); return false; }
      } else lua_pop(L,2);
          // ---> Chest-Software
	  lua_getglobal(L, "gamemode");
	  lua_getfield(L, -1, "register");
	  lua_remove(L, -2);
	  lua_getglobal(L, "GM");
	  lua_pushstring(L, gamemode);
	  lua_getfield(L, -2, "__base");
	  if (lua_isnoneornil(L, -1) && Q_strcmp(gamemode, LUA_BASE_GAMEMODE) != 0) {
	    lua_pop(L, 1);
		lua_pushstring(L, LUA_BASE_GAMEMODE);
	  }
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      const bool registered=luasrc_pcall(L,3,0,0)==0;
      // ---> Chest-Software
	  lua_pushnil(L);
	  lua_setglobal(L, "GM");
	  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
	  return registered;
	  // ---> Chest-Software
	}
	else
	{
	  lua_pushnil(L);
	  lua_setglobal(L, "GM");
	  Warning( "ERROR: Attempted to load an invalid gamemode!\n" );
	  return false;
	}
  }
  else
  {
    lua_pushnil(L);
	lua_setglobal(L, "GM");
	Warning( "ERROR: Attempted to load an invalid gamemode!\n" );
    return false;
  }
}

bool luasrc_LoadGamemode(const char *gamemode) {
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    const char *chain[16];
    int top=lua_gettop(L);
    bool ok=LoadModeDefinition(gamemode,chain,0);
    lua_settop(L,top);
    return ok;
}
    // ---> Chest-Software

bool luasrc_SetGamemode (const char *gamemode) {
  // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
  if(!SCPGamemodeIdentifier(gamemode)) return false;
  // ---> Chest-Software
  lua_getglobal(L, "gamemode");
  if (lua_istable(L, -1)) {
    lua_getfield(L, -1, "get");
	if (lua_isfunction(L, -1)) {
	  lua_remove(L, -2);
	  lua_pushstring(L, gamemode);
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      if(luasrc_pcall(L,1,1,0)!=0) return false;
      if(!lua_istable(L,-1)) {
      // ---> Chest-Software
          lua_pop(L,1);
          // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
          Warning("Gamemode '%s' not registered, switching to base rules.\n",gamemode);
          SCPLuaReload::PushRegisteredMode(L,LUA_BASE_GAMEMODE);
          if(!lua_istable(L,-1)) { lua_pop(L,1); return false; }
      }
      lua_pushvalue(L,-1); lua_setglobal(L,"GAMEMODE");
          // ---> Chest-Software
	  lua_setglobal(L, "_GAMEMODE");
      // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
      SCPLuaReload::LoadBaseAutorun(L);
      LoadModeContent();
      // ---> Chest-Software
	  BEGIN_LUA_CALL_HOOK("Initialize");
	  END_LUA_CALL_HOOK(0,0);
	  return true;
	}
	else
	{
	  lua_pop(L, 2);
	  Warning( "ERROR: Failed to set gamemode!\n" );
	  return false;
	}
  }
  else
  {
    lua_pop(L, 1);
	Warning( "ERROR: Failed to load gamemode module!\n" );
	return false;
  }
}

#ifdef LUA_SDK
#ifdef CLIENT_DLL
	CON_COMMAND( lua_dostring_cl, "Run a Lua string" )
	{
		if ( !g_bLuaInitialized )
			return;

		if ( args.ArgC() == 1 )
		{
			Msg( "Usage: lua_dostring_cl <string>\n" );
			return;
		}

		int status = luasrc_dostring( L, args.ArgS() );
		if (status == 0 && lua_gettop(L) > 0) {  /* any result to print? */
		  lua_getglobal(L, "print");
		  lua_insert(L, 1);
		  if (lua_pcall(L, lua_gettop(L)-1, 0, 0) != 0)
			Warning("%s", lua_pushfstring(L,
							  "error calling " LUA_QL("print") " (%s)",
							  lua_tostring(L, -1)));
		}
		lua_settop(L, 0);  /* clear stack */
	}
#else
	CON_COMMAND( lua_dostring, "Run a Lua string" )
	{
		if ( !g_bLuaInitialized )
			return;

		if ( !UTIL_IsCommandIssuedByServerAdmin() )
			return;

		if ( args.ArgC() == 1 )
		{
			Msg( "Usage: lua_dostring <string>\n" );
			return;
		}

		int status = luasrc_dostring( L, args.ArgS() );
		if (status == 0 && lua_gettop(L) > 0) {  /* any result to print? */
		  lua_getglobal(L, "print");
		  lua_insert(L, 1);
		  if (lua_pcall(L, lua_gettop(L)-1, 0, 0) != 0)
			Warning("%s", lua_pushfstring(L,
							  "error calling " LUA_QL("print") " (%s)",
							  lua_tostring(L, -1)));
		}
		lua_settop(L, 0);  /* clear stack */
	}
#endif

static int DoFileCompletion( const char *partial, char commands[ COMMAND_COMPLETION_MAXITEMS ][ COMMAND_COMPLETION_ITEM_LENGTH ] )
{
	int current = 0;

#ifdef CLIENT_DLL
	const char *cmdname = "lua_dofile_cl";
#else
	const char *cmdname = "lua_dofile";
#endif
	char *substring = NULL;
	int substringLen = 0;
	if ( Q_strstr( partial, cmdname ) && strlen(partial) > strlen(cmdname) + 1 )
	{
		substring = (char *)partial + strlen( cmdname ) + 1;
		substringLen = strlen(substring);
	}
	
	FileFindHandle_t fh;

	char WildCard[ MAX_PATH ] = { 0 };
	if ( substring == NULL )
		substring = "";
	Q_snprintf( WildCard, sizeof( WildCard ), LUA_ROOT "\\%s*", substring );
	Q_FixSlashes( WildCard );
	char const *fn = g_pFullFileSystem->FindFirstEx( WildCard, "MOD", &fh );
	while ( fn && current < COMMAND_COMPLETION_MAXITEMS )
	{
		if ( fn[0] != '.' )
		{
			char filename[ MAX_PATH ] = { 0 };
			Q_snprintf( filename, sizeof( filename ), LUA_ROOT "\\%s\\%s", substring, fn );
			Q_FixSlashes( filename );
			if ( filesystem->FileExists( filename, "MOD" ) )
			{
				Q_snprintf( commands[ current ], sizeof( commands[ current ] ), "%s %s%s", cmdname, substring, fn );
				current++;
			}
		}

		fn = g_pFullFileSystem->FindNext( fh );
	}
	g_pFullFileSystem->FindClose( fh );

	return current;
}

#ifdef CLIENT_DLL
	CON_COMMAND_F_COMPLETION( lua_dofile_cl, "Load and run a Lua file", 0, DoFileCompletion )
	{
		if ( !g_bLuaInitialized )
			return;

		if ( args.ArgC() == 1 )
		{
			Msg( "Usage: lua_dofile_cl <filename>\n" );
			return;
		}

		char fullpath[ 512 ] = { 0 };
		char filename[ 256 ] = { 0 };
		Q_snprintf( filename, sizeof( filename ), LUA_ROOT "\\%s", args.ArgS() );
		Q_strlower( filename );
		Q_FixSlashes( filename );
		if ( filesystem->FileExists( filename, "MOD" ) )
		{
			filesystem->RelativePathToFullPath( filename, "MOD", fullpath, sizeof( fullpath ) );
		}
		else
		{
			Q_snprintf( fullpath, sizeof( fullpath ), "%s\\" LUA_ROOT "\\%s", engine->GetGameDirectory(), args.ArgS() );
			Q_strlower( fullpath );
			Q_FixSlashes( fullpath );
		}

		if ( Q_strstr( fullpath, ".." ) )
		{
			return;
		}
		Msg( "Running file %s...\n", args.ArgS() );
		luasrc_dofile( L, fullpath );
	}
#else
	CON_COMMAND_F_COMPLETION( lua_dofile, "Load and run a Lua file", 0, DoFileCompletion )
	{
		if ( !g_bLuaInitialized )
			return;

		if ( !UTIL_IsCommandIssuedByServerAdmin() )
			return;

		if ( args.ArgC() == 1 )
		{
			Msg( "Usage: lua_dofile <filename>\n" );
			return;
		}

		char fullpath[ 512 ] = { 0 };
		char filename[ 256 ] = { 0 };
		Q_snprintf( filename, sizeof( filename ), LUA_ROOT "lua\\%s", args.ArgS() );
		Q_strlower( filename );
		Q_FixSlashes( filename );
		if ( filesystem->FileExists( filename, "MOD" ) )
		{
			filesystem->RelativePathToFullPath( filename, "MOD", fullpath, sizeof( fullpath ) );
		}
		else
		{
			// filename is local to game dir for Steam, so we need to prepend game dir for regular file load
			char gamePath[256];
			engine->GetGameDir( gamePath, 256 );
			Q_StripTrailingSlash( gamePath );
			Q_snprintf( fullpath, sizeof( fullpath ), "%s\\" LUA_ROOT "\\%s", gamePath, args.ArgS() );
			Q_strlower( fullpath );
			Q_FixSlashes( fullpath );
		}

		if ( Q_strstr( fullpath, ".." ) )
		{
			return;
		}
		Msg( "Running file %s...\n", args.ArgS() );
		luasrc_dofile( L, fullpath );
	}
#endif

#if DEBUG
#ifdef CLIENT_DLL
	CON_COMMAND( lua_dumpstack_cl, "Prints the Lua stack" )
	{
	  if (!g_bLuaInitialized)
	    return;
	  int n = lua_gettop(L);  /* number of objects */
	  int i;
	  lua_getglobal(L, "tostring");
	  for (i=1; i<=n; i++) {
		const char *s;
		lua_pushvalue(L, -1);  /* function to be called */
		lua_pushvalue(L, i);   /* value to print */
		lua_call(L, 1, 1);
		s = lua_tostring(L, -1);  /* get result */
		Warning( " %d:\t%s\n", i, s );
		lua_pop(L, 1);  /* pop result */
	  }
	  lua_pop(L, 1);  /* pop function */
	  if (n>0)
	    Warning( "Warning: %d object(s) left on the stack!\n", n );
	}
#else
	CON_COMMAND( lua_dumpstack, "Prints the Lua stack" )
	{
	  if (!g_bLuaInitialized)
	    return;
	  int n = lua_gettop(L);  /* number of objects */
	  int i;
	  lua_getglobal(L, "tostring");
	  for (i=1; i<=n; i++) {
		const char *s;
		lua_pushvalue(L, -1);  /* function to be called */
		lua_pushvalue(L, i);   /* value to print */
		lua_call(L, 1, 1);
		s = lua_tostring(L, -1);  /* get result */
		Warning( " %d:\t%s\n", i, s );
		lua_pop(L, 1);  /* pop result */
	  }
	  lua_pop(L, 1);  /* pop function */
	  if (n>0)
	    Warning( "Warning: %d object(s) left on the stack!\n", n );
	}
#endif
#endif
#endif
