// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#pragma once
#include "vgui_controls/DocumentPanel.h"
namespace SourceUI {
using Skin = vgui::DocumentPanel::Layer;
// Bind an existing control without changing VGUI object layout or focus.
bool Attach(vgui::Panel *host,const char *path,const char *variant=nullptr,bool replace=false);
void Detach(vgui::Panel *host);
bool DrawAttached(vgui::Panel *host);
}
// ---> Chest-Software
