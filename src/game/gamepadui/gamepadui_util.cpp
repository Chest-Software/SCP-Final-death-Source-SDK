#include "gamepadui_util.h"
#include "gamepadui_interface.h"

#include "tier0/icommandline.h"
#include "tier1/strtools.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// Josh: Unused, but referenced by imageutils.cpp
// SDK2013: not necessary here (Madi)
#ifdef HL2_RETAIL
class IVEngineClient* engine = NULL;
#endif

// Josh: Copied verbatim from basically every other module
// we have on this planet.
const char *COM_GetModDirectory()
{
    static char szModDir[ MAX_PATH ] = {};
    if ( V_strlen( szModDir ) == 0 )
    {
        const char *pszGameDir = CommandLine()->ParmValue("-game", CommandLine()->ParmValue( "-defaultgamedir", "hl2" ) );
        V_strncpy( szModDir, pszGameDir, sizeof(szModDir) );
        if ( strchr( szModDir, '/' ) || strchr( szModDir, '\\' ) )
        {
            V_StripLastDir( szModDir, sizeof(szModDir) );
            int nDirLen = V_strlen( szModDir );
            V_strncpy( szModDir, pszGameDir + nDirLen, sizeof(szModDir) - nDirLen );
        }
    }

    return szModDir;
}

int DrawPrintWrappedText(vgui::HFont font, int pX, int pY, const wchar_t* pszText, int nLength, int nMaxWidth, bool bDraw)
{
    // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    if ( !pszText || nLength <= 0 ) return 0;
    const int lineHeight = vgui::surface()->GetFontTall( font );
    int extraY = 0, start = 0;
    while ( start < nLength && pszText[start] )
    // ---> Chest-Software
    {
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        int end = start, width = 0, space = -1;
        while ( end < nLength && pszText[end] && pszText[end] != L'\n' )
        // ---> Chest-Software
        {
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if ( pszText[end] == L' ' ) space = end;
            width += vgui::surface()->GetCharacterWidth( font, pszText[end] );
            if ( width > nMaxWidth && end > start )
            // ---> Chest-Software
            {
                // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
                if ( space > start ) end = space;
                break;
                // ---> Chest-Software
            }
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            ++end;
            // ---> Chest-Software
        }
        // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
        if ( bDraw && end > start )
        {
            vgui::surface()->DrawSetTextPos( pX, pY + extraY );
            vgui::surface()->DrawPrintText( pszText + start, end - start );
        }
        if ( end >= nLength || !pszText[end] ) break;
        // Always consume at least one code unit, even in a zero-width panel.
        start = end + ( pszText[end] == L' ' || pszText[end] == L'\n' ? 1 : 0 );
        extraY += lineHeight;
        // ---> Chest-Software
    }
    return extraY;
}

int NextPowerOfTwo( int v )
{
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    return ++v;
}
