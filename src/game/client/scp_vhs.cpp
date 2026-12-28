// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#include "cbase.h"
#include "ScreenSpaceEffects.h"
#include "scp_vhs.h"
#include "clientmode.h"
#include "hudelement.h"
#include "hud.h"
#include "ienginevgui.h"
#include "view_scene.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/itexture.h"
#include "materialsystem/MaterialSystemUtil.h"
#include <vgui/ISurface.h>
#include <vgui_controls/Panel.h>
#include <time.h>
#include "tier1/callqueue.h"
#include "scp_screen_fx.h"

static ConVar scp_vhs("scp_vhs", "0", FCVAR_ARCHIVE, "Enable the native VHS camera effect.");
static ConVar scp_vhs_strength("scp_vhs_strength", "1", FCVAR_ARCHIVE,
    "VHS signal degradation strength.", true, 0.0f, true, 1.0f);
static ConVar scp_vhs_hud("scp_vhs_hud", "1", FCVAR_ARCHIVE,
    "Show gameplay HUD while recording VHS. The timestamp has its own switch.");
static ConVar scp_vhs_timestamp("scp_vhs_timestamp", "1", FCVAR_ARCHIVE,
    "Show the VHS camera date and time.");

// Camera-local civil time. Avoid mktime so historical dates and midnight
// rollovers do not depend on the computer's daylight saving rules.
namespace VHSClock
{
    struct Date { int day, month, year; };
    static int MonthDays(int month, int year)
    {
        static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        return days[month-1] + (month == 2 && leap);
    }

    static bool Parse(const char *s, bool clock, int &a, int &b, int &c)
    {
        const char sep = clock ? ':' : '.';
        int part[3] = {};
        for (int i = 0; i < 3; ++i)
        {
            if (clock && i == 2 && !*s) break;
            if (i && *s++ != sep) return false;
            int digits = 0;
            while (*s >= '0' && *s <= '9')
            {
                if (++digits > (i == 2 && !clock ? 4 : 2)) return false;
                part[i] = part[i]*10 + (*s++ - '0');
            }
            if (!digits) return false;
        }
        if (*s) return false;
        a = part[0]; b = part[1]; c = part[2];
        if (clock) return a < 24 && b < 60 && c < 60;
        return c >= 1 && b >= 1 && b <= 12 && a >= 1 && a <= MonthDays(b,c);
    }

    static bool Automatic(const char *s) { return !*s || !Q_stricmp(s, "auto"); }
    static bool resetTime = true, resetDate = true;
    static void Changed(IConVar *var, const char *oldValue, float)
    {
        ConVar *setting = static_cast<ConVar *>(var);
        const bool clock = !Q_stricmp(setting->GetName(), "scp_vhs_time");
        const char *s = setting->GetString();
        int a,b,c;
        if (!Automatic(s) && !Parse(s,clock,a,b,c))
        {
            Warning("%s: expected %s or auto\n", setting->GetName(), clock ? "HH:MM[:SS]" : "DD.MM.YYYY");
            // Restoring the previous string invokes this callback again.
            bool &pending = clock ? resetTime : resetDate;
            const bool wasPending = pending;
            setting->SetValue(oldValue ? oldValue : "auto");
            pending = wasPending;
            return;
        }
        if (clock) resetTime = true;
        else resetDate = true;
    }

    static ConVar cameraTime("scp_vhs_time", "auto", FCVAR_ARCHIVE,
        "VHS start time HH:MM or HH:MM:SS, auto for local time.", Changed);
    static ConVar cameraDate("scp_vhs_date", "auto", FCVAR_ARCHIVE,
        "VHS start date DD.MM.YYYY, auto for the local date.", Changed);

    static void Update(tm &local, time_t now)
    {
        static time_t start;
        static int initial, previousDay;
        static Date date;
        const bool customTime = !Automatic(cameraTime.GetString());
        const bool customDate = !Automatic(cameraDate.GetString());
        int seconds = local.tm_hour*3600 + local.tm_min*60 + local.tm_sec;
        int day = local.tm_yday;
        if (customTime)
        {
            if (resetTime)
            {
                int h,m,s;
                if (!Parse(cameraTime.GetString(),true,h,m,s)) return;
                initial = h*3600 + m*60 + s;
                start = now;
            }
            const time_t elapsed = initial + MAX(time_t(0), now-start);
            seconds = int(elapsed % 86400);
            day = int(elapsed / 86400);
        }
        if (resetDate || (!customDate && (!customTime || resetTime)))
        {
            date = {local.tm_mday,local.tm_mon+1,local.tm_year+1900};
            if (customDate) Parse(cameraDate.GetString(),false,date.day,date.month,date.year);
        }
        else if (!resetTime)
        {
            int count = customTime ? day-previousDay : int(day != previousDay);
            while (count-- > 0)
            {
                if (++date.day <= MonthDays(date.month,date.year)) continue;
                date.day = 1;
                if (++date.month <= 12) continue;
                date.month = 1;
                date.year = date.year % 9999 + 1;
            }
        }
        previousDay = day;
        resetTime = resetDate = false;
        local.tm_hour = seconds/3600;
        local.tm_min = seconds/60%60;
        local.tm_sec = seconds%60;
        local.tm_mday = date.day;
        local.tm_mon = date.month-1;
        local.tm_year = date.year-1900;
    }
}

