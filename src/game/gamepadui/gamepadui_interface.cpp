#include "gamepadui_interface.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "gamepadui_adminmenu.h"
// ---> Chest-Software
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "gamepadui_savegame.h"
#include "gamepadui_mode.h"
// ---> Chest-Software
#include "gamepadui_basepanel.h"
#include "gamepadui_mainmenu.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "gamepadui_language.h"
#include "gamepadui_loading.h"
#include "gamepadui_news.h"
// ---> Chest-Software

#include "vgui/ILocalize.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "matsys_controls/matsyscontrols.h"
#include "materialsystem/materialsystem_config.h"
#include "icommandline.h"
#include "inputsystem/iinputsystem.h"
#include "vgui/ISurface.h"
// ---> Chest-Software

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static CDllDemandLoader s_GameUI( "GameUI" );

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
static void ConsolePreferenceChanged( IConVar *var, const char *, float )
{
    ConVarRef enabled( var );
    ConVarRef console( "con_enable" );
    if ( console.IsValid() )
        console.SetValue( enabled.GetBool() );
    IVEngineClient *engine = GamepadUI::GetInstance().GetEngineClient();
    if ( engine && !enabled.GetBool() && engine->Con_IsVisible() )
        engine->ClientCmd_Unrestricted( "hideconsole\n" );
}

static ConVar scp_console_enabled( "scp_console_enabled", "1", FCVAR_ARCHIVE,
    "Allow the developer console to be toggled.", ConsolePreferenceChanged );

CON_COMMAND( scp_toggleconsole, "Open or close the developer console." )
{
    GamepadUI::GetInstance().ToggleConsole();
}
// ---> Chest-Software

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( GamepadUI, IGamepadUI, GAMEPADUI_INTERFACE_VERSION, GamepadUI::GetInstance() );

GamepadUI *GamepadUI::s_pGamepadUI = NULL;

GamepadUI& GamepadUI::GetInstance()
{
    if ( !s_pGamepadUI )
        s_pGamepadUI = new GamepadUI;

    return *s_pGamepadUI;
}

void GamepadUI::Initialize( CreateInterfaceFn factory )
{
    ConnectTier1Libraries( &factory, 1 );
    ConnectTier2Libraries( &factory, 1 );
    ConVar_Register( FCVAR_CLIENTDLL );
    ConnectTier3Libraries( &factory, 1 );
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    // Model browser previews use the separate matsys_controls interface table.
    vgui::VGui_InitMatSysInterfacesList( "GamepadUI", &factory, 1 );
    // ---> Chest-Software

    m_pEngineClient           = (IVEngineClient*)         factory( VENGINE_CLIENT_INTERFACE_VERSION, NULL );
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_pInputSystem            = (IInputSystem*)           factory( INPUTSYSTEM_INTERFACE_VERSION, NULL );
    // ---> Chest-Software
    m_pEngineSound            = (IEngineSound*)           factory( IENGINESOUND_CLIENT_INTERFACE_VERSION, NULL );
    m_pEngineVGui             = (IEngineVGui*)            factory( VENGINE_VGUI_VERSION, NULL );
    m_pGameUIFuncs            = (IGameUIFuncs*)           factory( VENGINE_GAMEUIFUNCS_VERSION, NULL );
    m_pMaterialSystem         = (IMaterialSystem*)        factory( MATERIAL_SYSTEM_INTERFACE_VERSION, NULL );
    m_pMaterialSystemSurface  = (IMatSystemSurface*)      factory( MAT_SYSTEM_SURFACE_INTERFACE_VERSION, NULL );
    m_pRenderView             = (IVRenderView*)           factory( VENGINE_RENDERVIEW_INTERFACE_VERSION, NULL );
    m_pSoundEmitterSystemBase = (ISoundEmitterSystemBase*)factory( SOUNDEMITTERSYSTEM_INTERFACE_VERSION, NULL );

    CreateInterfaceFn gameuiFactory = s_GameUI.GetFactory();
    if ( gameuiFactory )
        m_pGameUI = (IGameUI*) gameuiFactory( GAMEUI_INTERFACE_VERSION, NULL );

    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_pAchievementMgr = m_pEngineClient ? (IAchievementMgr*) m_pEngineClient->GetAchievementMgr() : nullptr;
    // ---> Chest-Software

    bool bFailed = !m_pEngineClient           ||
                   !m_pEngineSound            ||
                   !m_pEngineVGui             ||
                   !m_pGameUIFuncs            ||
                   !m_pMaterialSystem         ||
                   !m_pMaterialSystemSurface  ||
                   !m_pRenderView             ||
                   !m_pSoundEmitterSystemBase ||
                   !m_pGameUI                 ||
                   !m_pAchievementMgr;
    if ( bFailed )
    {
        GamepadUI_Log( "GamepadUI::Initialize() failed to get necessary interfaces.\n" );
        return;
    }

    g_pVGuiLocalize->AddFile( "resource/gameui_%language%.txt", "GAME", true );
    g_pVGuiLocalize->AddFile( "resource/deck_%language%.txt", "GAME", true );
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    GamepadUILoadSavedLanguage();
    // ---> Chest-Software

#ifdef HL2_RETAIL // not necessary on SDK2013 (Madi)
    SteamAPI_InitSafe();
    SteamAPI_SetTryCatchCallbacks( false );
    m_SteamAPIContext.Init();
#endif // HL2_RETAIL

    m_pBasePanel = new GamepadUIBasePanel( GetRootVPanel() );
    if ( !m_pBasePanel )
    {
        GamepadUI_Log( "Failed to create BasePanel.\n" );
        return;
    }

    GamepadUI_Log( "Overriding menu.\n" );

    m_pGameUI->SetMainMenuOverride( GetBaseVPanel() );
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    GamepadUILoadingInitialize();
    // ---> Chest-Software

    m_pAnimationController = new vgui::AnimationController( m_pBasePanel );
    m_pAnimationController->SetProportional( false );

    GetMainMenu()->Activate();
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if ( !CommandLine()->FindParm( "+map" ) && !CommandLine()->FindParm( "+map_background" ) &&
         !CommandLine()->FindParm( "+load" ) && !CommandLine()->FindParm( "+connect" ) )
        GamepadUIQueueMenuBackground();
}

