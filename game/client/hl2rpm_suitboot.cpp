//========= HL2RPM ============================================================//
//
// Purpose: Applies per-suit HUD colors to the standard HL2 HUD elements
//          (Health, Suit/Battery, Aux Power, Ammo, Flashlight, Crosshair).
//
//   HEV     -> classic HL2 golden-amber (default HUD scheme)
//   PCV     -> Opposing Force green
//   Combine -> Overwatch cyan-blue
//   Elite   -> Overwatch Elite crimson red
//   Worker  -> Industrial amber-orange
//   Hazmat  -> Dosimeter lime-green
//
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "hud_crosshair.h"
#include "hl2rpm_ui.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace RPMUI;

extern int RPMUI_SuitTheme();

class CRPMSuitThemeSystem : public CAutoGameSystemPerFrame
{
public:
	CRPMSuitThemeSystem() : CAutoGameSystemPerFrame( "CRPMSuitThemeSystem" ) { m_iApplied = -1; }

	virtual void LevelInitPostEntity()
	{
		m_iApplied = -1;
	}

	static Color ThemeColor( int theme )
	{
		switch ( theme )
		{
		case THEME_PCV:     return Color( 110, 235, 110, 255 );
		case THEME_COMBINE: return Color(  90, 215, 240, 255 );
		case THEME_ELITE:   return Color( 245,  85,  70, 255 );
		case THEME_WORKER:  return Color( 245, 175,  45, 255 );
		case THEME_HAZMAT:  return Color( 185, 235,  65, 255 );
		}
		return Color( 255, 220, 0, 255 );
	}

	virtual void Update( float frametime )
	{
		if ( !engine->IsInGame() || !C_BasePlayer::GetLocalPlayer() )
			return;

		const int theme = CurrentTheme();
		const bool bColored = ( theme == THEME_PCV || theme == THEME_COMBINE || theme == THEME_ELITE || IsWorkTheme( theme ) );
		const Color want = bColored ? ThemeColor( theme ) : gHUD.m_clrDefaultNormal;
		if ( theme != m_iApplied || gHUD.m_bCombineSuitActive != bColored || gHUD.m_clrNormal != want )
		{
			gHUD.m_bCombineSuitActive = bColored;
			gHUD.m_clrNormal = want;
			gHUD.m_clrYellowish = bColored ? want : gHUD.m_clrDefaultYellowish;
			CHudCrosshair *pCross = GET_HUDELEMENT( CHudCrosshair );
			if ( pCross )
			{
				if ( bColored && gHUD.GetIcon( "crosshair_default" ) )
					pCross->SetCrosshair( gHUD.GetIcon( "crosshair_default" ), want );
				else
					pCross->ResetCrosshair();
			}
			m_iApplied = theme;
		}
	}

	int m_iApplied;
};

static CRPMSuitThemeSystem g_RPMSuitThemeSystem;
