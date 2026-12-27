// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "sourceui/skin.h"
// ---> Chest-Software
#ifndef GAMEPADUI_MAINMENU_H
#define GAMEPADUI_MAINMENU_H
#ifdef _WIN32
#pragma once
#endif

#include "gamepadui_frame.h"
#include "gamepadui_button.h"
#include "gamepadui_image.h"

namespace GamepadUIMenuStates
{
    enum GamepadUIMenuState
    {
        InGame,
        MainMenu,

        Count
    };
}
using GamepadUIMenuState = GamepadUIMenuStates::GamepadUIMenuState;

class GamepadUIMainMenu : public GamepadUIFrame
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    SourceUI::Skin menuSkin;
    // ---> Chest-Software
    DECLARE_CLASS_SIMPLE( GamepadUIMainMenu, GamepadUIFrame );

public:
    GamepadUIMainMenu( vgui::Panel* pParent );
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    ~GamepadUIMainMenu();
    // ---> Chest-Software

    void ApplySchemeSettings( vgui::IScheme* pScheme ) OVERRIDE;
    void OnCommand( char const* pCommand ) OVERRIDE;
    void OnSetFocus() OVERRIDE;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    vgui::VPANEL GetCurrentKeyFocus() OVERRIDE;
    // ---> Chest-Software
    void UpdateGradients() OVERRIDE;

    void OnThink() OVERRIDE;
    void Paint() OVERRIDE;

    void LoadMenuButtons();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void RefreshMenuLanguage();
    // ---> Chest-Software
    void LayoutMainMenu();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    bool m_CustomRoot=false;
    // ---> Chest-Software
    void PaintLogo();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void PaintCoopBadge( int x, int y, int maxWidth );
    void RefreshModePresentation();
    // ---> Chest-Software
    void OnMenuStateChanged();

    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void OnKeyCodePressed( vgui::KeyCode code ) OVERRIDE;
    // ---> Chest-Software

private:

    void UpdateButtonVisibility();
    GamepadUIMenuState GetCurrentMenuState() const;
    CUtlVector<GamepadUIButton*>& GetCurrentButtons();
    float GetCurrentButtonOffset();
    float GetCurrentLogoOffset();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    int GetNewsLeft();
    // ---> Chest-Software

    CUtlVector<GamepadUIButton*> m_Buttons[ GamepadUIMenuStates::Count ];

    GamepadUIString m_LogoText[ 2 ];
    GamepadUIImage  m_LogoImage;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    int m_ModePresentationRevision = -1;
    char m_PresentationMode[64] = "";
    char m_ModeContentPath[MAX_PATH] = "";
    GamepadUIButton* m_pQuitButton = nullptr;
    GamepadUIButton* m_pModeButton = nullptr;
    GamepadUIButton* m_pLanguageButton = nullptr;
    vgui::Panel* m_pNewsPanel = nullptr;
    GamepadUIButton* m_pAdminButton = nullptr;
    bool m_bAdminAllowed = false;

    GAMEPADUI_PANEL_PROPERTY( float, m_flNewsWidth, "News.Width", "240", SchemeValueTypes::Float );
    GAMEPADUI_PANEL_PROPERTY( Color, m_colNewsBackground, "News.Background", "16 16 16 230", SchemeValueTypes::Color );
    GAMEPADUI_PANEL_PROPERTY( Color, m_colNewsBorder, "News.Border", "255 255 255 80", SchemeValueTypes::Color );
    GAMEPADUI_PANEL_PROPERTY( float, m_flQuitBottomMargin, "Quit.BottomMargin", "18", SchemeValueTypes::Float );
    GAMEPADUI_PANEL_PROPERTY( float, m_flQuitShiftLeft, "Quit.ShiftLeft", "40", SchemeValueTypes::Float );
    GAMEPADUI_PANEL_PROPERTY( float, m_flQuitStackReserve, "Quit.StackReserve", "36", SchemeValueTypes::ProportionalFloat );
    // ---> Chest-Software

    GAMEPADUI_PANEL_PROPERTY( float, m_flButtonSpacing,  "Buttons.Space",    "0", SchemeValueTypes::ProportionalFloat );
    GAMEPADUI_PANEL_PROPERTY( float, m_flButtonsOffsetX, "Buttons.OffsetX",  "0", SchemeValueTypes::ProportionalFloat );
    GAMEPADUI_PANEL_PROPERTY( float, m_flButtonsOffsetYMenu,   "Buttons.OffsetY.MainMenu",  "0", SchemeValueTypes::ProportionalFloat );
    GAMEPADUI_PANEL_PROPERTY( float, m_flButtonsOffsetYInGame, "Buttons.OffsetY.InGame",    "0", SchemeValueTypes::ProportionalFloat );

    GAMEPADUI_PANEL_PROPERTY( float, m_flLogoOffsetX,       "Logo.OffsetX",          "0", SchemeValueTypes::ProportionalFloat );
    GAMEPADUI_PANEL_PROPERTY( float, m_flLogoOffsetYMenu,   "Logo.OffsetY.MainMenu", "0", SchemeValueTypes::ProportionalFloat );
    GAMEPADUI_PANEL_PROPERTY( float, m_flLogoOffsetYInGame, "Logo.OffsetY.InGame",   "0", SchemeValueTypes::ProportionalFloat );
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    GAMEPADUI_PANEL_PROPERTY( float, m_flLogoImageWidth, "Logo.Image.Width", "480", SchemeValueTypes::ProportionalFloat );
    GAMEPADUI_PANEL_PROPERTY( float, m_flLogoImageGap, "Logo.Image.Gap", "24", SchemeValueTypes::ProportionalFloat );
    GAMEPADUI_PANEL_PROPERTY( float, m_flLogoImageUVWidth, "Logo.Image.UVWidth", "1", SchemeValueTypes::Float );
    GAMEPADUI_PANEL_PROPERTY( float, m_flLogoImageUVHeight, "Logo.Image.UVHeight", "1", SchemeValueTypes::Float );
    // ---> Chest-Software

    GAMEPADUI_PANEL_PROPERTY( Color, m_colLogoColor, "Logo", "255 255 255 255", SchemeValueTypes::Color );

    vgui::HFont m_hLogoFont;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    vgui::HFont m_hModeBadgeFont = vgui::INVALID_FONT;
    // ---> Chest-Software
};

#endif
