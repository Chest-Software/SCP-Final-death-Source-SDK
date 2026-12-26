// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef GAMEPADUI_LANGUAGE_H
#define GAMEPADUI_LANGUAGE_H

void GamepadUILoadSavedLanguage();
void GamepadUIOpenLanguageDialog();
void GamepadUIMaybePromptForLanguage();
const char* GamepadUIGetLanguageCode();

#endif
