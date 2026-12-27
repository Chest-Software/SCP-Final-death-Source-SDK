// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Client implementation. Included once by lvPanel.cpp.
namespace SourceUI {
static CUtlVector<LPanel*> live;
static vgui::VPANEL host;
static char menuMode[64];

void Shutdown(lua_State *vm)
{
    // Popups can be attached to a parent belonging to another DLL.
    // Destroy them synchronously while their registry references are valid.
    for (;;) {
        LPanel *target=nullptr;
        FOR_EACH_VEC(live,i) if(live[i]->m_lua_State==vm) { target=live[i]; break; }
        if(!target) break;
        target->DeletePanel();
    }
    if(vm==LGameUI) menuMode[0]=0;
}

static bool Invoke(lua_State *vm,const char *kind,const char *id,int w,int h)
{
    if(!vm || !lua_checkstack(vm,10)) return false;
    int top=lua_gettop(vm);
    lua_getglobal(vm,"_SourceWindowEvent");
    bool handled=false;
    if(lua_isfunction(vm,-1)) {
        lua_pushstring(vm,kind); lua_pushstring(vm,id);
        lua_pushinteger(vm,w); lua_pushinteger(vm,h);
        handled=!luasrc_pcall(vm,4,1,0) && lua_toboolean(vm,-1);
    }
    lua_settop(vm,top);
    return handled;
}
bool Hud(const char *id,bool visible)
{
    return g_bLuaInitialized && L && Invoke(L,"hud",id,visible ? 1 : 0,0);
}

class Windows final : public IWindows {
public:
    bool Dispatch(const char *kind,const char *id,vgui::VPANEL parent,int w,int h) override {
        // Loading callbacks must not touch a level VM during teardown.
        if(!ThreadInMainThread()) return false;
        vgui::VPANEL previous=host;
        host=parent;
        bool handled=false;
        if(LGameUI && !V_strcmp(kind,"root")) {
            IMenu *menu=Menu();
            const char *mode=menu ? menu->Selected() : "";
            if(mode && *mode && V_strcmp(mode,menuMode) && SCPGamemodeIdentifier(mode)) {
                V_strncpy(menuMode,mode,sizeof(menuMode));
                Invoke(LGameUI,"mode",menuMode,0,0);
                char folder[MAX_PATH];
                V_snprintf(folder,sizeof(folder),"gamemodes/%s/content/lua/menu",menuMode);
                luasrc_dofolder(LGameUI,folder);
            }
        }
        if(g_bLuaInitialized && L && V_strcmp(id,"loading") && !engine->IsLevelMainMenuBackground())
            handled=Invoke(L,kind,id,w,h);
        if(!handled) handled=Invoke(LGameUI,kind,id,w,h);
        else if(LGameUI && !V_strcmp(kind,"root"))
            Invoke(LGameUI,"covered",id,0,0);
        host=previous;
        return handled;
    }
};
static Windows windows;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR(Windows,IWindows,"SourceWindows001",windows);

static int Create(lua_State *vm)
{
    vgui::Panel *parent=luaL_optpanel(vm,1,nullptr);
    bool root=!parent && host;
    if(!parent && !root) parent=vm==LGameUI ? VGui_GetGameUIPanel() : VGui_GetClientLuaRootPanel();
    if(!root && !parent) return luaL_error(vm,"UI root is not ready");
    LPanel *p=new LPanel(parent,luaL_optstring(vm,2,"SourceWindow"),vm);
    if(root) p->SetParent(host);
    p->Transparent(true);
    p->SetProportional(false);
    lua_pushpanel(vm,p);
    return 1;
}
static int HudElements(lua_State *vm)
{
    int count=0;
    lua_newtable(vm);
    gHUD.ForEachHudElement([&](CHudElement *element) {
        lua_pushstring(vm,element->GetName());
        lua_rawseti(vm,-2,++count);
    });
    return 1;
}
static int Modes(lua_State *vm)
{
    auto menu=Menu(); lua_newtable(vm);
    if(!menu) return 1;
    const int count=menu->Modes();
    for(int i=0;i<count;++i) {
        lua_newtable(vm);
        for(const char *field : {"id","name","description"}) {
            lua_pushstring(vm,menu->Mode(i,field)); lua_setfield(vm,-2,field);
        }
        lua_rawseti(vm,-2,i+1);
    }
    return 1;
}
static int Select(lua_State *vm) {
    auto menu=Menu(); lua_pushboolean(vm,menu && menu->Select(luaL_checkstring(vm,1))); return 1;
}
static int Current(lua_State *vm) {
    auto menu=Menu(); lua_pushstring(vm,menu ? menu->Selected() : ""); return 1;
}
static int Russian(lua_State *vm) {
    auto menu=Menu(); lua_pushboolean(vm,menu && menu->Russian()); return 1;
}
static int Time(lua_State *vm) { lua_pushnumber(vm,Plat_FloatTime()); return 1; }
static int Key(lua_State *vm) {
    int key=luaL_checkint(vm,1);
    const char *name=key==KEY_ESCAPE || key==KEY_XBUTTON_B ? "back" :
        key==KEY_ENTER || key==KEY_SPACE || key==KEY_XBUTTON_A ? "accept" :
        key==KEY_UP || key==KEY_XBUTTON_UP ? "up" :
        key==KEY_DOWN || key==KEY_TAB || key==KEY_XBUTTON_DOWN ? "down" :
        key==MOUSE_LEFT ? "leftclick" : "";
    lua_pushstring(vm,name); return 1;
}
// Look up only panels owned by the calling Lua VM. No raw native handles in Lua.
static LPanel *DocumentHost(lua_State *vm) {
    auto *p=luaL_checkpanel(vm,1);
    FOR_EACH_VEC(live,i) if(live[i]==p && live[i]->m_lua_State==vm) return live[i];
    luaL_error(vm,"Invalid document panel");
    return nullptr;
}
static int LoadHTML(lua_State *vm) {
    auto p=DocumentHost(vm);
    lua_pushboolean(vm,p->LoadDocument(filesystem,luaL_checkstring(vm,2)));
    return 1;
}
static int SetDOM(lua_State *vm) {
    auto p=DocumentHost(vm);
    lua_pushboolean(vm,p->SetElement(luaL_checkstring(vm,2),luaL_checkstring(vm,3),luaL_checkstring(vm,4),luaL_checkstring(vm,5)));
    return 1;
}
static int GetDOM(lua_State *vm) {
    auto p=DocumentHost(vm);
    lua_pushstring(vm,p->GetElement(luaL_checkstring(vm,2),luaL_checkstring(vm,3),luaL_optstring(vm,4,"")));
    return 1;
}
static int PollDOM(lua_State *vm) {
    const char *type,*id,*value;
    if(!DocumentHost(vm)->PollEvent(type,id,value)) return 0;
    lua_pushstring(vm,type); lua_pushstring(vm,id); lua_pushstring(vm,value);
    return 3;
}
static int ScreenScale(lua_State *vm) {
    int w,h; surface()->GetScreenSize(w,h);
    lua_pushnumber(vm,DocumentPanel::Scale(w,h));
    return 1;
}
static int Rounded(lua_State *vm) {
    DocumentPanel::RoundedBox(luaL_checkint(vm,1),luaL_checkint(vm,2),luaL_checkint(vm,3),
        luaL_checkint(vm,4),luaL_checkint(vm,5),Color(luaL_checkint(vm,6),luaL_checkint(vm,7),luaL_checkint(vm,8),luaL_optint(vm,9,255)));
    return 0;
}
static void Bind(lua_State *vm) {
    static const luaL_Reg funcs[]={
        {"_LoadHTML",LoadHTML},{"_SetDOM",SetDOM},{"_GetDOM",GetDOM},{"_PollDOM",PollDOM},
        {"Scale",ScreenScale},{"_Rounded",Rounded},{"GetHUDElements",HudElements},{"_Create",Create},{"GetModes",Modes},{"GetMode",Current},{"SelectMode",Select},
        {"IsRussian",Russian},{"Key",Key},{"Time",Time},{nullptr,nullptr}};
    luaL_register(vm,"ui",funcs); lua_pop(vm,1);
}
}
// ---> Chest-Software
