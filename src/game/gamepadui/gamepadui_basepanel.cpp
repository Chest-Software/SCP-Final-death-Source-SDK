#include "gamepadui_basepanel.h"
#include "gamepadui_mainmenu.h"

#include "icommandline.h"
#include "gamepadui_interface.h"
#include "gamepadui_language.h"
#include "gamepadui_mode.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

GamepadUIBasePanel::GamepadUIBasePanel( vgui::VPANEL parent ) : BaseClass( NULL, "GamepadUIBasePanel" )
{
    SetParent( parent );
    MakePopup( false );

    m_bBackgroundMusicEnabled = !CommandLine()->FindParm( "-nostartupsound" );

    m_pMainMenu = new GamepadUIMainMenu( this );
}

void GamepadUIBasePanel::ApplySchemeSettings( vgui::IScheme* pScheme )
{
    BaseClass::ApplySchemeSettings( pScheme );

    // This is a full-screen container above the world, including during play.
    // Console schemes may give ordinary panels an opaque background.
    SetPaintBackgroundEnabled( false );
    SetPaintBorderEnabled( false );

    // Josh: Need to use GetVParent because this is across
    // a DLL boundary.
	int nVParentW, nVParentH;
    vgui::ipanel()->GetSize( GetVParent(), nVParentW, nVParentH );
	SetBounds( 0, 0, nVParentW, nVParentH );

    // Josh:
    // Force the main menu to invalidate itself.
    // There is a weird ordering bug in VGUI we need to workaround.
    m_pMainMenu->InvalidateLayout( false, true );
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
}

GamepadUIMainMenu* GamepadUIBasePanel::GetMainMenuPanel() const
{
    return m_pMainMenu;
}


void GamepadUIBasePanel::OnMenuStateChanged()
{
    m_flNextMusicCheck = 0.0;
    UpdateBackgroundMusic();
}

void GamepadUIBasePanel::UpdateBackgroundMusic()
{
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
    }

    IEngineSound *sound = ui.GetEngineSound();
    if ( m_nBackgroundMusicGUID && sound->IsSoundStillPlaying( m_nBackgroundMusicGUID ) )
    {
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
}

void GamepadUIBasePanel::ReleaseBackgroundMusic()
{
    if ( !m_nBackgroundMusicGUID )
        return;

    // need to stop the sound now, do not queue the stop
    // we must release the 2-5MB held by this resource
    GamepadUI::GetInstance().GetEngineSound()->StopSoundByGuid( m_nBackgroundMusicGUID );
    m_nBackgroundMusicGUID = 0;
    m_flNextMusicCheck = 0.0;
}
