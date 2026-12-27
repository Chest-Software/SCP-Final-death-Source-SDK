// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "sourceui/skin.h"
// ---> Chest-Software
// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "gamepadui_interface.h"
#include "gamepadui_loading.h"
#include "gamepadui_image.h"
#include "vgui/IPanel.h"
#include "vgui/ISurface.h"
#include "vgui/IVGui.h"
#include "mathlib/mathlib.h"
#include <math.h>
#if defined( _WIN64 )
#undef INVALID_HANDLE_VALUE
#include <windows.h>
#undef CreateFont
#undef GetClassName
#endif

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
#include "sourceui/window.h"
// ---> Chest-Software
#include "tier0/memdbgon.h"

namespace
{
float s_LoadingProgress = 0.0f;
#if defined( _WIN64 )
// GameUI011 exposes progress only as a callback. Observe that callback while
// leaving the engine's loading screen and its return value in place.
using UpdateProgressFn = bool (*)( IGameUI *, float, const char * );
using LoadingStartedFn = void (*)( IGameUI *, bool );
UpdateProgressFn s_UpdateProgress = nullptr;
LoadingStartedFn s_LoadingStarted = nullptr;

bool OnUpdateProgress( IGameUI *ui, float progress, const char *status )
{
    s_LoadingProgress = Max( s_LoadingProgress, Clamp( progress, 0.0f, 1.0f ) );
    return s_UpdateProgress( ui, progress, status );
}

void OnLoadingStarted( IGameUI *ui, bool showDialog )
{
    s_LoadingProgress = 0.0f;
    s_LoadingStarted( ui, showDialog );
}

template <typename Function>
void SetGameUISlot( int index, Function replacement, Function &original )
{
    auto **slots = *reinterpret_cast<void ***>( GamepadUI::GetInstance().GetGameUI() );
    DWORD protection = 0;
    if ( !VirtualProtect( slots + index, sizeof( *slots ), PAGE_READWRITE, &protection ) )
        return;
    if ( replacement )
    {
        original = reinterpret_cast<Function>( slots[index] );
        slots[index] = reinterpret_cast<void *>( replacement );
    }
    else if ( original )
    {
        slots[index] = reinterpret_cast<void *>( original );
        original = nullptr;
    }
    DWORD previous;
    VirtualProtect( slots + index, sizeof( *slots ), protection, &previous );
}

void ObserveLoadingProgress( bool enable )
{
    // Slots for OnLevelLoadingStarted and UpdateProgressBar in GameUI011.
    SetGameUISlot( 10, enable ? &OnLoadingStarted : nullptr, s_LoadingStarted );
    SetGameUISlot( 12, enable ? &OnUpdateProgress : nullptr, s_UpdateProgress );
}
#endif

bool IsLoading()
{
    IVEngineClient* engine = GamepadUI::GetInstance().GetEngineClient();
    return engine && engine->IsDrawingLoadingImage();
}

// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
class GamepadUILoadingOverlay : public SourceUI::Widget
// ---> Chest-Software
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    SourceUI::Skin loadingSkin;
    DECLARE_SOURCEUI_CONTROL( GamepadUILoadingOverlay, SourceUI::Widget );
    // ---> Chest-Software
public:
    explicit GamepadUILoadingOverlay( vgui::VPANEL parent ) : BaseClass( nullptr, "SCPLoadingOverlay" )
    {
        // Use VPANEL interfaces across modules rather than casting a GameUI Panel.
        SetParent( parent );
        // The native dialog retains a small resource-sized rectangle even though
        // its Paint draws the full-screen loading view. A popup avoids that clip.
        MakePopup( false );
        vgui::ipanel()->SetTopmostPopup( GetVPanel(), true );
        SetZPos( 32760 );
        SetMouseInputEnabled( false );
        SetKeyBoardInputEnabled( false );
        SetPaintBackgroundEnabled( false );
        SetPaintBorderEnabled( false );
    }

    void UpdateLayout()
    {
        int width = 0, height = 0;
        vgui::surface()->GetScreenSize( width, height );
        SetBounds( 0, 0, width, height );
        SetVisible( IsLoading() );
        Repaint();
    }

