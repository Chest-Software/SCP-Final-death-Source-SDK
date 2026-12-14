#ifndef GAMEPADUI_BASEPANEL_H
#define GAMEPADUI_BASEPANEL_H
#ifdef _WIN32
#pragma once
#endif

#include "gamepadui_interface.h"

class GamepadUIMainMenu;

class GamepadUIBasePanel : public vgui::Panel
{
    DECLARE_CLASS_SIMPLE( GamepadUIBasePanel, vgui::Panel );
public:
    GamepadUIBasePanel( vgui::VPANEL parent );

    void ApplySchemeSettings( vgui::IScheme* pScheme ) OVERRIDE;
    void OnThink() OVERRIDE;

    GamepadUIMainMenu *GetMainMenuPanel() const;

    void OnMenuStateChanged();

    void ReleaseBackgroundMusic();

private:
    void UpdateBackgroundMusic();
    GamepadUIMainMenu *m_pMainMenu = NULL;

    int m_nBackgroundMusicGUID = 0;
    float m_flBackgroundMusicVolume = 1.0f;
    bool m_bBackgroundMusicEnabled = false;
    double m_flNextMusicCheck = 0.0;
};

#endif // GAMEPADUI_BASEPANEL_H
