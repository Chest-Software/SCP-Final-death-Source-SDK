// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#pragma once
#include "vgui_controls/Panel.h"
#include "tier1/interface.h"

namespace SourceUI {
// Composable layout in the parent panel's pixel space.
struct Rect {
    int x,y,w,h;
    Rect Inset(int l,int t,int r,int b) const {
        return {x+l,y+t,Max(0,w-l-r),Max(0,h-t-b)};
    }
    Rect TakeTop(int size,int gap=0) {
        size=clamp(size,0,h);
        Rect item={x,y,w,size};
        *this=Inset(0,size+gap,0,0);
        return item;
    }
    Rect TakeLeft(int size,int gap=0) {
        size=clamp(size,0,w);
        Rect item={x,y,size,h};
        *this=Inset(size+gap,0,0,0);
        return item;
    }
    void Apply(vgui::Panel *p) const { p->SetBounds(x,y,w,h); }
};
template<class Base> class Control : public Base {
public:
    using Base::Base;
    Rect Content() { return {0,0,this->GetWide(),this->GetTall()}; }
    void FitParent() {
        vgui::Panel *parent=this->GetParent();
        if(!parent) return;
        int w,h; parent->GetSize(w,h);
        if(w>0 && h>0 && (w!=this->GetWide() || h!=this->GetTall()))
            this->SetBounds(0,0,w,h);
    }
    void Transparent(bool input=false) {
        this->SetPaintBackgroundEnabled(false);
        this->SetPaintBorderEnabled(false);
        this->SetMouseInputEnabled(input);
        this->SetKeyBoardInputEnabled(input);
    }
    void CenterInParent() {
        vgui::Panel *parent=this->GetParent();
        if(parent) this->SetPos((parent->GetWide()-this->GetWide())/2,(parent->GetTall()-this->GetTall())/2);
    }
    void NavigateVertical(vgui::Panel *next) {
        this->SetNavDown(next);
        if(next) next->SetNavUp(this);
    }
};
typedef Control<vgui::Panel> Widget;

// Control adds layout helpers but has no VGUI maps of its own. Chain to
// the wrapped panel's registered name instead of stringifying the template.
// ---> Chest-Software
#define DECLARE_SOURCEUI_CONTROL(className, baseType) \
    typedef baseType BaseClass; \
    typedef className ThisClass; \
public: \
    DECLARE_PANELMESSAGEMAP(className); \
    DECLARE_PANELANIMATION(className); \
    DECLARE_KEYBINDINGMAP(className); \
    static const char *GetPanelClassName() { return #className; } \
    static const char *GetPanelBaseClassName() { return BaseClass::GetPanelClassName(); }
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0

// Only value types and borrowed strings/VPANELs cross module boundaries.
struct IWindows {
    virtual bool Dispatch(const char *kind,const char *id,vgui::VPANEL parent,int w,int h)=0;
};
struct IMenu {
    virtual int Modes()=0;
    virtual const char *Mode(int index,const char *field)=0;
    virtual const char *Selected()=0;
    virtual bool Select(const char *id)=0;
    virtual bool Russian()=0;
};
template<class T> inline T *Interface(const char *module,const char *version) {
    CreateInterfaceFn factory=Sys_GetFactory(module);
    return factory ? static_cast<T*>(factory(version,nullptr)) : nullptr;
}
inline bool Dispatch(const char *kind,const char *id,vgui::Panel *host=nullptr) {
    auto windows=Interface<IWindows>("client.dll","SourceWindows001");
    return windows && windows->Dispatch(kind,id,host ? host->GetVPanel() : 0,
        host ? host->GetWide() : 0,host ? host->GetTall() : 0);
}
inline bool Open(const char *id) { return Dispatch("open",id); }
inline bool Paint(const char *id,vgui::Panel *host) { return Dispatch("paint",id,host); }
inline IMenu *Menu() { return Interface<IMenu>("gamepadui.dll","SourceMenu001"); }
}
// ---> Chest-Software
