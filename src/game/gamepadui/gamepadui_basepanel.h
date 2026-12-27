#ifndef GAMEPADUI_BASEPANEL_H
#define GAMEPADUI_BASEPANEL_H
#ifdef _WIN32
#pragma once
#endif

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "sourceui/window.h"
// ---> Chest-Software
#include "gamepadui_interface.h"

class GamepadUIMainMenu;

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
class GamepadUIBasePanel : public SourceUI::Widget
// ---> Chest-Software
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    DECLARE_SOURCEUI_CONTROL( GamepadUIBasePanel, SourceUI::Widget );
    // ---> Chest-Software
public:
    GamepadUIBasePanel( vgui::VPANEL parent );

    void ApplySchemeSettings( vgui::IScheme* pScheme ) OVERRIDE;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void OnThink() OVERRIDE;
    void SyncToViewport();
    // ---> Chest-Software

    GamepadUIMainMenu *GetMainMenuPanel() const;

    void OnMenuStateChanged();

    void ReleaseBackgroundMusic();

private:
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void UpdateBackgroundMusic();
    // ---> Chest-Software
    GamepadUIMainMenu *m_pMainMenu = NULL;

    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    int m_nBackgroundMusicGUID = 0;
    float m_flBackgroundMusicVolume = 1.0f;
    bool m_bBackgroundMusicEnabled = false;
    double m_flNextMusicCheck = 0.0;
    // ---> Chest-Software
};

#endif // GAMEPADUI_BASEPANEL_H