void GamepadUI::ToggleConsole()
{
    if ( !m_pEngineClient || !scp_console_enabled.GetBool() )
        return;
    const double now = Plat_FloatTime();
    if ( now - m_flLastConsoleToggle < 0.15 )
        return;
    m_flLastConsoleToggle = now;
    ConsolePreferenceChanged( &scp_console_enabled, nullptr, 0 );
    m_pEngineClient->ClientCmd_Unrestricted( m_pEngineClient->Con_IsVisible() ? "hideconsole\n" : "showconsole\n" );
}

void GamepadUI::UpdateMenuInput()
{
    if ( !m_pInputSystem || !m_pEngineClient )
        return;
    const bool down = m_pInputSystem->IsButtonDown( KEY_F1 );
    if ( down && !m_bConsoleKeyDown && vgui::surface()->HasFocus() )
    {
        const char *binding = m_pEngineClient->Key_BindingForKey( KEY_F1 );
        if ( !binding || !*binding || !V_stricmp( binding, "scp_toggleconsole" ) )
            ToggleConsole();
    }
    m_bConsoleKeyDown = down;
    // ---> Chest-Software
}

void GamepadUI::Shutdown()
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    GamepadUIReleaseAdminMenu();
    GamepadUINewsShutdown();
    GamepadUIModesShutdown();
    GamepadUILoadingShutdown();
    // ---> Chest-Software
    if ( m_pGameUI )
        m_pGameUI->SetMainMenuOverride( NULL );

    if ( m_pBasePanel )
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    {
        m_pBasePanel->ReleaseBackgroundMusic();
    // ---> Chest-Software
        m_pBasePanel->DeletePanel();
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        m_pBasePanel=nullptr;
        // ---> Chest-Software
    }

#ifdef HL2_RETAIL // not necessary on SDK2013 (Madi)
    m_SteamAPIContext.Clear();
#endif

    ConVar_Unregister();
    DisconnectTier3Libraries();
    DisconnectTier2Libraries();
    DisconnectTier1Libraries();
}


