// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef GAMEPADUI_NEWS_H
#define GAMEPADUI_NEWS_H

namespace vgui { class Panel; }
vgui::Panel* GamepadUICreateNewsPanel( vgui::Panel* parent );
void GamepadUINewsUpdate();
void GamepadUINewsShutdown();

#endif