    void Paint() OVERRIDE
    {
        if ( !IsLoading() || GetWide() <= 0 || GetTall() <= 0 )
            return;
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(SourceUI::Paint("loading",this)) return;
        // ---> Chest-Software
        if ( !m_Logo.IsValid() )
            m_Logo.SetImage( "gamepadui/scp_loading_overlay" );

        // Retail x64 GameUI can paint its legacy dialog underneath this popup.
        // Cover its complete rectangle, including the logo and progress widgets.
        vgui::surface()->DrawSetTexture( -1 );
        vgui::surface()->DrawSetColor( Color( 28, 28, 28, 255 ) );
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if(loadingSkin.Load("ui/native/loading.html"))loadingSkin.Draw(this);
        else vgui::surface()->DrawFilledRect( 0, 0, GetWide(), GetTall() );
        // ---> Chest-Software

        const float scale = Max( 0.5f, GetTall() / 1080.0f );
        const float halfSize = Min( GetWide() * 0.16f, GetTall() * 0.105f );
        // The loading screen is indeterminate. Its decoration runs on real time,
        // including frames where the game simulation is paused by map loading.
        const float angle = float( fmod( Plat_FloatTime() * 3.0, 1.0 ) ) * 6.28318530718f;
        DrawLogo( GetWide() * 0.5f, GetTall() * 0.48f, halfSize, angle );

        const int thickness = Max( 2, int( 4 * scale ) );
        const int margin = Min( GetWide() / 6, Max( 16, int( 44 * scale ) ) );
        const int right = GetWide() - margin;
        const int lineY = GetTall() - Max( 16, int( 30 * scale ) );
        DrawRail( margin, right, lineY, thickness, Max( 12, int( 22 * scale ) ) );
    }

private:
    void DrawLogo( float x, float y, float halfSize, float angle )
    {
        if ( !m_Logo.IsValid() )
            return;
        float sine = 0.0f, cosine = 1.0f;
        SinCos( angle, &sine, &cosine );
        const Vector2D corners[] = {
            Vector2D( -halfSize, -halfSize ), Vector2D( halfSize, -halfSize ),
            Vector2D( halfSize, halfSize ), Vector2D( -halfSize, halfSize )
        };
        const Vector2D uv[] = {
            Vector2D( 0, 0 ), Vector2D( 1, 0 ), Vector2D( 1, 1 ), Vector2D( 0, 1 )
        };
        vgui::Vertex_t vertices[4];
        for ( int i = 0; i < ARRAYSIZE( vertices ); ++i )
            vertices[i].Init( Vector2D( x + corners[i].x * cosine - corners[i].y * sine,
                                       y + corners[i].x * sine + corners[i].y * cosine ), uv[i] );
        vgui::surface()->DrawSetColor( Color( 255, 255, 255, 255 ) );
        vgui::surface()->DrawSetTexture( m_Logo );
        vgui::surface()->DrawTexturedPolygon( ARRAYSIZE( vertices ), vertices );
        vgui::surface()->DrawSetTexture( -1 );
    }

    void DrawRail( int left, int right, int y, int thickness, int textHeight )
    {
        if ( !m_ProgressFont )
            m_ProgressFont = vgui::surface()->CreateFont();
        if ( m_TextHeight != textHeight )
        {
            vgui::surface()->SetFontGlyphSet( m_ProgressFont, "Arial", textHeight, 700, 0, 0,
                vgui::ISurface::FONTFLAG_ANTIALIAS, ' ', '9' );
            m_TextHeight = textHeight;
        }

        wchar_t label[8];
        V_swprintf_safe( label, L"%d%%", int( s_LoadingProgress * 100.0f + 0.5f ) );
        int labelWidth, labelHeight;
        vgui::surface()->GetTextSize( m_ProgressFont, label, labelWidth, labelHeight );
        int maxWidth, maxHeight;
        vgui::surface()->GetTextSize( m_ProgressFont, L"100%", maxWidth, maxHeight );
        const int end = Max( left, right - maxWidth - Max( 8, textHeight / 2 ) );
        const int top = y - thickness / 2;
        vgui::surface()->DrawSetTexture( -1 );
        vgui::surface()->DrawSetColor( Color( 79, 79, 79, 255 ) );
        vgui::surface()->DrawFilledRect( left, top, end, top + thickness );
        vgui::surface()->DrawSetColor( Color( 255, 255, 255, 255 ) );
        vgui::surface()->DrawFilledRect( left, top, left + int( ( end - left ) * s_LoadingProgress ), top + thickness );
        vgui::surface()->DrawSetTextFont( m_ProgressFont );
        vgui::surface()->DrawSetTextColor( 255, 255, 255, 255 );
        vgui::surface()->DrawSetTextPos( right - labelWidth, y - labelHeight / 2 );
        vgui::surface()->DrawPrintText( label, V_wcslen( label ) );
    }