static bool VHSWorldVisible()
{
    static ConVarRef cubemaps("building_cubemaps");
    return scp_vhs.GetBool() && scp_vhs_strength.GetFloat() > 0.0f &&
        engine->IsInGame() && !engine->IsLevelMainMenuBackground() &&
        !(cubemaps.IsValid() && cubemaps.GetBool());
}

// Use the manager for level lifetime and enable state. Draw once after
// the in-game VGUI pass so the camera records the HUD and timestamp too.
class CSCPVHSEffect : public IScreenSpaceEffect
{
public:
    void Init() OVERRIDE
    {
        CreateInterfaceFn factory = Sys_GetFactory("shaderapidx11.dll");
        m_Native = factory ? static_cast<IScpScreenFX *>(factory("ScpScreenFX005", NULL)) : NULL;
        if (m_Native) return;
        m_Material.Init("effects/scp_vhs", TEXTURE_GROUP_OTHER);
        m_Ready = m_Material && !m_Material->IsErrorMaterial();
        const char *names[] = { "$c0_x", "$c0_y", "$c0_z", "$c0_w",
            "$c1_x", "$c1_y", "$c1_z", "$c1_w", "$c2_x" };
        for (int i = 0; i < ARRAYSIZE(names) && m_Ready; ++i)
        {
            bool found = false;
            m_Params[i] = m_Material->FindVar(names[i], &found, false);
            m_Ready = found;
        }
        if (!m_Ready) Warning("SCP VHS: effects/scp_vhs material is unavailable; effect skipped.\n");
    }

    void Shutdown() OVERRIDE { m_Native = NULL; m_Ready = false; m_Material.Shutdown(); }
    void Enable(bool enabled) OVERRIDE { m_Enabled = enabled; }
    // The manager saves this flag at startup. The archived toggle is checked in VHSWorldVisible().
    bool IsEnabled() OVERRIDE { return m_Enabled; }
    void SetParameters(KeyValues *) OVERRIDE {}

    void Render(int, int, int, int) OVERRIDE {}

    void DrawAfterHUD(int w, int h)
    {
        if (!IsEnabled() || !VHSWorldVisible() || w < 64 || h < 64) return;
        const float seconds = fmodf(gpGlobals->realtime, 4096.0f);
        if (m_Native)
        {

            CMatRenderContextPtr ctx(materials);
            ctx->Flush(false);
            if (ICallQueue *queue = ctx->GetCallQueue())
                queue->QueueCall(m_Native, &IScpScreenFX::VHS, w, h, seconds, scp_vhs_strength.GetFloat());
            else
                m_Native->VHS(w, h, seconds, scp_vhs_strength.GetFloat());
            return;
        }
        if (!m_Ready) return;
        Rect_t source;
        UpdateScreenEffectTexture(0, 0, 0, w, h, false, &source);
        ITexture *texture = GetFullFrameFrameBufferTexture(0);
        if (!texture || texture->IsError()) return;
        const float tw = (float)texture->GetActualWidth();
        const float th = (float)texture->GetActualHeight();
        if (tw <= 0.0f || th <= 0.0f || source.width <= 0 || source.height <= 0) return;
        const float frameWidth = MIN((float)w, h * (64.0f / 45.0f));
        const float frameFraction = frameWidth / w;
        const float values[] = { seconds, 720.0f / frameFraction, 576.0f,
            scp_vhs_strength.GetFloat(), source.x / tw, source.y / th,
            source.width / tw, source.height / th, frameFraction };
        for (int i = 0; i < ARRAYSIZE(values); ++i) m_Params[i]->SetFloatValue(values[i]);
        CMatRenderContextPtr context(materials);
        context->DrawScreenSpaceRectangle(m_Material, 0, 0, w, h,
            source.x, source.y, source.x + source.width - 1, source.y + source.height - 1,
            texture->GetActualWidth(), texture->GetActualHeight());
    }

private:
    IScpScreenFX *m_Native = NULL;
    CMaterialReference m_Material;
    IMaterialVar *m_Params[9] = {};
    bool m_Ready = false;
    bool m_Enabled = true;
};

ADD_SCREENSPACE_EFFECT(CSCPVHSEffect, scp_vhs_camera);

bool SCPVHSHidesHUD()
{
    return !scp_vhs_hud.GetBool() && scp_vhs_camera_effect.IsEnabled() && VHSWorldVisible();
}

