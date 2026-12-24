//========= HL2RPM ============================================================//
//
// Custom FPS counter HUD element in the M6 look (hl2rpm_ui.h), toggled by
// cl_rpm_fps (Options -> Effects -> FPS counter).
//
//=============================================================================//
#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "iclientmode.h"
#include "hl2rpm_ui.h"
#include "deferred/deferred_inspect.h"
#include <vgui/ILocalize.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>
#include <vgui/IScheme.h>
#include "tier0/platform.h"
#include "tier1/fmtstr.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;
using namespace RPMUI;

static ConVar cl_rpm_fps( "cl_rpm_fps", "0", FCVAR_ARCHIVE, "HL2RPM: show custom FPS counter in the top-right corner (0 = off, 1 = on)" );

class CHudRPMFPS : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudRPMFPS, Panel );
public:
	CHudRPMFPS( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudRPMFPS" )
	{
		SetParent( g_pClientMode->GetViewport() );
		SetHiddenBits( 0 );
		ResetCounters();
	}

	virtual void LevelInit()
	{
		ResetCounters();
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		LoadFonts( pScheme );
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		int w, h;
		surface()->GetScreenSize( w, h );
		SetBounds( 0, 0, w, h );
	}

	virtual bool ShouldDraw()
	{
		return ( cl_rpm_fps.GetBool() || DeferredInspectorActive() ) && CHudElement::ShouldDraw();
	}

	virtual void Paint()
	{
		const double flNow = Plat_FloatTime();
		if ( DeferredInspectorActive() )
			DrawMaterialInfo( flNow );
		if ( !cl_rpm_fps.GetBool() )
			return;

		if ( m_flLastSample <= 0.0 )
		{
			m_flLastSample = flNow;
			const float flDt = clamp( gpGlobals->absoluteframetime, 0.0005f, 0.5f );
			m_flFPS = 1.0f / flDt;
			m_flFrameMs = flDt * 1000.0f;
		}
		else
		{
			m_nFrames++;
			const double flElapsed = flNow - m_flLastSample;
			if ( flElapsed >= 0.25 )
			{
				// Ignore large stalls (e.g. map load / alt-tab) instead of showing 0 FPS for a cycle
				if ( flElapsed < 2.0 && m_nFrames > 0 )
				{
					m_flFPS = (float)( m_nFrames / flElapsed );
					m_flFrameMs = (float)( ( flElapsed / m_nFrames ) * 1000.0 );
				}
				m_nFrames = 0;
				m_flLastSample = flNow;
			}
		}

		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		const Palette_t &p = Pal();
		const int iFPS = Max( 0, (int)( m_flFPS + 0.5f ) );
		const Color c = ( iFPS >= 55 ) ? p.good : ( iFPS >= 30 ) ? p.accent : p.bad;

		const int w = Sc( 150 ), h = Sc( 34 );
		const int x = sw - Sc( 20 ) - w, y = Sc( 20 );
		Plate( x, y, w, h, 200, Sc( 6 ) );
		Rect( x + Sc( 2 ), y + Sc( 6 ), Sc( 3 ), h - Sc( 12 ), c );

		Spaced( F_SMALL, x + Sc( 12 ), y + Sc( 9 ), p.dim, "FPS", Sc( 1 ) );
		Text( F_TEXT, x + Sc( 44 ), y + Sc( 7 ), c, CFmtStr( "%d", iFPS ), true );
		Text( F_SMALL, x + w - Sc( 10 ), y + Sc( 9 ), p.dim, CFmtStr( "%.1f ms", m_flFrameMs ), false, 2 );
	}

private:
	void ResetCounters()
	{
		m_flNextCheck = -1.0;
		m_Info = DeferredInspection();
		m_flLastSample = 0.0;
		m_nFrames = 0;
		m_flFPS = 0.0f;
		m_flFrameMs = 0.0f;
	}

	void DrawMaterialInfo( double now );
	double m_flNextCheck;
	DeferredInspection m_Info;
	double m_flLastSample;
	int m_nFrames;
	float m_flFPS;
	float m_flFrameMs;
};