void GamepadUI::OnUpdate( float flFrametime )
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if (m_pBasePanel) m_pBasePanel->SyncToViewport();
    extern void UpdateGraphicsQuality();
    UpdateGraphicsQuality();
    GamepadUISessionUpdate();
    UpdateMenuInput();
    if ( IsInBackgroundLevel() && m_pEngineClient->IsInGame() &&
        !m_pEngineClient->IsDrawingLoadingImage() )
    {
        if ( m_bShowBackgroundMenu )
        {
            m_bShowBackgroundMenu = false;
            m_pEngineClient->ClientCmd_Unrestricted( "gameui_activate\n" );
        }
        else if ( m_pEngineClient->IsPaused() && !m_pEngineClient->Con_IsVisible() )
        {
            // GameUI can pause the local server as the menu opens. The background
            // map still needs to run its animations and lighting timers.
            const double now = Plat_FloatTime();
            if ( now >= m_flNextBackgroundUnpause )
            {
                m_flNextBackgroundUnpause = now + 0.5;
                m_pEngineClient->ClientCmd_Unrestricted( "unpause nomsg\n" );
            }
        }
    }
    GamepadUISaveGameUpdate();
    GamepadUINewsUpdate();
    // ---> Chest-Software
    if ( m_pAnimationController )
        m_pAnimationController->UpdateAnimations( GetTime() );
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
void GamepadUI::RefreshVideoLayout()
{
    int width, height;
    vgui::surface()->GetScreenSize( width, height );
    if ( width <= 0 || height <= 0 )
        return;

    const bool windowed = m_pMaterialSystem->GetCurrentConfigForVideoCard().Windowed();
    if ( width != m_nVideoWidth || height != m_nVideoHeight || windowed != m_bVideoWindowed )
    {
        m_nVideoWidth = width;
        m_nVideoHeight = height;
        m_bVideoWindowed = windowed;
        m_bVideoRefreshPending = true;
        return;
    }

    if ( !m_bVideoRefreshPending )
        return;

    // Rebind GamepadUI fonts from its own VGUI frame, after the new size is stable.
    m_bVideoRefreshPending = false;
    m_flScreenRatio = 1.0f - ( float( height ) / float( width ) - 0.625f );
    vgui::scheme()->ReloadFonts();
    SCPUIClearTextFonts();
    m_pBasePanel->InvalidateLayout( false, true );
}
// ---> Chest-Software

void GamepadUI::OnLevelInitializePreEntity()
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_bShowBackgroundMenu = false;
    m_flNextBackgroundUnpause = 0.0;
    GamepadUICancelMenuBackground();
    m_pBasePanel->ReleaseBackgroundMusic();
    // ---> Chest-Software
}

void GamepadUI::OnLevelInitializePostEntity()
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_bShowBackgroundMenu = m_pEngineClient->IsLevelMainMenuBackground();
    // ---> Chest-Software
    m_pBasePanel->OnMenuStateChanged();
    GetMainMenu()->OnMenuStateChanged();
}

void GamepadUI::OnLevelShutdown()
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_bShowBackgroundMenu = false;
    if ( !m_pEngineClient->IsLevelMainMenuBackground() )
        GamepadUIQueueMenuBackground();
    m_pBasePanel->ReleaseBackgroundMusic();
    // ---> Chest-Software

    if ( m_pAnimationController )
    {
        m_pAnimationController->UpdateAnimations( GetTime() );
        m_pAnimationController->RunAllAnimationsToCompletion();
    }

    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    GamepadUIReleaseAdminMenu();
    // ---> Chest-Software
    GetMainMenu()->OnMenuStateChanged();
}

void GamepadUI::VidInit()
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    m_bVideoRefreshPending = true;
    // ---> Chest-Software
}


bool GamepadUI::IsInLevel() const
{
	const char *pLevelName = m_pEngineClient->GetLevelName();
    return pLevelName && *pLevelName && !m_pEngineClient->IsLevelMainMenuBackground();
}

bool GamepadUI::IsInBackgroundLevel() const
{
	const char *pLevelName = m_pEngineClient->GetLevelName();
    return pLevelName && *pLevelName && m_pEngineClient->IsLevelMainMenuBackground();
}

bool GamepadUI::IsInMultiplayer() const
{
    return IsInLevel() && m_pEngineClient->GetMaxClients() > 1;
}

bool GamepadUI::IsGamepadUIVisible() const
{
    return !IsInLevel() || IsInBackgroundLevel();
}


void GamepadUI::ResetToMainMenuGradients()
{
    GetMainMenu()->UpdateGradients();
}

vgui::VPANEL GamepadUI::GetRootVPanel() const
{
    return m_pEngineVGui->GetPanel( PANEL_GAMEUIDLL );
}

vgui::Panel *GamepadUI::GetBasePanel() const
{
    return m_pBasePanel;
}

vgui::VPANEL GamepadUI::GetBaseVPanel() const
{
    return m_pBasePanel ? m_pBasePanel->GetVPanel() : 0;
}

vgui::Panel *GamepadUI::GetMainMenuPanel() const
{
    return m_pBasePanel ? m_pBasePanel->GetMainMenuPanel() : NULL;
}

vgui::VPANEL GamepadUI::GetMainMenuVPanel() const
{
    return GetMainMenuPanel() ? GetMainMenuPanel()->GetVPanel() : 0;
}

GamepadUIMainMenu* GamepadUI::GetMainMenu() const
{
    return static_cast<GamepadUIMainMenu*>( GetMainMenuPanel() );
}
