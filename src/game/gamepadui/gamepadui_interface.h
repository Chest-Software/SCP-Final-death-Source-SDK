#ifndef GAMEPADUI_INTERFACE_H
#define GAMEPADUI_INTERFACE_H
#ifdef _WIN32
#pragma once
#endif

#include "igamepadui.h"
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "../shared/scp_ui_font.h"
// ---> Chest-Software

#include "cdll_int.h"
#include "engine/IEngineSound.h"
#include "gamepadui_gradient_helper.h"
#include "GameUI/IGameUI.h"
#include "iachievementmgr.h"
#include "ienginevgui.h"
#include "ivrenderview.h"
#include "materialsystem/imaterialsystem.h"
#include "SoundEmitterSystem/isoundemittersystembase.h"
#include "tier1/interface.h"
#include "tier1/strtools.h"
#include "vgui_controls/AnimationController.h"
#include "vgui_controls/Panel.h"
#include "vgui/VGUI.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "view_shared.h"
#include "IGameUIFuncs.h"
#include "steam/steam_api.h"

class GamepadUIBasePanel;
class GamepadUIMainMenu;
// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
class IInputSystem;
// ---> Chest-Software

#define GAMEPADUI_RESOURCE_FOLDER "gamepadui" CORRECT_PATH_SEPARATOR_S

class GamepadUIBasePanel;

class GamepadUI : public IGamepadUI
{
public:
    static GamepadUI& GetInstance();

    void Initialize( CreateInterfaceFn factory ) OVERRIDE;
    void Shutdown() OVERRIDE;

    void OnUpdate( float flFrametime ) OVERRIDE;
    void OnLevelInitializePreEntity() OVERRIDE;
    void OnLevelInitializePostEntity() OVERRIDE;
    void OnLevelShutdown() OVERRIDE;
	
    void VidInit() OVERRIDE;

    bool IsInLevel() const;
    bool IsInBackgroundLevel() const;
    bool IsInMultiplayer() const;

    bool IsGamepadUIVisible() const;

    vgui::VPANEL GetRootVPanel() const;
    vgui::Panel *GetBasePanel() const;
    vgui::VPANEL GetBaseVPanel() const;
    vgui::Panel *GetMainMenuPanel() const;
    vgui::VPANEL GetMainMenuVPanel() const;

    IAchievementMgr         *GetAchievementMgr()         const { return m_pAchievementMgr; }
    IEngineSound            *GetEngineSound()            const { return m_pEngineSound; }
    IEngineVGui             *GetEngineVGui()             const { return m_pEngineVGui; }
    IGameUI                 *GetGameUI()                 const { return m_pGameUI; }
    IGameUIFuncs            *GetGameUIFuncs()            const { return m_pGameUIFuncs; }
    IMaterialSystem         *GetMaterialSystem()         const { return m_pMaterialSystem; }
    IMatSystemSurface       *GetMaterialSystemSurface()  const { return m_pMaterialSystemSurface; }
    ISoundEmitterSystemBase *GetSoundEmitterSystemBase() const { return m_pSoundEmitterSystemBase; }
    IVEngineClient          *GetEngineClient()           const { return m_pEngineClient; }
    IVRenderView            *GetRenderView()             const { return m_pRenderView; }

    vgui::AnimationController *GetAnimationController() const { return m_pAnimationController; }
    float GetTime() const { return Plat_FloatTime(); }
    GradientHelper *GetGradientHelper() { return &m_GradientHelper; }

    void ResetToMainMenuGradients();

    CSteamAPIContext* GetSteamAPIContext() { return &m_SteamAPIContext; }
	
    float GetScreenRatio() const { return m_flScreenRatio; }
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    void RefreshVideoLayout();
    void UpdateMenuInput();
    void ToggleConsole();
    // ---> Chest-Software

private:

    IEngineSound            *m_pEngineSound            = NULL;
    IEngineVGui             *m_pEngineVGui             = NULL;
    IGameUIFuncs            *m_pGameUIFuncs            = NULL;
    IMaterialSystem         *m_pMaterialSystem         = NULL;
    IMatSystemSurface       *m_pMaterialSystemSurface  = NULL;
    ISoundEmitterSystemBase *m_pSoundEmitterSystemBase = NULL;
    IVEngineClient          *m_pEngineClient           = NULL;
    IVRenderView            *m_pRenderView             = NULL;

    IGameUI                 *m_pGameUI                 = NULL;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    IInputSystem            *m_pInputSystem            = NULL;
    // ---> Chest-Software
    IAchievementMgr         *m_pAchievementMgr         = NULL;

    vgui::AnimationController *m_pAnimationController = NULL;
    GamepadUIBasePanel *m_pBasePanel = NULL;

    GradientHelper m_GradientHelper;
    CSteamAPIContext m_SteamAPIContext;

    GamepadUIMainMenu* GetMainMenu() const;
	
    float   m_flScreenRatio = 1.0f;
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    bool m_bVideoRefreshPending = false;
    int m_nVideoWidth = 0;
    int m_nVideoHeight = 0;
    bool m_bVideoWindowed = true;
    bool m_bShowBackgroundMenu = false;
    double m_flNextBackgroundUnpause = 0.0;
    bool m_bConsoleKeyDown = false;
    double m_flLastConsoleToggle = -1.0;
    // ---> Chest-Software

    static GamepadUI *s_pGamepadUI;
};

#endif // GAMEPADUI_INTERFACE_H
