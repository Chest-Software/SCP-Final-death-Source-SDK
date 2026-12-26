#include "gamepadui_basepanel.h"
#include "gamepadui_mainmenu.h"

#include "icommandline.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "vgui/ISurface.h"
// ---> Chest-Software
#include "gamepadui_interface.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "gamepadui_language.h"
#include "gamepadui_mode.h"
// ---> Chest-Software

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

GamepadUIBasePanel::GamepadUIBasePanel( vgui::VPANEL parent ) : BaseClass( NULL, "GamepadUIBasePanel" )
{
    SetParent( parent );
    MakePopup( false );
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    SyncToViewport();
    // ---> Chest-Software

    m_bBackgroundMusicEnabled = !CommandLine()->FindParm( "-nostartupsound" );

    m_pMainMenu = new GamepadUIMainMenu( this );
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
}

void GamepadUIBasePanel::SyncToViewport()
{
    // The engine-owned menu panel can still describe its startup size even
    // though the VGUI surface and the actual game window already match.
    int w=0,h=0;
    if (vgui::surface()) vgui::surface()->GetScreenSize(w,h);
    if ((w<=0 || h<=0) && GetVParent()) vgui::ipanel()->GetSize(GetVParent(),w,h);
    if (w>0 && h>0 && (GetWide()!=w || GetTall()!=h)) SetBounds(0,0,w,h);
// ---> Chest-Software
}

void GamepadUIBasePanel::ApplySchemeSettings( vgui::IScheme* pScheme )
{
    BaseClass::ApplySchemeSettings( pScheme );

    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // This is a full-screen container above the world, including during play.
    // Console schemes may give ordinary panels an opaque background.
    SetPaintBackgroundEnabled( false );
    SetPaintBorderEnabled( false );

    SyncToViewport();
    // ---> Chest-Software

    // Josh:
    // Force the main menu to invalidate itself.
    // There is a weird ordering bug in VGUI we need to workaround.
    m_pMainMenu->InvalidateLayout( false, true );
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
}

void GamepadUIBasePanel::OnThink()
{
    BaseClass::OnThink();
    GamepadUI &ui = GamepadUI::GetInstance();
    GamepadUISessionUpdate();
    ui.UpdateMenuInput();
    ui.RefreshVideoLayout();
    GamepadUIMaybePromptForLanguage();
    UpdateBackgroundMusic();
// ---> Chest-Software
}

GamepadUIMainMenu* GamepadUIBasePanel::GetMainMenuPanel() const
{
    return m_pMainMenu;
}


void GamepadUIBasePanel::OnMenuStateChanged()
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_flNextMusicCheck = 0.0;
    UpdateBackgroundMusic();
    // ---> Chest-Software
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
void GamepadUIBasePanel::UpdateBackgroundMusic()
// ---> Chest-Software
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    GamepadUI &ui = GamepadUI::GetInstance();
    if ( !m_bBackgroundMusicEnabled || !ui.IsInBackgroundLevel() ||
        !ui.GetEngineClient()->IsInGame() || ui.GetEngineClient()->IsDrawingLoadingImage() )
        return;

    ConVarRef musicVolume( "snd_musicvolume" );
    const float volume = musicVolume.IsValid() ? clamp( musicVolume.GetFloat(), 0.0f, 1.0f ) : 1.0f;
    if ( volume <= 0.0f )
    {
        ReleaseBackgroundMusic();
        return;
    // ---> Chest-Software
    }

    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    IEngineSound *sound = ui.GetEngineSound();
    if ( m_nBackgroundMusicGUID && sound->IsSoundStillPlaying( m_nBackgroundMusicGUID ) )
    // ---> Chest-Software
    {
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if ( volume != m_flBackgroundMusicVolume )
        {
            sound->SetVolumeByGuid( m_nBackgroundMusicGUID, volume );
            m_flBackgroundMusicVolume = volume;
        }
        return;
    }
    const double now = Plat_FloatTime();
    if ( now < m_flNextMusicCheck )
        return;
    m_flNextMusicCheck = now + 1.0;

    sound->EmitAmbientSound( "*#ui/333.mp3", volume );
    m_nBackgroundMusicGUID = sound->GetGuidForLastSoundEmitted();
    m_flBackgroundMusicVolume = volume;
        // ---> Chest-Software
}

void GamepadUIBasePanel::ReleaseBackgroundMusic()
{
    if ( !m_nBackgroundMusicGUID )
        return;

    // need to stop the sound now, do not queue the stop
    // we must release the 2-5MB held by this resource
    GamepadUI::GetInstance().GetEngineSound()->StopSoundByGuid( m_nBackgroundMusicGUID );
    m_nBackgroundMusicGUID = 0;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_flNextMusicCheck = 0.0;
    // ---> Chest-Software
}
