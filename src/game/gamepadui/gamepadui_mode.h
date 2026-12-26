// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef GAMEPADUI_MODE_H
#define GAMEPADUI_MODE_H
#include "tier1/KeyValues.h"
void GamepadUIOpenModeDialog();
KeyValues *GamepadUIGetModeConfig();
const char *GamepadUIGetModeId();
const char *GamepadUIGetModeName();
int GamepadUIModeRevision();
bool GamepadUIIsCoopMode();
void GamepadUISetCoopMode( bool coop );
void GamepadUIStartSession( const char *commands );
bool GamepadUIUsesStaticMenu();
void GamepadUIReturnToMainMenu();
void GamepadUIQueueMenuBackground();
void GamepadUICancelMenuBackground();
void GamepadUISessionUpdate();
void GamepadUIModesShutdown();
#endif
