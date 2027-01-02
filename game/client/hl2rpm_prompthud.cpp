//========= HL2RPM ============================================================//
//
// The use prompt under the crosshair (M6), in the look of hl2rpm_ui.h:
//
//      [E] ГОВОРИТЬ            [E] ОТКРЫТЬ             [E] ВЗЯТЬ
//        Болтун                  Шкафчик                 Аптечка   0,5 кг
//                                Заперто · Взлом 50
//
// The server says what USE would do (user message "RPMPrompt", hl2rpm_prompt.cpp);
// the key is the one bound to +use.
//
//=============================================================================//
#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "iclientmode.h"
#include "timecycle/env_timecycle.h"
#include "igamesystem.h"
#include <vgui/IInput.h>
#include <vgui_controls/Panel.h>
#include "usermessages.h"
#include "hl2rpm_ui.h"
#include "hl2rpm_items.h"
#include "hl2rpm_prompt.h"
#include <vgui/ISurface.h>
#include <vgui/IScheme.h>
#include "tier1/fmtstr.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;
using namespace RPMUI;

static bool RestIsOpen();
extern bool HL2RPM_IsDialogOpen();
extern bool RPMMenu_IsOpen();
extern bool RPMLoot_IsOpen();
extern bool RPMLockpick_IsOpen();

static ConVar cl_rpm_prompt( "cl_rpm_prompt", "1", FCVAR_ARCHIVE, "HL2RPM: the use prompt under the crosshair" );

struct PromptState_t
{
	int verb, flags, level;
	char name[128], key[128];
	float weight;
	float changed;
};
static PromptState_t s_Prompt, s_Shown;		// the last message / what is on screen (it fades out)

static void __MsgFunc_RPMPrompt( bf_read &msg )
{
	PromptState_t p;
	p.verb = msg.ReadByte();
	p.flags = msg.ReadByte();
	p.level = msg.ReadShort();
	msg.ReadString( p.name, sizeof( p.name ) );
	msg.ReadString( p.key, sizeof( p.key ) );
	p.weight = msg.ReadFloat();
	p.changed = gpGlobals->realtime;
	s_Prompt = p;
	if ( p.verb != PV_NONE )
		s_Shown = p;
}

static bool IsRussian() { return !Q_stricmp( RPMItems::Language(), "russian" ); }
#define TR( en, ru ) ( IsRussian() ? ( ru ) : ( en ) )

static const char *VerbName( int verb )
{
	switch ( verb )
	{
	case PV_TALK: return TR( "Talk", "Говорить" );
	case PV_SEARCH: return TR( "Search", "Обыскать" );
	case PV_OPEN: return TR( "Open", "Открыть" );
	case PV_OPEN_DOOR: return TR( "Open", "Открыть" );
	case PV_CLOSE_DOOR: return TR( "Close", "Закрыть" );
	case PV_TAKE: return TR( "Take", "Взять" );
	case PV_USE: return TR( "Use", "Использовать" );
	case PV_READ: return TR( "Read", "Прочесть" );
	case PV_CONFIRM: return TR( "Confirm", "Подтвердить" );
	case PV_BOARD: return TR( "Board train", "Сесть в поезд" );
	case PV_SIT: return TR( "Sit", "Сесть" );
	case PV_REST: return TR( "Rest", "Отдохнуть" );
	case PV_LIE: return TR( "Lie down", "Лечь" );
	case PV_LEAN: return TR( "Lean", "Прислониться" );
	case PV_STAND: return TR( "Stand up", "Встать" );
	}
	return "";
}