void CHudRPMFPS::DrawMaterialInfo( double now )
{
	if ( now >= m_flNextCheck )
	{
		// No scans of the material registry and no GPU readback. A model
		// may have multiple skins, so display counts instead of guessing.
		DeferredInspectAim( m_Info );
		m_flNextCheck = now + 0.1;
	}
	const DeferredInspection &d = m_Info;
	const Palette_t &p = Pal();
	// FindAsUTF8 reuses one conversion buffer for successive tokens.
	char labels[16][128];
	int count = 0;
	auto label = [&]( const char *key ) -> const char *
	{
		const char *s = g_pVGuiLocalize->FindAsUTF8( key );
		if ( count >= ARRAYSIZE( labels ) )
			return key;
		V_strncpy( labels[count], s && *s ? s : key, sizeof( labels[0] ) );
		return labels[count++];
	};
	const char *off = label( "#HL2RPM_Gfx_Off" );
	const char *place = d.target == DeferredInspection::SKY ? label( "#HL2RPM_Gfx_HitSky" )
		: d.target == DeferredInspection::WATER ? label( "#HL2RPM_Gfx_HitWater" )
		: label( "#HL2RPM_Gfx_NoHit" );
	const char *name = d.name[0] ? d.name : place;
	// BSP patch paths can exceed 100 characters. Show the original leaf
	// name instead of cutting off the part that differs from its neighbours.
	char base[sizeof( d.name )];
	if ( !V_strnicmp( name, "maps/", 5 ) )
	{
		V_strncpy( base, V_UnqualifiedFileName( name ), sizeof( base ) );
		char *z = V_strrchr( base, '_' );
		for ( int i = 0; z && i < 2; ++i )
		{
			*z = 0;
			z = V_strrchr( base, '_' );
		}
		int a, b, c;
		if ( z && sscanf( V_UnqualifiedFileName( name ) + ( z - base ), "_%d_%d_%d", &a, &b, &c ) == 3 )
		{
			*z = 0;
			name = base;
		}
	}
	const bool group = d.target == DeferredInspection::PROP && d.candidates > 1;
	const char *workflow = d.packed ? "MRAO" : d.phong ? "Phong" : d.multi ? "MultiBlend" : label( "#HL2RPM_Gfx_Scalar" );
	char a[256], b[256], c[256], e[256];
	if ( group )
	{
		V_snprintf( a, sizeof( a ), "%s %d    MRAO %d    PBR %s", label( "#HL2RPM_Gfx_AllSkins" ),
			d.candidates, d.packed, d.pbr ? label( "#HL2RPM_Gfx_On" ) : off );
		V_snprintf( b, sizeof( b ), "%s %d    %s %d", label( "#HL2RPM_Gfx_NormalMaps" ),
			d.normals, label( "#HL2RPM_Gfx_HeightMaps" ), d.height );
	}
	else if ( d.opaque )
	{
		V_snprintf( a, sizeof( a ), "%s   /   %s   /   PBR %s", d.shader, workflow, d.pbr ? label( "#HL2RPM_Gfx_On" ) : off );
		V_snprintf( b, sizeof( b ), "%s %d    %s %d    POM %s", label( "#HL2RPM_Gfx_NormalMaps" ), d.normals,
			label( "#HL2RPM_Gfx_HeightMaps" ), d.height, d.height && d.pom ? label( "#HL2RPM_Gfx_Ready" ) : off );
	}
	else
	{
		V_strncpy( a, d.shader[0] ? d.shader : label( d.target == DeferredInspection::PROP ?
			"#HL2RPM_Gfx_NoData" : "#HL2RPM_Gfx_OtherPass" ), sizeof( a ) );
		b[0] = 0;
	}

	const char *probe = label( "#HL2RPM_Gfx_NearProbe" );
	if ( d.local > 0 )
		V_snprintf( c, sizeof( c ), "%s %d/%d   %d px   %s%s", probe, d.local, d.probes, d.texels,
			d.timed ? "ToD" : "BSP", d.parallax ? " + PCC" : "" );
	else
		V_snprintf( c, sizeof( c ), "%s   %s", probe, label( "#HL2RPM_Gfx_NoneActive" ) );
	V_snprintf( e, sizeof( e ), "%s   %s", label( "#HL2RPM_Gfx_MapLight" ),
		!d.baked ? off : d.split ? label( "#HL2RPM_Gfx_VradSplit" ) : d.field ? "VRAD + GI (.fpgi)" : "VRAD" );

	int sw, sh;
	surface()->GetScreenSize( sw, sh );
	const int pad = Sc( 14 );
	const int row = Max( Sc( 24 ), LineHeight( F_TEXT, 3 ) );
	const int title = Max( Sc( 27 ), LineHeight( F_TEXT, 4 ) );
	const int w = Min( sw - 2 * Sc( 20 ), Sc( 464 ) );
	const bool facade = d.glass && !group;
	const int h = 2 * pad + title + ( ( b[0] ? 4 : 3 ) + ( facade ? 1 : 0 ) ) * row + Sc( 8 );
	const int x = sw - Sc( 20 ) - w;
	const int y = cl_rpm_fps.GetBool() ? Sc( 62 ) : Sc( 20 );
	const int tx = x + pad, tw = w - 2 * pad;
	Plate( x, y, w, h, 244, Sc( 6 ) );
	Rect( x + Sc( 2 ), y + Sc( 7 ), Sc( 3 ), h - Sc( 14 ), p.accent );
	int ty = y + pad;
	Text( F_TEXT, tx, ty, p.accent, name, false, 0, tw );
	ty += title;
	Text( F_TEXT, tx, ty, p.text, a, false, 0, tw );
	ty += row;
	if ( b[0] )
	{
		Text( F_TEXT, tx, ty, p.text, b, false, 0, tw );
		ty += row;
	}
	if ( facade )
	{
		const char *source[] = { "", "Roughness", "1 - Base.a", "Normal.a", "EnvmapMask.r", "100%" };
		char pane[192];
		V_snprintf( pane, sizeof( pane ), "%s   %s", label( "#HL2RPM_Gfx_GlassMask" ),
			d.glassActive ? source[clamp( d.glass, 0, 5 )] : off );
		Text( F_TEXT, tx, ty, p.text, pane, false, 0, tw );
		ty += row;
	}
	Line( tx, ty + Sc( 2 ), tw, p.faint );
	ty += Sc( 8 );
	Text( F_TEXT, tx, ty, p.text, c, false, 0, tw );
	Text( F_TEXT, tx, ty + row, p.text, e, false, 0, tw );

	// Aim point also works in the unarmed parts of the campaign.
	Rect( sw / 2 - 2, sh / 2 - 2, 5, 5, Color( 0, 0, 0, 165 ) );
	Rect( sw / 2 - 1, sh / 2 - 1, 3, 3, p.accent );
}

DECLARE_HUDELEMENT( CHudRPMFPS );