    GamepadUIImage m_Logo;
    vgui::HFont m_ProgressFont = vgui::INVALID_FONT;
    int m_TextHeight = 0;
};

vgui::VPANEL FindLoadingDialog( vgui::VPANEL panel, int depth = 0 )
{
    if ( !panel || depth > 32 )
        return 0;
    const char* name = vgui::ipanel()->GetName( panel );
    const char* type = vgui::ipanel()->GetClassName( panel );
    // Dialog names differ between the SDK and retail x64 GameUI builds.
    // Never select our own overlay or watcher as its parent.
    if ( name && V_stristr( name, "SCPLoading" ) )
        return 0;
    if ( vgui::ipanel()->IsVisible( panel ) &&
         ( ( name && V_stristr( name, "Loading" ) ) ||
           ( type && V_stristr( type, "LoadingDialog" ) ) ) )
        return panel;
    const int count = vgui::ipanel()->GetChildCount( panel );
    for ( int i = 0; i < count; ++i )
    {
        const vgui::VPANEL found = FindLoadingDialog( vgui::ipanel()->GetChild( panel, i ), depth + 1 );
        if ( found )
            return found;
    }
    return 0;
}

class GamepadUILoadingWatcher : public vgui::Panel
{
    DECLARE_CLASS_SIMPLE( GamepadUILoadingWatcher, vgui::Panel );
public:
    GamepadUILoadingWatcher() : BaseClass( nullptr, "SCPLoadingWatcher" )
    {
        // The main-menu override is hidden during loading on retail x64.
        // Keep the watcher attached to the GameUI root instead.
        SetParent( GamepadUI::GetInstance().GetRootVPanel() );
        SetMouseInputEnabled( false );
        SetKeyBoardInputEnabled( false );
        SetPaintEnabled( false );
        SetPaintBackgroundEnabled( false );
        SetPaintBorderEnabled( false );
        vgui::ivgui()->AddTickSignal( GetVPanel(), 0 );
        m_Overlay = new GamepadUILoadingOverlay( GamepadUI::GetInstance().GetRootVPanel() );
        m_Overlay->UpdateLayout();
        // Supply the panel through GameUI's loading interface as well. This
        // makes it part of progress rendering while client frames are suspended.
        GamepadUI::GetInstance().GetGameUI()->SetLoadingBackgroundDialog( m_Overlay->GetVPanel() );
        GamepadUI_Log( "Registered SCP loading background.\n" );
    }

    ~GamepadUILoadingWatcher()
    {
        vgui::ivgui()->RemoveTickSignal( GetVPanel() );
        GamepadUI::GetInstance().GetGameUI()->SetLoadingBackgroundDialog( 0 );
        if ( m_Overlay.Get() )
            delete m_Overlay.Get();
    }

    void OnTick() OVERRIDE
    {
        if ( m_Overlay.Get() )
            m_Overlay->SetVisible( IsLoading() );
        if ( !IsLoading() )
            return;

        vgui::VPANEL loading = FindLoadingDialog( GamepadUI::GetInstance().GetRootVPanel() );
        for ( int i = 0; !loading && i < vgui::surface()->GetPopupCount(); ++i )
            loading = FindLoadingDialog( vgui::surface()->GetPopup( i ) );
        if ( !loading )
            loading = GamepadUI::GetInstance().GetRootVPanel();
        if ( !m_Overlay.Get() )
        {
            m_Overlay = new GamepadUILoadingOverlay( loading );
            GamepadUI::GetInstance().GetGameUI()->SetLoadingBackgroundDialog( m_Overlay->GetVPanel() );
        }
        else if ( m_Overlay->GetVParent() != loading )
            m_Overlay->SetParent( loading );
        m_Overlay->UpdateLayout();
    }

private:
    vgui::DHANDLE<GamepadUILoadingOverlay> m_Overlay;
};

vgui::DHANDLE<GamepadUILoadingWatcher> s_Watcher;
}

void GamepadUILoadingInitialize()
{
    if ( !s_Watcher.Get() )
    {
#if defined( _WIN64 )
        ObserveLoadingProgress( true );
#endif
        s_Watcher = new GamepadUILoadingWatcher();
    }
}

void GamepadUILoadingShutdown()
{
    if ( s_Watcher.Get() )
    {
        delete s_Watcher.Get();
#if defined( _WIN64 )
        ObserveLoadingProgress( false );
#endif
    }
    s_Watcher = nullptr;
}