class CHudRPMPrompt : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudRPMPrompt, Panel );
public:
	CHudRPMPrompt( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudRPMPrompt" )
	{
		SetParent( g_pClientMode->GetViewport() );
		SetHiddenBits( HIDEHUD_PLAYERDEAD );
		s_Prompt.verb = s_Shown.verb = PV_NONE;
		s_Prompt.changed = s_Shown.changed = 0.0f;
	}

	virtual void Init()
	{
		usermessages->HookMessage( "RPMPrompt", __MsgFunc_RPMPrompt );
	}

	virtual void LevelInit()
	{
		s_Prompt.verb = s_Shown.verb = PV_NONE;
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

	// 0..1: in while there is a target, out after it is gone
	float Alpha()
	{
		float t = gpGlobals->realtime - s_Prompt.changed;
		if ( s_Prompt.verb != PV_NONE )
			return Ramp( s_Prompt.changed, 0.12f );
		return 1.0f - clamp( t / 0.2f, 0.0f, 1.0f );
	}

	virtual bool ShouldDraw()
	{
		// Consent to a consequence remains visible if routine hints are off.
		if ( !cl_rpm_prompt.GetBool() && s_Shown.verb != PV_CONFIRM && s_Shown.verb != PV_BOARD )
			return false;
		if ( !CHudElement::ShouldDraw() || s_Shown.verb == PV_NONE )
			return false;
		if ( RestIsOpen() || HL2RPM_IsDialogOpen() || RPMMenu_IsOpen() || RPMLoot_IsOpen() || RPMLockpick_IsOpen() )
			return false;
		return Alpha() > 0.0f;
	}

	virtual void Paint()
	{
		const Palette_t &p = Pal();
		const PromptState_t &s = s_Shown;
		float a = Alpha();
		int sw, sh;
		GetSize( sw, sh );
		const bool resident = s.verb == PV_TALK || s.verb == PV_NPC_ACTION;
		const bool document = s.verb == PV_READ;

		// the key bound to +use
		const char *bind = engine->Key_LookupBinding( "+use" );
		char key[16];
		Q_strncpy( key, bind && bind[0] ? bind : "e", sizeof( key ) );
		Q_strupr( key );
		// somebody's container (flag 8, the owner in the key field): stealing, in red
		const bool steal = ( s.flags & 8 ) != 0;
		const bool lockedDoor = ( s.verb == PV_OPEN_DOOR || s.verb == PV_CLOSE_DOOR ) &&
		                        s.flags == 1 && s.level <= 0 && !s.key[0];
		const char *verb = s.verb == PV_NPC_ACTION && s.key[0] ? s.key :
		                   lockedDoor ? TR( "Locked", "Заперто" ) :
		                   steal ? TR( "Steal", "Украсть" ) : VerbName( s.verb );

		// lines: verb / name (+ weight) / lock or empty
		CUtlString line2 = s.name;
		CUtlString weight;
		if ( s.verb == PV_TAKE && s.weight > 0.0f )
		{
			if ( s.weight < 0.1f )
				weight.Format( TR( "%.0f g", "%.0f г" ), s.weight * 1000.0f );
			else
				weight.Format( TR( "%.1f kg", "%.1f кг" ), s.weight );
		}
		const bool decision = s.verb == PV_CONFIRM || s.verb == PV_BOARD;
		CUtlString line3 = s.verb == PV_BOARD ? s.key : "";
		bool bad = false;
		if ( s.flags & 1 )
		{
			bad = true;
			if ( s.flags & 4 )
				line3 = s.key[0] ? CUtlString( CFmtStr( TR( "Jammed \xc2\xb7 needs %s", "Заклинило · нужен «%s»" ), s.key ) ) : CUtlString( TR( "Jammed", "Заклинило" ) );
			else if ( s.level > 0 && s.key[0] )
				line3.Format( TR( "Locked \xc2\xb7 Lockpick %d or %s", "Заперто · Взлом %d или «%s»" ), s.level, s.key );
			else if ( s.level > 0 )
				line3.Format( TR( "Locked \xc2\xb7 Lockpick %d", "Заперто · Взлом %d" ), s.level );
			else if ( s.key[0] )
				line3.Format( TR( "Locked \xc2\xb7 needs %s", "Заперто · нужен «%s»" ), s.key );
			else if ( !lockedDoor )
				line3 = TR( "Locked", "Заперто" );
		}
		else if ( s.flags & 2 )
			line3 = TR( "Empty", "Пусто" );
		if ( steal )
		{
			CUtlString owner;
			owner.Format( TR( "Owner: %s", "Владелец: %s" ), s.key );
			line3 = line3.Length() ? CUtlString( CFmtStr( "%s \xc2\xb7 %s", line3.Get(), owner.Get() ) ) : owner;
		}

		const int track = Sc( 2 );
		int keyW = TextWidth( F_SMALL, key ) + Sc( 12 );
		int verbW = SpacedWidth( F_TAB, verb, track );
		int w1 = lockedDoor ? verbW : keyW + Sc( 10 ) + verbW;
		int w2 = line2.Length() ? TextWidth( F_TEXT, line2 ) + ( weight.Length() ? TextWidth( F_SMALL, weight ) + Sc( 14 ) : 0 ) : 0;
		int w3 = line3.Length() ? TextWidth( F_SMALL, line3 ) : 0;
		const int maxText = Max( 1, sw - Sc( 96 ) );
		const bool wrap = ( decision || resident || document ) && w2 > maxText;
		if ( wrap )
			w2 = maxText;
		int boxW = Max( w1, Max( w2, w3 ) ) + Sc( 36 );
		int hTab = surface()->GetFontTall( Font( F_TAB ) ), hText = surface()->GetFontTall( Font( F_TEXT ) ), hSmall = surface()->GetFontTall( Font( F_SMALL ) );
		if ( wrap )
			hText = WrapHeight( F_TEXT, w2, line2 );
		int boxH = Sc( 12 ) + hTab + ( line2.Length() ? Sc( 4 ) + hText : 0 ) + ( line3.Length() ? Sc( 4 ) + hSmall : 0 ) + Sc( 12 );
		// Leave the crosshair and any text printed below it unobstructed.
		// Side labels stay still as a person moves or a page comes closer.
		const bool side = resident || document;
		const int cx = side ? Min( sw / 2 + Sc( 148 ) + boxW / 2, sw - Sc( 24 ) - boxW / 2 ) : sw / 2;
		// The surface next to a note often carries another legible notice.
		// Keep its text clear too, independently of the camera's distance.
		const int anchorY = document ? sh * 3 / 4 : sh / 3;
		const int top = side ? Max( Sc( 16 ), Min( anchorY - boxH / 2, sh - Sc( 16 ) - boxH ) )
		                     : sh / 2 + Sc( 46 );
		const int bx = cx - boxW / 2;
		// The key and verb are pale yellow, often over a sunlit shirt or
		// a metal wagon. Keep a dark backing for ordinary interactions too.
		Plate( bx, top, boxW, boxH, (int)( ( decision ? 212 : 198 ) * a ), Sc( 7 ) );

		int y = top + Sc( 12 );
		int x = cx - w1 / 2;
		// [E]: a framed key
		if ( lockedDoor )
			Spaced( F_TAB, x, y, Fade( p.text, a ), verb, track, false );
		else
		{
			surface()->DrawSetColor( p.accent.r(), p.accent.g(), p.accent.b(), (int)( 200 * a ) );
			surface()->DrawOutlinedRect( x, y + ( hTab - hSmall ) / 2 - Sc( 2 ), x + keyW, y + ( hTab + hSmall ) / 2 + Sc( 2 ) );
			Text( F_SMALL, x + keyW / 2, y + ( hTab - hSmall ) / 2, Fade( p.accent, a ), key, false, 1 );
			Spaced( F_TAB, x + keyW + Sc( 10 ), y, Fade( bad ? p.dim : steal ? p.bad : p.accent, a ), verb, track, !bad );
		}
		y += hTab + Sc( 4 );
		if ( line2.Length() )
		{
			int nx = cx - w2 / 2;
			if ( wrap )
				Wrap( F_TEXT, nx, y, w2, Fade( p.text, a ), line2 );
			else
				nx += Text( F_TEXT, nx, y, Fade( p.text, a ), line2 );
			if ( weight.Length() )
				Text( F_SMALL, nx + Sc( 14 ), y + ( hText - hSmall ), Fade( p.dim, a ), weight );
			y += hText + Sc( 4 );
		}
		if ( line3.Length() )
			Text( F_SMALL, cx, y, Fade( bad ? p.bad : decision ? p.text : p.grey, a ), line3, false, 1 );
	}
};

DECLARE_HUDELEMENT( CHudRPMPrompt );

// The bed is drawn through the same palette, fonts and bindings as the use
// prompt. The server offers a one-shot choice and checks the bed again on OK.
class CRestWindow final : public Panel
{
	DECLARE_CLASS_SIMPLE( CRestWindow, Panel );
public:
	explicit CRestWindow( Panel *parent ) : BaseClass( parent, "RestWindow" )
	{
		SetPaintBackgroundEnabled( false );
		SetVisible( false );
	}
	void ApplySchemeSettings( IScheme *s ) override
	{
		BaseClass::ApplySchemeSettings( s );
		LoadFonts( s );
	}
	void Open( int token, float hour )
	{
		m_token = token;
		m_hour = hour;
		m_hours = 1;
		int w, h;
		surface()->GetScreenSize( w, h );
		SetBounds( 0, 0, w, h );
		SetVisible( true );
		MakePopup();
		SetZPos( 1600 );
		SetKeyBoardInputEnabled( true );
		SetMouseInputEnabled( true );
		MoveToFront();
		RequestFocus();
		SetCursor( dc_arrow );
		input()->SetCursorPos( w/2, h/2 );
		engine->ClientCmd_Unrestricted( "gameui_preventescapetoshow\n" );
		Sound( SND_OPEN );
	}
	void Dismiss( int answer = -1 )
	{
		if ( !IsVisible() )
			return;
		SetVisible( false );
		SetKeyBoardInputEnabled( false );
		SetMouseInputEnabled( false );
		engine->ClientCmd_Unrestricted( "gameui_allowescapetoshow\n" );
		if ( answer >= 0 && m_token )
		{
			engine->ClientCmd_Unrestricted( CFmtStr( "rpm_rest_choose %d %d\n", m_token, answer ) );
			Sound( answer ? SND_CLICK : SND_CLOSE );
		}
		m_token = 0;
	}
	void OnThink() override
	{
		BaseClass::OnThink();
		C_BasePlayer *p = C_BasePlayer::GetLocalPlayer();
		if ( !p || !p->IsAlive() || !engine->IsInGame() || HL2RPM_IsDialogOpen() )
			Dismiss();
	}
	void OnScreenSizeChanged( int oldW, int oldH ) override
	{
		BaseClass::OnScreenSizeChanged( oldW, oldH );
		int w, h;
		surface()->GetScreenSize( w, h );
		SetBounds( 0, 0, w, h );
	}

	enum { LESS = 1, MORE, OK, BACK };
	void Select( int act )
	{
		if ( !IsVisible() )
			return;
		if ( act == OK || act == BACK )
		{
			Dismiss( act == OK ? m_hours : 0 );
			return;
		}
		const int old = m_hours;
		m_hours = clamp( m_hours + (act == MORE ? 1 : -1), 1, 12 );
		if ( m_hours != old )
			Sound( SND_TAB );
	}
	void OnKeyCodeTyped( KeyCode key ) override
	{
		switch ( key )
		{
		case KEY_LEFT: case KEY_DOWN: case KEY_A: Select( LESS ); break;
		case KEY_RIGHT: case KEY_UP: case KEY_D: Select( MORE ); break;
		case KEY_ENTER: case KEY_PAD_ENTER: Select( OK ); break;
		case KEY_ESCAPE: Select( BACK ); break;
		default: BaseClass::OnKeyCodeTyped( key ); break;
		}
	}
	void OnMouseWheeled( int dir ) override { Select( dir > 0 ? MORE : LESS ); }
	void OnMousePressed( MouseCode code ) override
	{
		if ( code == MOUSE_RIGHT )
			Select( BACK );
		else if ( code == MOUSE_LEFT )
		{
			int x, y;
			input()->GetCursorPos( x, y );
			const Hot_t *hit = m_buttons.Hit( x, y );
			if ( hit )
				Select( hit->action );
		}
	}
	void Paint() override
	{
		int sw, sh, mx, my;
		GetSize( sw, sh );
		input()->GetCursorPos( mx, my );
		m_buttons.Begin( mx, my );
		const Palette_t &p = Pal();
		const int cx = sw/2, y = sh/2 - Sc( 116 ), left = cx-Sc( 181 ), right = cx+Sc( 181 );
		const float clock = GetTimecycle() ? GetTimecycle()->GetTimeOfDayHours() : m_hour;
		const int now = int( clock*60 ) % 1440, then = now + 60*m_hours;
		Rect( 0, 0, sw, sh, Color( 0, 0, 0, 68 ) );
		Plate( cx-Sc( 208 ), y, Sc( 416 ), Sc( 232 ) );
		Spaced( F_TAB, left, y+Sc( 19 ), p.accent, TR( "REST", "ОТДЫХ" ), Sc( 2 ) );
		Text( F_TEXT, right, y+Sc( 21 ), p.text, CFmtStr( "%02d:%02d", now/60, now%60 ), false, 2 );
		Line( left, y+Sc( 55 ), right-left, p.faint );

		m_buttons.Button( left, y+Sc( 74 ), Sc( 48 ), Sc( 39 ), "-", LESS, 0, m_hours > 1, F_TITLE );
		m_buttons.Button( right-Sc( 48 ), y+Sc( 74 ), Sc( 48 ), Sc( 39 ), "+", MORE, 0, m_hours < 12, F_TITLE );
		const char *unit = IsRussian() ? ( m_hours == 1 ? "час" : m_hours < 5 ? "часа" : "часов" )
		                               : ( m_hours == 1 ? "hour" : "hours" );
		Text( F_TITLE, cx, y+Sc( 70 ), p.text, CFmtStr( "%d %s", m_hours, unit ), false, 1 );
		Text( F_TEXT, cx, y+Sc( 125 ), p.accent,
			  CFmtStr( then < 1440 ? TR( "Wake at %02d:%02d", "Подъём в %02d:%02d" )
			                       : TR( "Wake tomorrow at %02d:%02d", "Подъём завтра в %02d:%02d" ),
			           then/60%24, then%60 ), false, 1 );

		m_buttons.Button( left, y+Sc( 172 ), Sc( 174 ), Sc( 39 ), TR( "Cancel", "Отмена" ), BACK );
		m_buttons.Button( cx+Sc( 7 ), y+Sc( 172 ), Sc( 174 ), Sc( 39 ), TR( "Sleep", "Спать" ), OK );
	}
private:
	CHotList m_buttons;
	int m_hours = 1;
	int m_token = 0;
	float m_hour = 0;
};

static vgui::DHANDLE<CRestWindow> s_RestWindow;
static bool RestIsOpen()
{
	return s_RestWindow.Get() && s_RestWindow->IsVisible();
}

class CRestLifetime final : public CAutoGameSystem
{
public:
	CRestLifetime() : CAutoGameSystem( "CRestLifetime" ) {}
	void LevelShutdownPreEntity() override
	{
		if ( s_RestWindow.Get() )
			s_RestWindow->Dismiss();
		s_Prompt = s_Shown = PromptState_t();
	}
};
static CRestLifetime s_RestLifetime;

CON_COMMAND_F( rpm_rest_open, "HL2RPM: pick how long to sleep", FCVAR_HIDDEN | FCVAR_CLIENTDLL )
{
	if ( args.ArgC() != 3 || !g_pClientMode || !g_pClientMode->GetViewport() )
		return;
	if ( !s_RestWindow.Get() )
	{
		s_RestWindow = new CRestWindow( g_pClientMode->GetViewport() );
		s_RestWindow->InvalidateLayout( false, true );
	}
	s_RestWindow->Open( atoi( args[1] ), float( atof( args[2] ) ) );
}

CON_COMMAND_F( rpm_rest_key, "HL2RPM: keyboard checks on an open bedside prompt", FCVAR_HIDDEN | FCVAR_CLIENTDLL )
{
	if ( !RestIsOpen() || args.ArgC() != 2 )
		return;
	if ( !Q_stricmp( args[1], "more" ) ) s_RestWindow->OnKeyCodeTyped( KEY_RIGHT );
	else if ( !Q_stricmp( args[1], "less" ) ) s_RestWindow->OnKeyCodeTyped( KEY_LEFT );
	else if ( !Q_stricmp( args[1], "ok" ) ) s_RestWindow->OnKeyCodeTyped( KEY_ENTER );
	else if ( !Q_stricmp( args[1], "cancel" ) ) s_RestWindow->OnKeyCodeTyped( KEY_ESCAPE );
}