int SCPVHSInset(int width, int height)
{
    if (!scp_vhs_camera_effect.IsEnabled() || !VHSWorldVisible()) return 0;
    return MAX(0, (width - height * 64 / 45) / 2);
}

void SCPDrawVHSAfterHUD(int width, int height)
{
    scp_vhs_camera_effect.DrawAfterHUD(width, height);
}

class CHudVHSTimestamp : public CHudElement, public vgui::Panel
{
    DECLARE_CLASS_SIMPLE(CHudVHSTimestamp, vgui::Panel);
public:
    CHudVHSTimestamp(const char *name) : CHudElement(name), BaseClass(NULL, "HudVHSTimestamp")
    {
        SetLayoutInCode();
        SetParent(g_pClientMode->GetViewport());
        SetPaintBackgroundEnabled(false);
        SetMouseInputEnabled(false);
        SetKeyBoardInputEnabled(false);
        SetHiddenBits(HIDEHUD_ALL);
    }

    void VidInit() OVERRIDE { m_FontTall = 0; }
    bool ShouldDraw() OVERRIDE
    {
        return scp_vhs_camera_effect.IsEnabled() && VHSWorldVisible() && scp_vhs_timestamp.GetBool() &&
            !engine->Con_IsVisible() && !enginevgui->IsGameUIVisible() && CHudElement::ShouldDraw();
    }

    void OnThink() OVERRIDE
    {
        int w, h;
        vgui::surface()->GetScreenSize(w, h);
        SetBounds(0, 0, w, h);
        const int tall = clamp((int)(80.0f * h / 720.0f), 24, 240);
        if (m_FontTall != tall)
        {
            vgui::surface()->AddCustomFontFile("Real Vhs Font", "resource/fonts/realvhsfont_regular.ttf");
            if (!m_Font) m_Font = vgui::surface()->CreateFont();
            if (!vgui::surface()->SetFontGlyphSet(m_Font, "Real Vhs Font", tall, 500, 0, 0,
                vgui::ISurface::FONTFLAG_ANTIALIAS | vgui::ISurface::FONTFLAG_CUSTOM, 0x20, 0x7E))
                vgui::surface()->SetFontGlyphSet(m_Font, "Consolas", tall, 500, 0, 0,
                    vgui::ISurface::FONTFLAG_ANTIALIAS, 0x20, 0x7E);
            m_FontTall = tall;
        }
    }

    void Paint() OVERRIDE
    {
        if (!m_Font) return;
        const time_t stamp = time(NULL);
        if (stamp != m_LastStamp || VHSClock::resetTime || VHSClock::resetDate)
        {
            struct tm date;
#ifdef _WIN32
            if (localtime_s(&date, &stamp) != 0) return;
#else
            if (!localtime_r(&stamp, &date)) return;
#endif
            VHSClock::Update(date, stamp);
            V_snwprintf(m_Time, ARRAYSIZE(m_Time), L"%02d:%02d:%02d", date.tm_hour, date.tm_min, date.tm_sec);
            V_snwprintf(m_Date, ARRAYSIZE(m_Date), L"%02d.%02d.%04d", date.tm_mday, date.tm_mon + 1, date.tm_year + 1900);
            m_LastStamp = stamp;
        }
        const int frameWidth = MIN(GetWide(), (GetTall() * 64) / 45);
        const int frameLeft = (GetWide() - frameWidth) / 2;
        const int x = frameLeft + (int)(frameWidth * 0.151f);
        const int y = (int)(GetTall() * 0.716f);
        DrawStamp(m_Time, x, y);
        DrawStamp(m_Date, x, y + (int)(m_FontTall * 0.56f));
    }

private:
    void DrawStamp(const wchar_t *text, int x, int y)
    {
        auto *surface = vgui::surface();
        surface->DrawSetTextFont(m_Font);
        // Tight character spacing and a delayed dark edge like a recorder OSD.
        const int step = MAX(1, m_FontTall / 36);
        const auto layer = [&](int offset, int level, int alpha)
        {
            surface->DrawSetTextColor(level, level, level, alpha);
            float pen = (float)(x + offset);
            for (const wchar_t *p = text; *p; ++p)
            {
                surface->DrawSetTextPos((int)pen, y);
                surface->DrawPrintText(p, 1);
                pen += surface->GetCharacterWidth(m_Font, *p) * 0.82f;
            }
        };
        layer(2 * step, 0, 195);
        layer(-3 * step, 255, 20);
        layer(-step, 255, 45);
        layer(0, 255, 240);
    }
    vgui::HFont m_Font = 0;
    int m_FontTall = 0;
    time_t m_LastStamp = 0;
    wchar_t m_Time[32] = {};
    wchar_t m_Date[32] = {};
};

DECLARE_HUDELEMENT(CHudVHSTimestamp);
