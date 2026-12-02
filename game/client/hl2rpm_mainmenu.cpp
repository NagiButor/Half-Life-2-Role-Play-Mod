//========= HL2RPM ============================================================//
//
// The main menu and the pause menu, after the user's concept (Portal 2 style): a dark worn
// wall, a painted lambda in a ring, "HALF-LIFE 2 / ROLE PLAY MOD", a column of items with a
// grey bar under the one the mouse is on, nested pages (new game -> difficulty, "are you
// sure?"), a footer with a hint, our own loading screen and the menu music.
//
// The panel lives in GameUI's root panel, above GameUI's own (hidden) menu and title and
// below its dialogs (options, load, save - they are popups). Its items run GameUI's
// commands ("gamemenucommand OpenOptionsDialog") or engine commands.
//
// Art: hl2rpm_extras/tools/make_menu_assets.py -> materials/vgui/hl2rpm/menu/*.
// Music: sound/music/hl2rpm/menu/hl2rpm_menu_theme.mp3 (hl2rpm_extras/tools/make_menu_music.py).
// cl_rpm_mainmenu 0 brings the stock menu back.
//
//=============================================================================//
#include "cbase.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>
#include <vgui/IVGui.h>
#include <vgui/IPanel.h>
#include <vgui/IScheme.h>
#include <vgui/IInput.h>
#include <vgui/ILocalize.h>
#include "ienginevgui.h"
#include "inputsystem/iinputsystem.h"
#include "filesystem.h"
#include "tier1/fmtstr.h"
#include "engine/IEngineSound.h"
#include "hl2rpm_items.h"
#include "GameUI/IGameUI.h"
#include "tier0/icommandline.h"
#include "cdll_client_int.h"
#include "video/ivideoservices.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imesh.h"
#include "hl2rpm_save_client.h"
#include <time.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

static ConVar cl_rpm_mainmenu( "cl_rpm_mainmenu", "1", FCVAR_ARCHIVE, "HL2RPM: the new main / pause menu (0 = the stock GameUI menu)" );
static ConVar snd_rpm_menu_music( "snd_rpm_menu_music", "1", FCVAR_ARCHIVE, "HL2RPM: broadcast audio in the main menu" );
static ConVar snd_rpm_menu_music_volume( "snd_rpm_menu_music_volume", "0.9", FCVAR_ARCHIVE, "HL2RPM: the volume of the menu broadcast audio" );
static ConVar cl_rpm_mainmenu_debug( "cl_rpm_mainmenu_debug", "0", 0, "HL2RPM: the main menu prints its state and the GameUI panels it hides" );
static ConVar cl_rpm_mainmenu_loading( "cl_rpm_mainmenu_loading", "1", FCVAR_ARCHIVE, "HL2RPM: our loading screen instead of GameUI's loading dialog" );

static ConVar cl_rpm_mainmenu_grain( "cl_rpm_mainmenu_grain", "4", 0, "HL2RPM: the strength of the film grain of the menu (0..255)" );
static ConVar cl_rpm_mainmenu_spinner_speed( "cl_rpm_mainmenu_spinner_speed", "0.75", 0, "HL2RPM: the turns per second of the loading lambda ring" );

#define MENU_MUSIC		"music/hl2rpm/menu/hl2rpm_menu_theme.mp3"
#ifdef PLATFORM_64BITS
#define MENU_VIDEO		"media/hl2rpm_menu_bg.webm"
#else
#define MENU_VIDEO		"media/hl2rpm_menu_bg.bik"
#endif
static bool IsRussian() { return !Q_stricmp( RPMItems::Language(), "russian" ); }
#define TR( en, ru ) ( IsRussian() ? ( ru ) : ( en ) )

static float Now() { return (float)Plat_FloatTime(); }
static float MenuClamp01( float x ) { return x < 0.0f ? 0.0f : ( x > 1.0f ? 1.0f : x ); }
static float EaseOut( float t ) { t = MenuClamp01( t ); return 1.0f - ( 1.0f - t ) * ( 1.0f - t ) * ( 1.0f - t ); }
static float MenuApproach( float cur, float target, float speed ) { return cur < target ? MIN( target, cur + speed ) : MAX( target, cur - speed ); }

enum MenuPage_t { PAGE_ROOT, PAGE_NEWGAME, PAGE_CONFIRM_QUIT, PAGE_CONFIRM_MENU, PAGE_CONFIRM_NEW, PAGE_LOAD, PAGE_SAVE };
enum MenuAction_t
{
	ACT_CONTINUE, ACT_RESUME, ACT_NEWGAME, ACT_LOAD, ACT_SAVE, ACT_OPTIONS, ACT_MAINMENU, ACT_QUIT,
	ACT_SKILL, ACT_BACK, ACT_YES, ACT_NO,
};

struct MenuItem_t
{
	const char *label;
	const char *hint;
	int action;
	int arg;
	float hover;		// 0..1, eases toward the mouse
};

// the lines of the wall (fractions of the screen: the concept, 1672 x 941)
struct GridLine_t { float x0, y0, x1, y1; int alpha; };
static const GridLine_t s_GridLines[] =
{
	{ 0.057f, 0.035f, 0.057f, 0.965f, 20 },
	{ 0.565f, 0.115f, 0.565f, 0.835f, 13 },
	{ 0.560f, 0.083f, 0.985f, 0.083f, 17 },
	{ 0.030f, 0.792f, 0.985f, 0.792f, 19 },
	{ 0.075f, 0.335f, 0.470f, 0.335f, 9 },
	{ 0.985f, 0.060f, 0.985f, 0.940f, 10 },
};
static const float s_GridCrosses[][2] = { { 0.933f, 0.083f }, { 0.446f, 0.792f }, { 0.933f, 0.792f }, { 0.057f, 0.083f }, { 0.565f, 0.835f } };

#define NUM_MOTES 70
struct Mote_t { float x, y, depth, size, speed, phase, drift; };

class CRPMMainMenu : public Panel
{
	DECLARE_CLASS_SIMPLE( CRPMMainMenu, Panel );
public:
	CRPMMainMenu( VPANEL parent );
	virtual ~CRPMMainMenu();

	virtual void ApplySchemeSettings( IScheme *pScheme );
	virtual void OnTick();
	virtual void Paint();
	virtual void OnCursorMoved( int x, int y );
	virtual void OnMousePressed( MouseCode code );
	virtual void OnMouseWheeled( int delta )
	{
		if ( !m_bDialogOpen && m_eState != ST_LOADING && ( m_iPage == PAGE_LOAD || m_iPage == PAGE_SAVE ) )
			HL2RPMSaveClient_GetMenuView()->OnMouseWheeled( delta );
	}

	void RestoreStockMenu();
	float PauseFade() const { return m_flPauseFade; }
	bool IsDrawingLoadingWheel() { return IsVisible() && ( m_eState == ST_LOADING || engine->IsDrawingLoadingImage() ); }

private:
	enum State_t { ST_HIDDEN, ST_MAIN, ST_PAUSE, ST_LOADING };

	void BuildPage( int page );
	void GoPage( int page );
	void Activate( int index );
	void Back();
	float ItemY( int index, int sh ) const;
	int ItemAt( int x, int y );
	void Command( const char *cmd );
	void FindNewestSave();
	void HideStockPanels( bool bHide );
	void UpdateDialogs();
	void UpdateKeys();
	void UpdateMusic( float dt );
	float LoadingProgress( bool bHideDialog );

	void EnsureVideo();
	IVideoMaterial *OpenVideoSlot( int slot, IMaterial **ppMat );
	void SwapToNextVideo( float now );
	void DestroyRetiringVideo();
	void ShutdownVideo();
	void EnsureHudFonts( int h );

	int Tex( int &id, const char *name );
	void DrawWall( int w, int h, float t );
	void DrawBroadcastHUD( int w, int h, float t );
	void DrawPause( int w, int h );
	void DrawItems( int w, int h, float t );
	void DrawFooter( int w, int h, float t );
	void DrawLoading( int w, int h, float t );
	void DrawLoadingWheel( int w, int h, float t );
	void DrawText( HFont font, int x, int y, Color c, const char *utf8, int tracking = 0 );
	int TextWide( HFont font, const char *utf8, int tracking = 0 );

	State_t m_eState;
	bool m_bWasVisible;
	bool m_bDialogOpen;
	bool m_bStockHidden;
	float m_flShowTime;		// the menu came up (fade in)
	float m_flPageTime;		// the page changed (items come in)
	float m_flLastThink;
	float m_flPauseFade;	// 0..1 smooth blur/desat intensity when ST_PAUSE is active
	int m_iPage;
	int m_iHover;			// item under the mouse / chosen with the keys, -1 none
	bool m_bKeyNav;			// the keys moved the selection: the mouse doesn't take it back until it moves
	int m_iMouseX, m_iMouseY;
	float m_flParX, m_flParY;	// parallax (smoothed mouse)
	CUtlVector< MenuItem_t > m_Items;
	char m_szHeader[128];

	// keys
	bool m_bKeyDown[6];
	float m_flKeyRepeat;

	// newest save (continue)
	char m_szNewestSave[MAX_PATH];
	char m_szNewestHint[192];

	// flicker of the emblem
	float m_flNextFlicker, m_flFlickerEnd;

	// background video (native IVideoServices; 3-slot crossfading ring with deferred retirement on x64)
	IVideoMaterial *m_pBgVideo;
	IMaterial *m_pBgVideoMat;
	IVideoMaterial *m_pBgVideoNext;
	IMaterial *m_pBgVideoNextMat;
	IVideoMaterial *m_pBgVideoRetiring;
	IMaterial *m_pBgVideoRetiringMat;
	int m_iBgVideoSlot;
	bool m_bBgVideoHasFrame;
	int m_nBgVideoFrames;
	bool m_bBgVideoNextHasFrame;
	int m_nBgVideoNextFrames;
	float m_flBgVideoNextSpawnTime;
	float m_flBgVideoCrossfadeStart;
	float m_flBgVideoCrossfadeAlpha;
	float m_flBgVideoRetireTime;
	float m_flVideoU, m_flVideoV;
	int m_iVideoW, m_iVideoH;
	bool m_bVideoTried;

	// broadcast audio
	float m_flMusicVol;
	float m_flMusicStarted;
	float m_flMusicLength;
	bool m_bMusicOn;

	// loading
	float m_flLoadShown;
	float m_flLoadProgress;
	int m_iTip;

	Mote_t m_Motes[NUM_MOTES];

	HFont m_hFontItem, m_hFontSmall, m_hFontHeader, m_hFontLoading;
	HFont m_hFontHudLg, m_hFontHudSm;
	int m_iHudFontScreenH;
	int m_iTexBg, m_iTexEmblem, m_iTexValve, m_iTexLambda, m_iTexTitle, m_iTexGrain, m_iTexVignette, m_iTexMote, m_iTexIcon, m_iTexWhite;
};

static CRPMMainMenu *s_pMainMenu = NULL;
static IGameUI *s_pGameUI = NULL;		// told about our menu (SetMainMenuOverride)

CRPMMainMenu::CRPMMainMenu( VPANEL parent ) : BaseClass( NULL, "HL2RPMMainMenu" )
{
	SetParent( parent );
	SetScheme( scheme()->LoadSchemeFromFile( "resource/ClientScheme.res", "ClientScheme" ) );
	SetProportional( false );
	SetZPos( 50 );
	SetPaintBackgroundEnabled( false );
	SetPaintBorderEnabled( false );
	SetKeyBoardInputEnabled( false );
	SetMouseInputEnabled( true );
	SetVisible( false );

	m_eState = ST_HIDDEN;
	m_bWasVisible = false;
	m_bDialogOpen = false;
	m_bStockHidden = false;
	m_flShowTime = m_flPageTime = m_flLastThink = m_flPauseFade = 0.0f;
	m_iPage = PAGE_ROOT;
	m_iHover = -1;
	m_bKeyNav = false;
	m_iMouseX = m_iMouseY = 0;
	m_flParX = m_flParY = 0.0f;
	m_szHeader[0] = 0;
	memset( m_bKeyDown, 0, sizeof( m_bKeyDown ) );
	m_flKeyRepeat = 0.0f;
	m_szNewestSave[0] = m_szNewestHint[0] = 0;
	m_flNextFlicker = 8.0f;
	m_flFlickerEnd = 0.0f;
	m_pBgVideo = NULL;
	m_pBgVideoMat = NULL;
	m_pBgVideoNext = NULL;
	m_pBgVideoNextMat = NULL;
	m_pBgVideoRetiring = NULL;
	m_pBgVideoRetiringMat = NULL;
	m_iBgVideoSlot = 0;
	m_bBgVideoHasFrame = false;
	m_nBgVideoFrames = 0;
	m_bBgVideoNextHasFrame = false;
	m_nBgVideoNextFrames = 0;
	m_flBgVideoNextSpawnTime = 0.0f;
	m_flBgVideoCrossfadeStart = 0.0f;
	m_flBgVideoCrossfadeAlpha = 0.0f;
	m_flBgVideoRetireTime = 0.0f;
	m_flVideoU = m_flVideoV = 1.0f;
	m_iVideoW = 1920;
	m_iVideoH = 1080;
	m_bVideoTried = false;
	m_flMusicVol = 0.0f;
	m_flMusicStarted = 0.0f;
	m_flMusicLength = 0.0f;
	m_bMusicOn = false;
	m_flLoadShown = 0.0f;
	m_flLoadProgress = 0.0f;
	m_iTip = 0;
	m_hFontItem = m_hFontSmall = m_hFontHeader = m_hFontLoading = INVALID_FONT;
	m_hFontHudLg = m_hFontHudSm = INVALID_FONT;
	m_iHudFontScreenH = 0;
	m_iTexBg = m_iTexEmblem = m_iTexValve = m_iTexLambda = m_iTexTitle = m_iTexGrain = m_iTexVignette = m_iTexMote = m_iTexIcon = m_iTexWhite = -1;

	for ( int i = 0; i < NUM_MOTES; i++ )
	{
		Mote_t &m = m_Motes[i];
		m.x = RandomFloat( 0, 1 );
		m.y = RandomFloat( 0, 1 );
		m.depth = RandomFloat( 0.25f, 1.0f );
		m.size = RandomFloat( 0.6f, 1.6f ) * ( i % 9 == 0 ? 3.5f : 1.0f );		// a few near, out of focus
		m.speed = RandomFloat( 0.004f, 0.012f );
		m.phase = RandomFloat( 0, 6.283f );
		m.drift = RandomFloat( -0.004f, 0.006f );
	}

	ivgui()->AddTickSignal( GetVPanel(), 0 );
}

CRPMMainMenu::~CRPMMainMenu()
{
	ShutdownVideo();
	if ( m_bMusicOn )
		enginesound->EmitAmbientSound( "#" MENU_MUSIC, 0.0f, PITCH_NORM, SND_STOP );
}

IVideoMaterial *CRPMMainMenu::OpenVideoSlot( int slot, IMaterial **ppMat )
{
	*ppMat = NULL;
	if ( !g_pVideo || !g_pFullFileSystem->FileExists( MENU_VIDEO, "GAME" ) )
		return NULL;

	static const char *s_pszSlotNames[3] = { "RPMMenuBgVideo0", "RPMMenuBgVideo1", "RPMMenuBgVideo2" };
	const int slotIdx = ( slot >= 0 ? slot : 0 ) % 3;
	const char *pszMatName = s_pszSlotNames[slotIdx];
	IVideoMaterial *pVid = g_pVideo->CreateVideoMaterial(
		pszMatName, MENU_VIDEO, "GAME",
		VideoPlaybackFlags::LOOP_VIDEO | VideoPlaybackFlags::NO_AUDIO,
#ifdef PLATFORM_64BITS
		VideoSystem::DETERMINE_FROM_FILE_EXTENSION,
#else
		VideoSystem::BINK,
#endif
		false );
	if ( pVid )
	{
		pVid->SetLooping( true );
		pVid->SetMuted( true );
		pVid->GetVideoImageSize( &m_iVideoW, &m_iVideoH );
		pVid->GetVideoTexCoordRange( &m_flVideoU, &m_flVideoV );
		*ppMat = pVid->GetMaterial();
		if ( *ppMat )
		{
			( *ppMat )->AddRef();
			( *ppMat )->AlphaModulate( 1.0f );
		}
		pVid->StartVideo();
		if ( cl_rpm_mainmenu_debug.GetBool() )
			Msg( "[mainmenu] Video slot %d opened: %s (%dx%d, dur=%.2fs, uv %.3f %.3f, shader=%s, translucent=%d)\n",
				slotIdx, MENU_VIDEO, m_iVideoW, m_iVideoH, pVid->GetVideoDuration(), m_flVideoU, m_flVideoV,
				( *ppMat ) ? ( *ppMat )->GetShaderName() : "null",
				( *ppMat ) ? ( ( *ppMat )->IsTranslucent() ? 1 : 0 ) : 0 );
	}
	return pVid;
}

void CRPMMainMenu::DestroyRetiringVideo()
{
	if ( m_pBgVideoRetiringMat )
	{
		m_pBgVideoRetiringMat->AlphaModulate( 1.0f );
		m_pBgVideoRetiringMat->Release();
		m_pBgVideoRetiringMat = NULL;
	}
	if ( m_pBgVideoRetiring && g_pVideo )
	{
		g_pVideo->DestroyVideoMaterial( m_pBgVideoRetiring );
		m_pBgVideoRetiring = NULL;
	}
	m_flBgVideoRetireTime = 0.0f;
}

void CRPMMainMenu::SwapToNextVideo( float now )
{
	if ( !m_pBgVideoNext )
		return;

	// Defer synchronous DestroyVideoMaterial(old) off the transition frame so FFmpeg worker-thread
	// teardown never hitches the render loop on the 12s boundary.
	DestroyRetiringVideo();
	if ( m_pBgVideo )
	{
		if ( !m_pBgVideo->IsFinishedPlaying() && m_pBgVideo->IsVideoPlaying() )
			m_pBgVideo->SetPaused( true );
		m_pBgVideoRetiring = m_pBgVideo;
		m_pBgVideoRetiringMat = m_pBgVideoMat;
		m_flBgVideoRetireTime = now + 0.65f;
		m_pBgVideo = NULL;
		m_pBgVideoMat = NULL;
	}
	else if ( m_pBgVideoMat )
	{
		m_pBgVideoMat->Release();
		m_pBgVideoMat = NULL;
	}

	m_pBgVideo = m_pBgVideoNext;
	m_pBgVideoMat = m_pBgVideoNextMat;
	if ( m_pBgVideoMat )
		m_pBgVideoMat->AlphaModulate( 1.0f );
	m_bBgVideoHasFrame = m_bBgVideoNextHasFrame;
	m_nBgVideoFrames = m_nBgVideoNextFrames;
	m_pBgVideoNext = NULL;
	m_pBgVideoNextMat = NULL;
	m_bBgVideoNextHasFrame = false;
	m_nBgVideoNextFrames = 0;
	m_flBgVideoNextSpawnTime = 0.0f;
	m_flBgVideoCrossfadeStart = 0.0f;
	m_flBgVideoCrossfadeAlpha = 0.0f;
	m_iBgVideoSlot = ( m_iBgVideoSlot + 1 ) % 3;

	const bool bShouldPlay = IsVisible() && ( m_eState == ST_MAIN || m_eState == ST_LOADING );
	m_pBgVideo->SetPaused( !bShouldPlay );
	m_pBgVideo->GetVideoImageSize( &m_iVideoW, &m_iVideoH );
	m_pBgVideo->GetVideoTexCoordRange( &m_flVideoU, &m_flVideoV );
	if ( bShouldPlay )
		m_pBgVideo->Update();
}

void CRPMMainMenu::EnsureVideo()
{
	if ( m_pBgVideo || m_bVideoTried || !g_pVideo )
		return;
	m_bVideoTried = true;
	m_iBgVideoSlot = 0;
	m_bBgVideoHasFrame = false;
	m_nBgVideoFrames = 0;
	m_flBgVideoCrossfadeStart = 0.0f;
	m_flBgVideoCrossfadeAlpha = 0.0f;
	m_pBgVideo = OpenVideoSlot( m_iBgVideoSlot, &m_pBgVideoMat );
}

void CRPMMainMenu::ShutdownVideo()
{
	DestroyRetiringVideo();

	if ( m_pBgVideoNextMat )
	{
		m_pBgVideoNextMat->AlphaModulate( 1.0f );
		m_pBgVideoNextMat->Release();
		m_pBgVideoNextMat = NULL;
	}
	if ( m_pBgVideoNext && g_pVideo )
	{
		g_pVideo->DestroyVideoMaterial( m_pBgVideoNext );
		m_pBgVideoNext = NULL;
	}
	m_bBgVideoNextHasFrame = false;
	m_nBgVideoNextFrames = 0;
	m_flBgVideoNextSpawnTime = 0.0f;
	m_flBgVideoCrossfadeStart = 0.0f;
	m_flBgVideoCrossfadeAlpha = 0.0f;

	if ( m_pBgVideoMat )
	{
		m_pBgVideoMat->AlphaModulate( 1.0f );
		m_pBgVideoMat->Release();
		m_pBgVideoMat = NULL;
	}
	if ( m_pBgVideo && g_pVideo )
	{
		g_pVideo->DestroyVideoMaterial( m_pBgVideo );
		m_pBgVideo = NULL;
	}
	m_bBgVideoHasFrame = false;
	m_nBgVideoFrames = 0;
	m_bVideoTried = false;
}

void CRPMMainMenu::EnsureHudFonts( int h )
{
	if ( m_iHudFontScreenH == h && m_hFontHudLg != INVALID_FONT && m_hFontHudSm != INVALID_FONT )
		return;
	m_iHudFontScreenH = h;
	const float sc = h / 1080.0f;
	if ( m_hFontHudLg == INVALID_FONT )
		m_hFontHudLg = surface()->CreateFont();
	if ( m_hFontHudSm == INVALID_FONT )
		m_hFontHudSm = surface()->CreateFont();
	surface()->SetFontGlyphSet( m_hFontHudLg, "Consolas", MAX( 14, (int)( 27.0f * sc ) ), 700, 0, 0, ISurface::FONTFLAG_ANTIALIAS | ISurface::FONTFLAG_DROPSHADOW );
	surface()->SetFontGlyphSet( m_hFontHudSm, "Consolas", MAX( 12, (int)( 19.0f * sc ) ), 500, 0, 0, ISurface::FONTFLAG_ANTIALIAS | ISurface::FONTFLAG_DROPSHADOW );
}

void CRPMMainMenu::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	m_hFontItem = pScheme->GetFont( "RPMMenu_Item", true );
	m_hFontSmall = pScheme->GetFont( "RPMMenu_Small", true );
	m_hFontHeader = pScheme->GetFont( "RPMMenu_Header", true );
	m_hFontLoading = pScheme->GetFont( "RPMMenu_Loading", true );
	SetPaintBackgroundEnabled( false );
}

int CRPMMainMenu::Tex( int &id, const char *name )
{
	if ( id == -1 )
	{
		id = surface()->CreateNewTextureID();
		surface()->DrawSetTextureFile( id, name, true, false );
	}
	return id;
}

//-----------------------------------------------------------------------------
// text (UTF-8, with optional letter spacing)
//-----------------------------------------------------------------------------
int CRPMMainMenu::TextWide( HFont font, const char *utf8, int tracking )
{
	wchar_t w[256];
	V_UTF8ToUnicode( utf8, w, sizeof( w ) );
	if ( !tracking )
	{
		int tw, th;
		surface()->GetTextSize( font, w, tw, th );
		return tw;
	}
	int total = 0;
	for ( int i = 0; w[i]; i++ )
		total += surface()->GetCharacterWidth( font, w[i] ) + ( w[i + 1] ? tracking : 0 );
	return total;
}

void CRPMMainMenu::DrawText( HFont font, int x, int y, Color c, const char *utf8, int tracking )
{
	wchar_t w[256];
	V_UTF8ToUnicode( utf8, w, sizeof( w ) );
	surface()->DrawSetTextFont( font );
	surface()->DrawSetTextColor( c );
	if ( !tracking )
	{
		surface()->DrawSetTextPos( x, y );
		surface()->DrawPrintText( w, wcslen( w ) );
		return;
	}
	for ( int i = 0; w[i]; i++ )
	{
		surface()->DrawSetTextPos( x, y );
		surface()->DrawUnicodeChar( w[i] );
		x += surface()->GetCharacterWidth( font, w[i] ) + tracking;
	}
}

//-----------------------------------------------------------------------------
// pages
//-----------------------------------------------------------------------------
void CRPMMainMenu::BuildPage( int page )
{
	m_Items.RemoveAll();
	m_szHeader[0] = 0;
	const bool bInGame = m_eState == ST_PAUSE;
	MenuItem_t it;
	it.hover = 0.0f;
	it.arg = 0;
#define ADD( l, h, a, g ) { it.label = ( l ); it.hint = ( h ); it.action = ( a ); it.arg = ( g ); m_Items.AddToTail( it ); }
	switch ( page )
	{
	case PAGE_ROOT:
		if ( bInGame )
		{
			ADD( TR( "RESUME GAME", "ВЕРНУТЬСЯ В ИГРУ" ), "", ACT_RESUME, 0 );
			ADD( TR( "SAVE GAME", "СОХРАНИТЬ" ), TR( "Save your progress.", "Сохранить прогресс." ), ACT_SAVE, 0 );
			ADD( TR( "LOAD GAME", "ЗАГРУЗИТЬ" ), TR( "Load a saved game.", "Загрузить сохранённую игру." ), ACT_LOAD, 0 );
			ADD( TR( "NEW GAME", "НОВАЯ ИГРА" ), TR( "Start from the beginning.", "Начать игру с самого начала." ), ACT_NEWGAME, 0 );
			ADD( TR( "OPTIONS", "НАСТРОЙКИ" ), TR( "Video, audio, controls, language.", "Графика, звук, управление, язык." ), ACT_OPTIONS, 0 );
			ADD( TR( "MAIN MENU", "ГЛАВНОЕ МЕНЮ" ), TR( "Leave the game for the main menu.", "Выйти из игры в главное меню." ), ACT_MAINMENU, 0 );
			ADD( TR( "QUIT", "ВЫХОД" ), TR( "Close the game.", "Закрыть игру." ), ACT_QUIT, 0 );
		}
		else
		{
			if ( m_szNewestSave[0] )
				ADD( TR( "CONTINUE", "ПРОДОЛЖИТЬ" ), m_szNewestHint, ACT_CONTINUE, 0 );
			ADD( TR( "NEW GAME", "НОВАЯ ИГРА" ), TR( "Start from the beginning.", "Начать игру с самого начала." ), ACT_NEWGAME, 0 );
			ADD( TR( "LOAD GAME", "ЗАГРУЗИТЬ" ), TR( "Load a saved game.", "Загрузить сохранённую игру." ), ACT_LOAD, 0 );
			ADD( TR( "OPTIONS", "НАСТРОЙКИ" ), TR( "Video, audio, controls, language.", "Графика, звук, управление, язык." ), ACT_OPTIONS, 0 );
			ADD( TR( "QUIT", "ВЫХОД" ), TR( "Close the game.", "Закрыть игру." ), ACT_QUIT, 0 );
		}
		break;
	case PAGE_NEWGAME:
		Q_strncpy( m_szHeader, TR( "NEW GAME  /  DIFFICULTY", "НОВАЯ ИГРА  /  СЛОЖНОСТЬ" ), sizeof( m_szHeader ) );
		ADD( TR( "EASY", "ЛЁГКАЯ" ), TR( "Enemies are weaker and hit softer. For the story.", "Враги слабее и бьют мягче. Для сюжета." ), ACT_SKILL, 1 );
		ADD( TR( "NORMAL", "ОБЫЧНАЯ" ), TR( "As Half-Life 2 was meant to be played.", "Так, как задумана Half-Life 2." ), ACT_SKILL, 2 );
		ADD( TR( "HARD", "СЛОЖНАЯ" ), TR( "Enemies are tougher, ammo and medkits give less.", "Враги крепче, патроны и аптечки дают меньше." ), ACT_SKILL, 3 );
		ADD( TR( "BACK", "НАЗАД" ), "", ACT_BACK, 0 );
		break;
	case PAGE_CONFIRM_QUIT:
		Q_strncpy( m_szHeader, TR( "QUIT THE GAME?", "ВЫЙТИ ИЗ ИГРЫ?" ), sizeof( m_szHeader ) );
		ADD( TR( "YES", "ДА" ), bInGame ? TR( "Unsaved progress will be lost.", "Несохранённый прогресс будет потерян." ) : "", ACT_YES, ACT_QUIT );
		ADD( TR( "NO", "НЕТ" ), "", ACT_NO, 0 );
		break;
	case PAGE_CONFIRM_MENU:
		Q_strncpy( m_szHeader, TR( "LEAVE FOR THE MAIN MENU?", "ВЫЙТИ В ГЛАВНОЕ МЕНЮ?" ), sizeof( m_szHeader ) );
		ADD( TR( "YES", "ДА" ), TR( "Unsaved progress will be lost.", "Несохранённый прогресс будет потерян." ), ACT_YES, ACT_MAINMENU );
		ADD( TR( "NO", "НЕТ" ), "", ACT_NO, 0 );
		break;
	case PAGE_CONFIRM_NEW:
		Q_strncpy( m_szHeader, TR( "START A NEW GAME?", "НАЧАТЬ НОВУЮ ИГРУ?" ), sizeof( m_szHeader ) );
		ADD( TR( "YES", "ДА" ), TR( "Unsaved progress will be lost.", "Несохранённый прогресс будет потерян." ), ACT_YES, ACT_NEWGAME );
		ADD( TR( "NO", "НЕТ" ), "", ACT_NO, 0 );
		break;
	}
#undef ADD
}

void CRPMMainMenu::GoPage( int page )
{
	m_iPage = page;
	BuildPage( page );
	m_flPageTime = Now();
	m_iHover = m_bKeyNav ? 0 : -1;
}

void CRPMMainMenu::Command( const char *cmd )
{
	if ( cl_rpm_mainmenu_debug.GetBool() )
		Msg( "[mainmenu] %s\n", cmd );
	engine->ClientCmd_Unrestricted( cmd );
}

void CRPMMainMenu::Back()
{
	if ( m_iPage == PAGE_ROOT )
		return;
	surface()->PlaySound( "ui/buttonclickrelease.wav" );
	GoPage( PAGE_ROOT );
}

void CRPMMainMenu::Activate( int index )
{
	if ( index < 0 || index >= m_Items.Count() || m_eState == ST_LOADING )
		return;
	const MenuItem_t it = m_Items[index];
	surface()->PlaySound( "ui/buttonclickrelease.wav" );
	switch ( it.action )
	{
	case ACT_CONTINUE:
		if ( m_szNewestSave[0] )
			Command( CFmtStr( "progress_enable\nload %s\n", m_szNewestSave ) );
		break;
	case ACT_RESUME:
		Command( "gamemenucommand ResumeGame\n" );
		break;
	case ACT_NEWGAME:
		GoPage( m_eState == ST_PAUSE ? PAGE_CONFIRM_NEW : PAGE_NEWGAME );
		break;
	case ACT_LOAD:
		HL2RPMSaveClient_GetMenuView()->Open( CRPMMainMenuSaveLoadView::MODE_LOAD, Now() );
		GoPage( PAGE_LOAD );
		break;
	case ACT_SAVE:
		HL2RPMSaveClient_GetMenuView()->Open( CRPMMainMenuSaveLoadView::MODE_SAVE, Now() );
		GoPage( PAGE_SAVE );
		break;
	case ACT_OPTIONS:
		Command( "gamemenucommand OpenOptionsDialog\n" );
		break;
	case ACT_MAINMENU:
		GoPage( PAGE_CONFIRM_MENU );
		break;
	case ACT_QUIT:
		GoPage( PAGE_CONFIRM_QUIT );
		break;
	case ACT_SKILL:
		// as GameUI's new game dialog: the map of the first chapter (the CK writes cfg/chapter1.cfg)
		Command( CFmtStr( "disconnect\nrpm_save_newgame_reset\ndeathmatch 0\nmaxplayers 1\nskill %d\nprogress_enable\nexec chapter1\n", it.arg ) );
		GoPage( PAGE_ROOT );
		break;
	case ACT_BACK:
	case ACT_NO:
		GoPage( PAGE_ROOT );
		break;
	case ACT_YES:
		if ( it.arg == ACT_QUIT )
			Command( "quit\n" );
		else if ( it.arg == ACT_MAINMENU )
		{
			Command( "disconnect\n" );
			GoPage( PAGE_ROOT );
		}
		else if ( it.arg == ACT_NEWGAME )
			GoPage( PAGE_NEWGAME );
		break;
	}
}

//-----------------------------------------------------------------------------
// the newest save: "continue"
//-----------------------------------------------------------------------------
void CRPMMainMenu::FindNewestSave()
{
	HL2RPMSaveClient_FindNewestSave( m_szNewestSave, sizeof( m_szNewestSave ), m_szNewestHint, sizeof( m_szNewestHint ), IsRussian() );
}

//-----------------------------------------------------------------------------
// GameUI's own menu and title stay hidden while ours is on
//-----------------------------------------------------------------------------
static VPANEL FindChild( VPANEL parent, const char *name )
{
	if ( !parent )
		return 0;
	for ( int i = 0; i < ipanel()->GetChildCount( parent ); i++ )
	{
		VPANEL c = ipanel()->GetChild( parent, i );
		if ( !Q_stricmp( ipanel()->GetName( c ), name ) )
			return c;
	}
	return 0;
}

void CRPMMainMenu::HideStockPanels( bool bHide )
{
	VPANEL base = FindChild( GetVParent(), "BaseGameUIPanel" );
	if ( !base )
		return;
	static const char *s_pszNames[] = { "GameMenu", "GameMenuButton", "GameMenuButton2", "GameLogo" };
	for ( int i = 0; i < ARRAYSIZE( s_pszNames ); i++ )
	{
		VPANEL p = FindChild( base, s_pszNames[i] );
		if ( p && ipanel()->IsVisible( p ) == bHide )
			ipanel()->SetVisible( p, !bHide );
		// the title "buttons" (the game's title in ClientTitleFont) come back on every activation: no text
		if ( p && bHide && !m_bStockHidden && i > 0 )
			ivgui()->PostMessage( p, new KeyValues( "SetText", "text", "" ), 0 );
	}
	m_bStockHidden = bHide;
}

void CRPMMainMenu::RestoreStockMenu()
{
	if ( m_bStockHidden )
		HideStockPanels( false );
}

// a dialog of GameUI (options, load, save, a message box) or the console is up: our menu steps back
void CRPMMainMenu::UpdateDialogs()
{
	m_bDialogOpen = false;
	VPANEL root = GetVParent();
	VPANEL base = FindChild( root, "BaseGameUIPanel" );
	VPANEL lists[2] = { root, base };
	for ( int l = 0; l < 2 && !m_bDialogOpen; l++ )
	{
		if ( !lists[l] )
			continue;
		for ( int i = 0; i < ipanel()->GetChildCount( lists[l] ); i++ )
		{
			VPANEL c = ipanel()->GetChild( lists[l], i );
			if ( c == GetVPanel() || !ipanel()->IsVisible( c ) || !ipanel()->IsPopup( c ) )
				continue;
			const char *name = ipanel()->GetName( c );
			if ( !Q_stricmp( name, "GameMenu" ) || !Q_stricmp( name, "LoadingDialog" ) )
				continue;
			m_bDialogOpen = true;
			if ( cl_rpm_mainmenu_debug.GetInt() > 1 )
				Msg( "[mainmenu] dialog up: %s\n", name );
			break;
		}
	}
	if ( engine->Con_IsVisible() )
		m_bDialogOpen = true;
}

//-----------------------------------------------------------------------------
// keys: up / down, enter, backspace (escape belongs to the engine: it closes the pause menu)
//-----------------------------------------------------------------------------
void CRPMMainMenu::UpdateKeys()
{
	if ( !m_bDialogOpen && m_eState != ST_LOADING && ( m_iPage == PAGE_LOAD || m_iPage == PAGE_SAVE ) )
	{
		bool bWantsBack = false;
		HL2RPMSaveClient_GetMenuView()->UpdateKeys( Now(), bWantsBack );
		if ( bWantsBack )
		{
			FindNewestSave();
			Back();
		}
		return;
	}

	static const ButtonCode_t s_Keys[6] = { KEY_UP, KEY_DOWN, KEY_ENTER, KEY_PAD_ENTER, KEY_BACKSPACE, KEY_SPACE };
	bool down[6];
	for ( int i = 0; i < 6; i++ )
		down[i] = inputsystem->IsButtonDown( s_Keys[i] );
	const bool bActive = !m_bDialogOpen && m_eState != ST_LOADING && m_Items.Count();
	if ( bActive )
	{
		const int n = m_Items.Count();
		bool step = false;
		int dir = 0;
		if ( down[0] && !m_bKeyDown[0] ) { dir = -1; step = true; m_flKeyRepeat = Now() + 0.4f; }
		else if ( down[1] && !m_bKeyDown[1] ) { dir = 1; step = true; m_flKeyRepeat = Now() + 0.4f; }
		else if ( ( down[0] || down[1] ) && Now() > m_flKeyRepeat ) { dir = down[0] ? -1 : 1; step = true; m_flKeyRepeat = Now() + 0.11f; }
		if ( step )
		{
			m_bKeyNav = true;
			m_iHover = m_iHover < 0 ? ( dir > 0 ? 0 : n - 1 ) : ( m_iHover + dir + n ) % n;
			surface()->PlaySound( "ui/buttonrollover.wav" );
		}
		if ( ( ( down[2] && !m_bKeyDown[2] ) || ( down[3] && !m_bKeyDown[3] ) || ( down[5] && !m_bKeyDown[5] ) ) && m_iHover >= 0 )
			Activate( m_iHover );
		else if ( down[4] && !m_bKeyDown[4] )
			Back();
	}
	memcpy( m_bKeyDown, down, sizeof( down ) );
}

//-----------------------------------------------------------------------------
// the music of the main menu: plays while the main menu is up, fades out when a game loads
//-----------------------------------------------------------------------------
void CRPMMainMenu::UpdateMusic( float dt )
{
	const bool bWant = snd_rpm_menu_music.GetBool() && m_eState == ST_MAIN && IsVisible();
	const float target = bWant ? 1.0f : 0.0f;
	const float before = m_flMusicVol;
	m_flMusicVol = MenuApproach( m_flMusicVol, target, dt / ( bWant ? 2.5f : 1.2f ) );
	const float vol = m_flMusicVol * snd_rpm_menu_music_volume.GetFloat();

	if ( bWant && !m_bMusicOn )
	{
		if ( !g_pFullFileSystem->FileExists( "sound/" MENU_MUSIC, "GAME" ) )
			return;
		enginesound->PrecacheSound( "#" MENU_MUSIC, true );
		m_flMusicLength = enginesound->GetSoundDuration( MENU_MUSIC );
		enginesound->EmitAmbientSound( "#" MENU_MUSIC, MAX( vol, 0.01f ), PITCH_NORM, 0 );
		m_flMusicStarted = Now();
		m_bMusicOn = true;
		return;
	}
	if ( !m_bMusicOn )
		return;
	if ( m_flMusicVol <= 0.0f && !bWant )
	{
		enginesound->EmitAmbientSound( "#" MENU_MUSIC, 0.0f, PITCH_NORM, SND_STOP );
		m_bMusicOn = false;
		return;
	}
	// the track ended: once more (it is written to loop)
	if ( m_flMusicLength > 1.0f && Now() - m_flMusicStarted > m_flMusicLength + 0.05f )
	{
		enginesound->EmitAmbientSound( "#" MENU_MUSIC, 0.0f, PITCH_NORM, SND_STOP );
		enginesound->EmitAmbientSound( "#" MENU_MUSIC, MAX( vol, 0.01f ), PITCH_NORM, 0 );
		m_flMusicStarted = Now();
		return;
	}
	if ( fabs( before - m_flMusicVol ) > 0.0001f )
		enginesound->EmitAmbientSound( "#" MENU_MUSIC, MAX( vol, 0.001f ), PITCH_NORM, SND_CHANGE_VOL );
}

//-----------------------------------------------------------------------------
// GameUI's loading dialog: its progress bar is read (the bar of vgui_controls of the same
// SDK) and the dialog is hidden - our loading screen draws the bar
//-----------------------------------------------------------------------------
float CRPMMainMenu::LoadingProgress( bool bHideDialog )
{
	VPANEL base = FindChild( GetVParent(), "BaseGameUIPanel" );
	VPANEL dlg = FindChild( base, "LoadingDialog" );
	if ( !dlg )
		dlg = FindChild( GetVParent(), "LoadingDialog" );
	if ( !dlg )
		return -1.0f;
	float progress = -1.0f;
	VPANEL bar = FindChild( dlg, "Progress" );
	Panel *pBar = bar ? ipanel()->GetPanel( bar, "GameUI" ) : NULL;
	if ( pBar )
	{
		KeyValues *kv = new KeyValues( "settings" );
		pBar->GetSettings( kv );
		progress = kv->GetFloat( "progress", -1.0f );
		kv->deleteThis();
		if ( progress < 0.0f || progress > 1.0f )
			progress = -1.0f;
	}
	if ( bHideDialog && progress >= 0.0f && ipanel()->IsVisible( dlg ) )
		ipanel()->SetVisible( dlg, false );
	return progress;
}

//-----------------------------------------------------------------------------
void CRPMMainMenu::OnTick()
{
	const float now = Now();
	float dt = m_flLastThink > 0.0f ? now - m_flLastThink : 0.0f;
	dt = clamp( dt, 0.0f, 0.1f );
	m_flLastThink = now;

	int sw, sh;
	surface()->GetScreenSize( sw, sh );
	SetBounds( 0, 0, sw, sh );

	if ( !cl_rpm_mainmenu.GetBool() )
	{
		RestoreStockMenu();
		if ( IsVisible() )
			SetVisible( false );
		m_eState = ST_HIDDEN;
		UpdateMusic( dt );
		return;
	}

	const bool bUI = enginevgui->IsGameUIVisible();
	State_t st = ST_HIDDEN;
	if ( bUI )
	{
		if ( engine->IsDrawingLoadingImage() || ( engine->IsConnected() && !engine->IsInGame() ) )
			st = ST_LOADING;
		else if ( engine->IsInGame() && !engine->IsLevelMainMenuBackground() )
			st = ST_PAUSE;
		else
			st = ST_MAIN;
	}
	if ( bUI )
		HideStockPanels( true );

	const bool bShow = st != ST_HIDDEN;
	if ( bShow != IsVisible() )
		SetVisible( bShow );
	// GameUI moves the menu override to the back when it "hides" its menu: in front of its title again
	if ( bShow )
	{
		VPANEL root = GetVParent();
		const int n = ipanel()->GetChildCount( root );
		if ( n && ipanel()->GetChild( root, n - 1 ) != GetVPanel() )
			ipanel()->MoveToFront( GetVPanel() );
	}
	if ( st != m_eState )
	{
		const State_t old = m_eState;
		m_eState = st;
		if ( cl_rpm_mainmenu_debug.GetBool() )
			Msg( "[mainmenu] state %d -> %d\n", old, st );
		if ( st == ST_MAIN || st == ST_PAUSE )
		{
			if ( st == ST_PAUSE && old != ST_PAUSE )
				HL2RPMSaveClient_OnEnterPauseMenu();
			if ( old == ST_HIDDEN || old == ST_LOADING || ( old == ST_PAUSE ) != ( st == ST_PAUSE ) )
				m_flShowTime = now;
			FindNewestSave();
			m_bKeyNav = false;
			GoPage( PAGE_ROOT );
		}
		if ( st == ST_LOADING )
		{
			m_flLoadShown = now;
			m_flLoadProgress = 0.0f;
			m_iTip = RandomInt( 0, 1000 );
		}
	}
	// the language may change in the options: the page follows
	static bool s_bRussian = IsRussian();
	if ( s_bRussian != IsRussian() )
	{
		s_bRussian = IsRussian();
		FindNewestSave();
		BuildPage( m_iPage );
		if ( m_iPage == PAGE_LOAD || m_iPage == PAGE_SAVE )
			HL2RPMSaveClient_GetMenuView()->RefreshSlots();
	}

	if ( bShow )
	{
		UpdateDialogs();
		UpdateKeys();
		if ( st == ST_LOADING )
		{
			float p = LoadingProgress( cl_rpm_mainmenu_loading.GetBool() );
			if ( p >= 0.0f )
				m_flLoadProgress = MAX( m_flLoadProgress, p );
		}
		// parallax follows the mouse, slowly
		const float tx = sw > 0 ? ( m_iMouseX / (float)sw - 0.5f ) : 0.0f;
		const float ty = sh > 0 ? ( m_iMouseY / (float)sh - 0.5f ) : 0.0f;
		const float k = 1.0f - expf( -dt * 2.2f );
		m_flParX += ( tx - m_flParX ) * k;
		m_flParY += ( ty - m_flParY ) * k;
		for ( int i = 0; i < m_Items.Count(); i++ )
			m_Items[i].hover = MenuApproach( m_Items[i].hover, i == m_iHover && !m_bDialogOpen ? 1.0f : 0.0f, dt * ( i == m_iHover ? 9.0f : 5.0f ) );
		for ( int i = 0; i < NUM_MOTES; i++ )
		{
			Mote_t &m = m_Motes[i];
			m.y -= m.speed * dt * m.depth;
			m.x += ( m.drift + 0.003f * sinf( now * 0.4f + m.phase ) ) * dt;
			if ( m.y < -0.05f ) { m.y = 1.05f; m.x = RandomFloat( 0, 1 ); }
			if ( m.x < -0.05f ) m.x = 1.05f;
			if ( m.x > 1.05f ) m.x = -0.05f;
		}
		if ( now > m_flNextFlicker )
		{
			m_flFlickerEnd = now + RandomFloat( 0.12f, 0.35f );
			m_flNextFlicker = now + RandomFloat( 7.0f, 16.0f );
		}
	}
	const bool bPause = ( st == ST_PAUSE && bShow );
	m_flPauseFade = MenuApproach( m_flPauseFade, bPause ? 1.0f : 0.0f, dt / ( bPause ? 0.28f : 0.18f ) );
	const bool bPlayVideo = bShow && ( st == ST_MAIN || st == ST_LOADING );
	if ( m_pBgVideo && !m_pBgVideo->IsFinishedPlaying() && m_pBgVideo->IsVideoPlaying() )
		m_pBgVideo->SetPaused( !bPlayVideo && m_bBgVideoHasFrame );
	if ( m_pBgVideoNext && !m_pBgVideoNext->IsFinishedPlaying() && m_pBgVideoNext->IsVideoPlaying() )
		m_pBgVideoNext->SetPaused( !bPlayVideo && m_bBgVideoNextHasFrame );
	if ( m_pBgVideoRetiring && now >= m_flBgVideoRetireTime )
		DestroyRetiringVideo();

	UpdateMusic( dt );
	m_bWasVisible = bShow;
}

float CRPMMainMenu::ItemY( int index, int sh ) const
{
	const float top = sh * 0.378f;
	const float pitch = sh * 0.0545f;
	float y = top + index * pitch;
	// Subtle visual divider gap before OPTIONS on root page (matches Relocation HTML menu)
	if ( m_iPage == PAGE_ROOT )
	{
		for ( int k = 0; k <= index && k < m_Items.Count(); k++ )
		{
			if ( m_Items[k].action == ACT_OPTIONS )
			{
				y += sh * 0.018f;
				break;
			}
		}
	}
	return y;
}

int CRPMMainMenu::ItemAt( int x, int y )
{
	const int sw = GetWide(), sh = GetTall();
	const int barX = (int)( sw * 0.062f ), barW = (int)( sw * 0.28f );
	const float barH = sh * 0.049f;
	if ( x < barX || x >= barX + barW || m_eState == ST_LOADING || m_bDialogOpen )
		return -1;
	for ( int i = 0; i < m_Items.Count(); i++ )
	{
		const float y0 = ItemY( i, sh );
		if ( y >= y0 && y < y0 + barH )
			return i;
	}
	return -1;
}

void CRPMMainMenu::OnCursorMoved( int x, int y )
{
	const bool bMoved = abs( x - m_iMouseX ) + abs( y - m_iMouseY ) > 2;
	m_iMouseX = x;
	m_iMouseY = y;
	if ( !m_bDialogOpen && m_eState != ST_LOADING && ( m_iPage == PAGE_LOAD || m_iPage == PAGE_SAVE ) )
	{
		HL2RPMSaveClient_GetMenuView()->OnCursorMoved( x, y, GetWide(), GetTall() );
		return;
	}
	if ( m_bKeyNav && !bMoved )
		return;
	m_bKeyNav = false;
	const int hover = ItemAt( x, y );
	if ( hover != m_iHover && hover >= 0 )
		surface()->PlaySound( "ui/buttonrollover.wav" );
	m_iHover = hover;
}

void CRPMMainMenu::OnMousePressed( MouseCode code )
{
	if ( m_bDialogOpen || m_eState == ST_LOADING )
		return;
	if ( m_iPage == PAGE_LOAD || m_iPage == PAGE_SAVE )
	{
		int x, y;
		input()->GetCursorPosition( x, y );
		ScreenToLocal( x, y );
		bool bWantsBack = false;
		HL2RPMSaveClient_GetMenuView()->OnMousePressed( code, x, y, GetWide(), GetTall(), bWantsBack );
		if ( bWantsBack )
		{
			FindNewestSave();
			Back();
		}
		return;
	}
	if ( code == MOUSE_LEFT )
	{
		// (a click without a move before it - the item under the cursor now)
		int x, y;
		input()->GetCursorPosition( x, y );
		ScreenToLocal( x, y );
		const int at = ItemAt( x, y );
		if ( at >= 0 )
		{
			m_iHover = at;
			Activate( at );
		}
	}
	else if ( code == MOUSE_RIGHT )
		Back();
}

//-----------------------------------------------------------------------------
// painting
//-----------------------------------------------------------------------------
static void DrawVideoMaterialQuad( IMatRenderContext *pRenderContext, IMaterial *pMat, float flLeftX, float flTopY, float flRightX, float flBottomY, float flRightU, float flBottomV, float flAlpha )
{
	if ( !pRenderContext || !pMat || flAlpha <= 0.0f )
		return;

	pMat->AlphaModulate( MenuClamp01( flAlpha ) );
	pRenderContext->Bind( pMat, NULL );

	CMeshBuilder meshBuilder;
	IMesh *pMesh = pRenderContext->GetDynamicMesh( true );
	meshBuilder.Begin( pMesh, MATERIAL_QUADS, 1 );
	for ( int corner = 0; corner < 4; corner++ )
	{
		const bool bLeft = ( corner == 0 ) || ( corner == 3 );
		meshBuilder.Position3f( bLeft ? flLeftX : flRightX, ( corner & 2 ) ? flBottomY : flTopY, 0.0f );
		meshBuilder.Normal3f( 0.0f, 0.0f, 1.0f );
		meshBuilder.TexCoord2f( 0, bLeft ? 0.0f : flRightU, ( corner & 2 ) ? flBottomV : 0.0f );
		meshBuilder.TangentS3f( 0.0f, 1.0f, 0.0f );
		meshBuilder.TangentT3f( 0.0f, 0.0f, 1.0f );
		meshBuilder.Color4f( 1.0f, 1.0f, 1.0f, 1.0f );
		meshBuilder.AdvanceVertex();
	}
	meshBuilder.End();
	pMesh->Draw();
}

void CRPMMainMenu::DrawWall( int w, int h, float t )
{
	EnsureVideo();
	if ( m_pBgVideoRetiring && t >= m_flBgVideoRetireTime )
		DestroyRetiringVideo();

	const float aspect = ( m_iVideoH > 0 ) ? ( (float)m_iVideoW / (float)m_iVideoH ) : ( 16.0f / 9.0f );
	float bw = (float)w, bh = bw / aspect;
	if ( bh < h ) { bh = (float)h; bw = bh * aspect; }
	float bx = ( w - bw ) * 0.5f, by = ( h - bh ) * 0.5f;

	if ( m_pBgVideo && m_pBgVideoMat )
	{
#ifdef PLATFORM_64BITS
		// Seamless WebM loop on 2025 x64:
		// The 61.0s menu WebM packs 5 full 12.0s loops + a 1.0s exact duplicate overlap tail (60.0s..61.0s == 0.0s..1.0s).
		// 1) Open m_pBgVideoNext right before the 60.0s overlap tail so its playback starts in phase with the tail.
		// 2) Once >= 2 live frames have decoded on the overlap tail, run a smooth 0.30s smoothstep alpha crossfade
		//    over pixel-identical in-phase frames (60.08s..60.38s vs ~0.08s..0.38s), finishing well before EOF.
		// 3) Promote m_pBgVideoNext -> m_pBgVideo and defer DestroyVideoMaterial(old) off the transition frame.
		if ( !m_bBgVideoHasFrame )
		{
			m_pBgVideo->SetPaused( false );
			if ( m_pBgVideo->IsNewFrameReady() )
				m_nBgVideoFrames++;
			m_pBgVideo->Update();
			if ( m_nBgVideoFrames >= 2 && m_pBgVideo->GetCurrentVideoTime() > 0.0f )
				m_bBgVideoHasFrame = true;
		}

		const bool bShouldAdvance = IsVisible() && ( m_eState == ST_MAIN || m_eState == ST_LOADING );
		const bool bCurEnded = m_pBgVideo->IsFinishedPlaying() || !m_pBgVideo->IsVideoPlaying();
		const float flDur = m_pBgVideo->GetVideoDuration();
		const float flCur = m_pBgVideo->GetCurrentVideoTime();
		const bool bHasOverlapTail = ( flDur >= 20.0f );
		const float flLoopPeriod = bHasOverlapTail ? ( flDur - 1.0f ) : flDur;
		const float flPrewarmAt = bHasOverlapTail ? ( flLoopPeriod - 0.23f ) : ( flDur - 0.55f );
		const float flFadeAt = bHasOverlapTail ? ( flLoopPeriod + 0.08f ) : ( flDur - 0.42f );
		const float flFadeDur = bHasOverlapTail ? 0.30f : 0.36f;
		const bool bPrewarmWindow = ( flDur > 1.0f && flCur >= flPrewarmAt );

		if ( bShouldAdvance && !m_pBgVideoNext && ( bPrewarmWindow || bCurEnded ) )
		{
			m_pBgVideoNext = OpenVideoSlot( ( m_iBgVideoSlot + 1 ) % 3, &m_pBgVideoNextMat );
			m_bBgVideoNextHasFrame = false;
			m_nBgVideoNextFrames = 0;
			m_flBgVideoNextSpawnTime = t;
			m_flBgVideoCrossfadeStart = 0.0f;
			m_flBgVideoCrossfadeAlpha = 0.0f;
		}

		if ( m_pBgVideoNext && bShouldAdvance )
		{
			m_pBgVideoNext->SetPaused( false );
			if ( m_pBgVideoNext->IsNewFrameReady() )
				m_nBgVideoNextFrames++;
			m_pBgVideoNext->Update();
			if ( !m_bBgVideoNextHasFrame && m_nBgVideoNextFrames >= 2 && m_pBgVideoNext->GetCurrentVideoTime() >= 0.03f )
				m_bBgVideoNextHasFrame = true;
		}

		if ( !bCurEnded )
			m_pBgVideo->Update();

		if ( m_pBgVideoNext && m_bBgVideoNextHasFrame && ( ( flDur > 1.0f && flCur >= flFadeAt ) || bCurEnded ) )
		{
			if ( m_flBgVideoCrossfadeStart <= 0.0f )
			{
				m_flBgVideoCrossfadeStart = t;
				if ( cl_rpm_mainmenu_debug.GetBool() )
					Msg( "[mainmenu] Crossfade start: cur=%.3fs (tail=%.3fs) next=%.3fs phaseErr=%.3fs\n",
						flCur, flCur - flLoopPeriod, m_pBgVideoNext->GetCurrentVideoTime(),
						( flCur - flLoopPeriod ) - m_pBgVideoNext->GetCurrentVideoTime() );
			}
			const float flRaw = bCurEnded ? 1.0f : MenuClamp01( ( t - m_flBgVideoCrossfadeStart ) / flFadeDur );
			m_flBgVideoCrossfadeAlpha = flRaw * flRaw * ( 3.0f - 2.0f * flRaw );
			if ( flRaw >= 1.0f )
				SwapToNextVideo( t );
		}
		else if ( m_pBgVideoNext && bCurEnded && ( t - m_flBgVideoNextSpawnTime ) > 2.0f )
		{
			SwapToNextVideo( t );
		}
#else
		m_bBgVideoHasFrame = true;
		m_pBgVideo->Update();
#endif

		if ( !m_bBgVideoHasFrame )
		{
			// Instant City 27 keyframe while async decoder produces frame 1 on initial menu open
			surface()->DrawSetColor( 255, 255, 255, 255 );
			surface()->DrawSetTexture( Tex( m_iTexBg, "vgui/hl2rpm/menu/bg" ) );
			surface()->DrawTexturedRect( (int)bx, (int)by, (int)( bx + bw ), (int)( by + bh ) );
		}
		else
		{
			CMatRenderContextPtr pRenderContext( materials );
			pRenderContext->MatrixMode( MATERIAL_VIEW );
			pRenderContext->PushMatrix();
			pRenderContext->LoadIdentity();

			pRenderContext->MatrixMode( MATERIAL_PROJECTION );
			pRenderContext->PushMatrix();
			pRenderContext->LoadIdentity();

			int vx, vy, vw, vh;
			pRenderContext->GetViewport( vx, vy, vw, vh );
			const float flLeftX = FLerp( -1.0f, 1.0f, 0.0f, (float)vw, bx );
			const float flRightX = FLerp( -1.0f, 1.0f, 0.0f, (float)vw, bx + bw );
			const float flTopY = FLerp( 1.0f, -1.0f, 0.0f, (float)vh, by );
			const float flBottomY = FLerp( 1.0f, -1.0f, 0.0f, (float)vh, by + bh );
			const float flRightU = m_flVideoU - ( 1.0f / MAX( 1.0f, (float)m_iVideoW ) );
			const float flBottomV = m_flVideoV - ( 1.0f / MAX( 1.0f, (float)m_iVideoH ) );

			DrawVideoMaterialQuad( pRenderContext, m_pBgVideoMat, flLeftX, flTopY, flRightX, flBottomY, flRightU, flBottomV, 1.0f );
#ifdef PLATFORM_64BITS
			if ( m_pBgVideoNext && m_pBgVideoNextMat && m_bBgVideoNextHasFrame && m_flBgVideoCrossfadeAlpha > 0.001f )
			{
				DrawVideoMaterialQuad( pRenderContext, m_pBgVideoNextMat, flLeftX, flTopY, flRightX, flBottomY, flRightU, flBottomV, m_flBgVideoCrossfadeAlpha );
			}
#endif

			pRenderContext->MatrixMode( MATERIAL_VIEW );
			pRenderContext->PopMatrix();
			pRenderContext->MatrixMode( MATERIAL_PROJECTION );
			pRenderContext->PopMatrix();
		}
	}
	else
	{
		// Instant fallback before Bink opens: identical City 27 keyframe
		surface()->DrawSetColor( 255, 255, 255, 255 );
		surface()->DrawSetTexture( Tex( m_iTexBg, "vgui/hl2rpm/menu/bg" ) );
		surface()->DrawTexturedRect( (int)bx, (int)by, (int)( bx + bw ), (int)( by + bh ) );
	}

	// Clean left-side dark gradient scrim for razor-sharp RELOCλTION title & menu readability
	surface()->DrawSetColor( 6, 8, 10, 255 );
	surface()->DrawFilledRectFade( 0, 0, (int)( w * 0.58f ), h, 190, 0, true );

	if ( m_eState == ST_MAIN )
		DrawBroadcastHUD( w, h, t );
}

// Top-right archival TV broadcast block ONLY (bottom-right banner removed per user request)
void CRPMMainMenu::DrawBroadcastHUD( int w, int h, float t )
{
	EnsureHudFonts( h );
	const float sc = h / 1080.0f;
	const float fade = EaseOut( ( t - m_flShowTime ) / 0.55f ) * ( m_bDialogOpen ? 0.30f : 1.0f );
	if ( fade <= 0.01f )
		return;

	const int pw = (int)( 456.0f * sc );
	const int ph = (int)( 142.0f * sc );
	const int rx = w - pw - (int)( 44.0f * sc );
	const int ty = (int)( 42.0f * sc );

	// Translucent dark CRT backing box
	surface()->DrawSetColor( 8, 10, 12, (int)( 108 * fade ) );
	surface()->DrawFilledRect( rx, ty, rx + pw, ty + ph );

	// Subtle corner brackets (all four corners)
	const int br = MAX( 8, (int)( 16.0f * sc ) );
	const int bw = MAX( 1, (int)( 2.0f * sc ) );
	surface()->DrawSetColor( 185, 192, 188, (int)( 130 * fade ) );
	surface()->DrawFilledRect( rx, ty, rx + br, ty + bw );
	surface()->DrawFilledRect( rx, ty, rx + bw, ty + br );
	surface()->DrawFilledRect( rx + pw - br, ty, rx + pw, ty + bw );
	surface()->DrawFilledRect( rx + pw - bw, ty, rx + pw, ty + br );
	surface()->DrawFilledRect( rx, ty + ph - bw, rx + br, ty + ph );
	surface()->DrawFilledRect( rx, ty + ph - br, rx + bw, ty + ph );
	surface()->DrawFilledRect( rx + pw - br, ty + ph - bw, rx + pw, ty + ph );
	surface()->DrawFilledRect( rx + pw - bw, ty + ph - br, rx + pw, ty + ph );

	// Sync tape counter to broadcast audio clock (168.0s loop: T+06:57:12:00 -> 07:00:00:00)
	const float elapsed = ( m_bMusicOn && m_flMusicStarted > 0.0f ) ? fmodf( MAX( 0.0f, t - m_flMusicStarted ), 168.0f ) : fmodf( t, 168.0f );
	const int startSec = 7 * 3600 - 168;
	const int curTotalSec = startSec + (int)elapsed;
	const int hh = curTotalSec / 3600;
	const int mm = ( curTotalSec % 3600 ) / 60;
	const int ss = curTotalSec % 60;
	const int ff = ( (int)( elapsed * 30.0f ) ) % 30;

	// Blinking red REC indicator (1 Hz)
	const bool bRecOn = sinf( t * 6.283185f ) > -0.15f;
	const int dotSz = MAX( 8, (int)( 18.0f * sc ) );
	const int dotX = rx + (int)( 22.0f * sc );
	const int dotY = ty + (int)( 20.0f * sc );
	if ( bRecOn )
	{
		surface()->DrawSetColor( 222, 52, 42, (int)( 235 * fade ) );
		surface()->DrawFilledRect( dotX, dotY, dotX + dotSz, dotY + dotSz );
	}
	else
	{
		surface()->DrawSetColor( 185, 50, 42, (int)( 120 * fade ) );
		surface()->DrawOutlinedRect( dotX, dotY, dotX + dotSz, dotY + dotSz );
	}

	DrawText( m_hFontHudLg, rx + (int)( 52.0f * sc ), ty + (int)( 14.0f * sc ), Color( 232, 234, 226, (int)( 225 * fade ) ), "REC" );
	DrawText( m_hFontHudLg, rx + (int)( 138.0f * sc ), ty + (int)( 14.0f * sc ), Color( 214, 220, 214, (int)( 210 * fade ) ), "CH-04  INTL-FEED" );

	char szTime[64];
	Q_snprintf( szTime, sizeof( szTime ), "T+%02d:%02d:%02d:%02d", hh, mm, ss, ff );
	DrawText( m_hFontHudLg, rx + (int)( 22.0f * sc ), ty + (int)( 56.0f * sc ), Color( 238, 234, 216, (int)( 228 * fade ) ), szTime );

	// EM interference flicker synced to the 12s portal storm flashes (3.15s & 8.65s)
	const float t12 = fmodf( elapsed, 12.0f );
	const bool bEm = ( t12 > 3.05f && t12 < 3.60f ) || ( t12 > 8.55f && t12 < 9.15f );
	if ( bEm )
	{
		DrawText( m_hFontHudSm, rx + (int)( 22.0f * sc ), ty + (int)( 100.0f * sc ), Color( 138, 228, 245, (int)( 230 * fade ) ), "SIG: [.    ] EM INTERFERENCE" );
	}
	else
	{
		const char *sig = ( ( (int)( t * 4.0f ) ) % 3 == 0 ) ? "SIG: [||   ] ARCHIVE TAPE 27-A" : "SIG: [|||  ] ARCHIVE TAPE 27-A";
		DrawText( m_hFontHudSm, rx + (int)( 22.0f * sc ), ty + (int)( 100.0f * sc ), Color( 190, 198, 192, (int)( 195 * fade ) ), sig );
	}
}

void CRPMMainMenu::DrawPause( int w, int h )
{
	// Live game world behind is smoothly blurred & desaturated grey by HL2RPM_LOWHEALTH (Portal 2 style).
	// Add only a clean cool-grey wash + soft left scrim under the RELOCλTION logo and buttons.
	const float fade = m_flPauseFade;
	surface()->DrawSetColor( 14, 16, 18, (int)( 86 * fade ) );
	surface()->DrawFilledRect( 0, 0, w, h );
	surface()->DrawSetColor( 6, 8, 10, 255 );
	surface()->DrawFilledRectFade( 0, 0, (int)( w * 0.56f ), h, (unsigned)( 172 * fade ), 0, true );
}

void CRPMMainMenu::DrawItems( int w, int h, float t )
{
	const float show = EaseOut( ( t - m_flShowTime ) / 0.40f );
	const float dim = m_bDialogOpen ? 0.22f : 1.0f;

	// Mod logo: RELOCλTION / —— CITY 27 —— (identical in Main Menu AND Pause Menu!)
	const int tw = (int)( w * 0.35f ), th = tw / 4;
	const int tx = (int)( w * 0.056f ), ty = (int)( h * 0.145f ) - (int)( ( 1.0f - show ) * h * 0.008f );
	surface()->DrawSetColor( 255, 255, 255, (int)( 255 * show * ( m_bDialogOpen ? 0.38f : 1.0f ) ) );
	surface()->DrawSetTexture( Tex( m_iTexTitle, "vgui/hl2rpm/menu/title" ) );
	surface()->DrawTexturedRect( tx, ty, tx + tw, ty + th );

	if ( m_iPage == PAGE_LOAD || m_iPage == PAGE_SAVE )
	{
		const float pageAlpha = EaseOut( ( t - m_flPageTime ) / 0.25f ) * show * dim;
		HL2RPMSaveClient_GetMenuView()->Paint( w, h, t, pageAlpha, m_hFontHeader, m_hFontItem, m_hFontSmall );
		return;
	}

	const int barX = (int)( w * 0.062f ), barW = (int)( w * 0.28f );
	const float barH = h * 0.049f;
	const int textX = barX + (int)( w * 0.011f );
	const int fontTall = surface()->GetFontTall( m_hFontItem );
	const int accentW = MAX( 2, (int)( h * 0.0032f ) );

	// Nested page header
	if ( m_szHeader[0] )
	{
		const float a = EaseOut( ( t - m_flPageTime ) / 0.28f ) * show * dim;
		const int hy = (int)( ItemY( 0, h ) - h * 0.048f );
		DrawText( m_hFontHeader, textX, hy, Color( 226, 132, 66, (int)( 230 * a ) ), m_szHeader, (int)( h * 0.0032f ) );
	}

	for ( int i = 0; i < m_Items.Count(); i++ )
	{
		const MenuItem_t &it = m_Items[i];
		const float in = EaseOut( ( t - m_flPageTime - i * 0.04f ) / 0.28f );
		const float a = in * show * dim;
		if ( a <= 0.0f )
			continue;
		const int y0 = (int)ItemY( i, h );

		// Subtle horizontal divider above OPTIONS on root page
		if ( m_iPage == PAGE_ROOT && it.action == ACT_OPTIONS )
		{
			const int dy = y0 - (int)( h * 0.011f );
			surface()->DrawSetColor( 255, 255, 255, (int)( 34 * a ) );
			surface()->DrawFilledRect( barX, dy, barX + (int)( barW * 0.85f ), dy + 1 );
		}

		const int slide = (int)( ( 1.0f - in ) * w * -0.014f );
		const float hv = EaseOut( it.hover );
		if ( hv > 0.001f )
		{
			// New menu style: translucent cool-grey fade bar + HL2 Orange (#e27834) left accent stripe
			const int bw = (int)( barW * ( 0.45f + 0.55f * hv ) );
			surface()->DrawSetColor( 210, 214, 218, 255 );
			surface()->DrawFilledRectFade( barX + slide, y0, barX + slide + bw, y0 + (int)barH, (unsigned)( 54 * hv * a ), (unsigned)( 6 * hv * a ), true );
			surface()->DrawSetColor( 226, 120, 52, (int)( 245 * hv * a ) );
			surface()->DrawFilledRect( barX + slide, y0, barX + slide + accentW, y0 + (int)barH );
		}
		const int r = (int)( 210 + 36 * hv );
		const int g = (int)( 212 + 32 * hv );
		const int b = (int)( 206 + 30 * hv );
		const int ty0 = y0 + (int)( ( barH - fontTall ) * 0.5f );
		const int txItem = textX + slide + (int)( hv * w * 0.0045f );
		// Subtle drop shadow for crisp readability over smoke/video or grey blur
		DrawText( m_hFontItem, txItem + 1, ty0 + 1, Color( 0, 0, 0, (int)( 195 * a ) ), it.label );
		DrawText( m_hFontItem, txItem, ty0, Color( r, g, b, (int)( 255 * a ) ), it.label );
	}
}

void CRPMMainMenu::DrawFooter( int w, int h, float t )
{
	const float show = EaseOut( ( t - m_flShowTime - 0.25f ) / 0.5f ) * ( m_bDialogOpen ? 0.2f : 1.0f );
	const int is = (int)( h * 0.030f );
	const bool bSaveLoadPage = ( m_iPage == PAGE_LOAD || m_iPage == PAGE_SAVE );
	const float lastY = bSaveLoadPage
		? ( h * 0.875f )
		: ( m_Items.Count() > 0 ? ItemY( m_Items.Count() - 1, h ) + h * 0.085f : h * 0.76f );
	const int ix = (int)( w * 0.062f ), iy = (int)MAX( h * 0.80f, lastY );
	surface()->DrawSetColor( 226, 120, 52, (int)( 210 * show ) );
	surface()->DrawSetTexture( Tex( m_iTexIcon, "vgui/hl2rpm/menu/icon" ) );
	surface()->DrawTexturedRect( ix, iy, ix + is, iy + is );
	const char *hint = bSaveLoadPage
		? HL2RPMSaveClient_GetMenuView()->GetFooterHint( IsRussian() )
		: ( ( m_iHover >= 0 && m_iHover < m_Items.Count() && m_Items[m_iHover].hint[0] ) ? m_Items[m_iHover].hint : "RELOCATION // CITY 27" );
	const int th = surface()->GetFontTall( m_hFontSmall );
	DrawText( m_hFontSmall, ix + is + (int)( w * 0.008f ), iy + ( is - th ) / 2, Color( 185, 188, 184, (int)( 235 * show ) ), hint );
}

void CRPMMainMenu::DrawLoading( int w, int h, float t )
{
	const float a = EaseOut( ( t - m_flLoadShown ) / 0.35f );
	// RELOCλTION / CITY 27 logo stays on top-left; sleek orange-accented progress bar & gameplay tip below
	const int tw = (int)( w * 0.35f ), th = tw / 4;
	surface()->DrawSetColor( 255, 255, 255, 255 );
	surface()->DrawSetTexture( Tex( m_iTexTitle, "vgui/hl2rpm/menu/title" ) );
	surface()->DrawTexturedRect( (int)( w * 0.056f ), (int)( h * 0.145f ), (int)( w * 0.056f ) + tw, (int)( h * 0.145f ) + th );

	const int x = (int)( w * 0.062f ), by = (int)( h * 0.74f );
	const int bw = (int)( w * 0.34f ), bh = MAX( 3, (int)( h * 0.0045f ) );
	surface()->DrawSetColor( 255, 255, 255, (int)( 32 * a ) );
	surface()->DrawFilledRect( x, by, x + bw, by + bh );
	const float p = MenuClamp01( m_flLoadProgress );
	surface()->DrawSetColor( 226, 120, 52, (int)( 235 * a ) );
	surface()->DrawFilledRect( x, by, x + (int)( bw * p ), by + bh );
	const float run = fmodf( t * 0.45f, 1.0f );
	const int rx = x + (int)( bw * run );
	surface()->DrawSetColor( 255, 220, 185, (int)( 95 * a ) );
	surface()->DrawFilledRectFade( MAX( x, rx - (int)( w * 0.04f ) ), by, rx, by + bh, 0, 255, true );

	static const char *s_Tips[][2] =
	{
		{ "Hold R or press H to put your weapon away. Citizens talk more readily to an unarmed man.", "Удерживайте R или нажмите H, чтобы убрать оружие. С безоружным горожане говорят охотнее." },
		{ "Tab opens the character menu: skills, inventory, quests and notes.", "Tab открывает меню персонажа: навыки, инвентарь, задания и записки." },
		{ "A bobby pin and a steady hand open most locks. A broken pin is spent.", "Шпилька и твёрдая рука откроют большинство замков. Сломанная шпилька пропадает." },
		{ "Taking from a container that has an owner is theft, if someone sees it.", "Взять из чужого ящика - кража, если кто-то это увидит." },
		{ "Suits protect you and change the HUD. Without one you only feel your pulse.", "Костюм защищает и меняет интерфейс. Без него вы чувствуете лишь свой пульс." },
		{ "A hacked terminal can open doors, switch off force fields and turn turrets.", "Взломанный терминал откроет двери, отключит силовые поля и перенастроит турели." },
		{ "Speech checks in dialogs are shown in green when you can pass them.", "Проверки навыков в диалогах подсвечены зелёным, если вы их пройдёте." },
		{ "Sit on a bench or a bed with E: time to rest and look around.", "На скамейку или кровать можно сесть клавишей E: время отдохнуть и осмотреться." },
	};
	const int tip = m_iTip % ARRAYSIZE( s_Tips );
	const char *s = IsRussian() ? s_Tips[tip][1] : s_Tips[tip][0];
	DrawText( m_hFontSmall, x + 1, by + (int)( h * 0.024f ) + 1, Color( 0, 0, 0, (int)( 200 * a ) ), s );
	DrawText( m_hFontSmall, x, by + (int)( h * 0.024f ), Color( 195, 198, 192, (int)( 245 * a ) ), s );
}

// Bottom-right global rotating Orange Lambda segmented ring spinner (matches startup_loading.vtf across the entire game)
static void DrawLoadingLambdaSpinner( int &texId, int w, int h, float t )
{
	if ( texId == -1 )
	{
		texId = surface()->CreateNewTextureID();
		surface()->DrawSetTextureFile( texId, "vgui/hl2rpm/menu/loading_lambda", true, false );
	}
	const int vs = (int)( h * 0.092f );
	const int vx = w - (int)( h * 0.042f ) - vs;
	const int vy = h - (int)( h * 0.042f ) - vs;
	const float turns = t * cl_rpm_mainmenu_spinner_speed.GetFloat();
	const int frame = ( (int)( ( turns - floorf( turns ) ) * 32.0f ) ) & 31;
	const float u0 = ( frame % 8 ) / 8.0f, v0 = ( frame / 8 ) / 4.0f;
	surface()->DrawSetColor( 255, 255, 255, 255 );
	surface()->DrawSetTexture( texId );
	surface()->DrawTexturedSubRect( vx, vy, vx + vs, vy + vs, u0, v0, u0 + 1.0f / 8.0f, v0 + 1.0f / 4.0f );
}

// Drive console/startup_loading and console/loading animated VTF frames using wall-clock Plat_FloatTime()
// so they spin smoothly even when gpGlobals->curtime is frozen during startup, map loads, or changelevel transitions.
static void UpdateEngineLoadingTextures( float t )
{
	const float turns = t * cl_rpm_mainmenu_spinner_speed.GetFloat();
	const int frame = ( (int)( ( turns - floorf( turns ) ) * 32.0f ) ) & 31;
	static const char *s_pszMats[] = { "console/startup_loading", "console/loading" };
	for ( int i = 0; i < ARRAYSIZE( s_pszMats ); i++ )
	{
		IMaterial *pMat = materials->FindMaterial( s_pszMats[i], TEXTURE_GROUP_VGUI, false );
		if ( !pMat || pMat->IsErrorMaterial() )
			continue;
		bool bFound = false;
		IMaterialVar *pVar = pMat->FindVar( "$frame", &bFound, false );
		if ( bFound && pVar )
			pVar->SetIntValue( frame );
	}
}

void CRPMMainMenu::DrawLoadingWheel( int w, int h, float t )
{
	DrawLoadingLambdaSpinner( m_iTexLambda, w, h, t );
}

void CRPMMainMenu::Paint()
{
	const int w = GetWide(), h = GetTall();
	const float t = Now();
	if ( m_eState == ST_HIDDEN )
		return;

	if ( m_eState == ST_PAUSE )
		DrawPause( w, h );
	else
		DrawWall( w, h, t );

	if ( m_eState == ST_LOADING )
		DrawLoading( w, h, t );
	else
	{
		DrawItems( w, h, t );
		DrawFooter( w, h, t );
	}

	if ( m_eState == ST_LOADING || engine->IsDrawingLoadingImage() )
		DrawLoadingWheel( w, h, t );
}

// Global overlay on PANEL_TOOLS so the bottom-right rotating Orange Lambda appears on EVERY loading
// screen in the game (including in-game changelevel transitions and quickloads when GameUI is hidden).
class CRPMLoadingOverlay : public Panel
{
	DECLARE_CLASS_SIMPLE( CRPMLoadingOverlay, Panel );
public:
	CRPMLoadingOverlay( VPANEL parent ) : BaseClass( NULL, "HL2RPMLoadingOverlay" ), m_iTexLambda( -1 )
	{
		SetParent( parent );
		SetProportional( false );
		SetZPos( 999 );
		SetPaintBackgroundEnabled( false );
		SetPaintBorderEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetMouseInputEnabled( false );
		SetVisible( false );
		ivgui()->AddTickSignal( GetVPanel(), 0 );
	}

	virtual void OnTick()
	{
		const float t = Now();
		UpdateEngineLoadingTextures( t );

		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		SetBounds( 0, 0, sw, sh );

		bool bLoadingDisc = false;
		static const VGuiPanel_t s_Roots[] = { PANEL_ROOT, PANEL_INGAMESCREENS, PANEL_GAMEUIDLL };
		for ( int r = 0; r < ARRAYSIZE( s_Roots ); r++ )
		{
			VPANEL pRoot = enginevgui->GetPanel( s_Roots[r] );
			if ( !pRoot )
				continue;
			VPANEL disc = FindChild( pRoot, "CLoadingDiscPanel" );
			if ( !disc )
				disc = FindChild( pRoot, "LoadingDiscPanel" );
			if ( disc && ipanel()->IsVisible( disc ) )
			{
				bLoadingDisc = true;
				break;
			}
		}

		const bool bEngineLoading = engine->IsDrawingLoadingImage() || bLoadingDisc;
		const bool bMenuAlreadyDraws = s_pMainMenu && s_pMainMenu->IsDrawingLoadingWheel();
		const bool bWant = bEngineLoading && !bMenuAlreadyDraws;
		if ( bWant != IsVisible() )
			SetVisible( bWant );
	}

	virtual void Paint()
	{
		DrawLoadingLambdaSpinner( m_iTexLambda, GetWide(), GetTall(), Now() );
	}

private:
	int m_iTexLambda;
};

static CRPMLoadingOverlay *s_pLoadingOverlay = NULL;

float RPMMainMenu_GetPauseFade()
{
	return ( s_pMainMenu && cl_rpm_mainmenu.GetBool() ) ? s_pMainMenu->PauseFade() : 0.0f;
}

//-----------------------------------------------------------------------------
// created after GameUI (CHLClient::PostInit), removed before VGui_Shutdown
//-----------------------------------------------------------------------------
void RPMMainMenu_Create()
{
	if ( !s_pLoadingOverlay )
	{
		VPANEL tools = enginevgui->GetPanel( PANEL_TOOLS );
		if ( tools )
			s_pLoadingOverlay = new CRPMLoadingOverlay( tools );
	}
	if ( s_pMainMenu )
		return;
	VPANEL root = enginevgui->GetPanel( PANEL_GAMEUIDLL );
	if ( !root )
		return;
	s_pMainMenu = new CRPMMainMenu( root );

	// GameUI's own way to replace its menu (TF2 does it): its menu items go, GameUI keeps our panel
	// visible and in front when the menu opens. Without it GameUI shows its CGameMenu again and again.
	CSysModule *pModule = g_pFullFileSystem->LoadModule( "GameUI", "EXECUTABLE_PATH", false );
	CreateInterfaceFn factory = pModule ? Sys_GetFactory( pModule ) : NULL;
	IGameUI *pGameUI = factory ? (IGameUI *)factory( GAMEUI_INTERFACE_VERSION, NULL ) : NULL;
	if ( pGameUI && cl_rpm_mainmenu.GetBool() && !CommandLine()->FindParm( "-stockmenu" ) )
	{
		pGameUI->SetMainMenuOverride( s_pMainMenu->GetVPanel() );
		s_pGameUI = pGameUI;
		DevMsg( "[mainmenu] GameUI menu replaced\n" );
	}
}

void RPMMainMenu_Destroy()
{
	if ( s_pLoadingOverlay )
	{
		s_pLoadingOverlay->SetParent( (VPANEL)NULL );
		delete s_pLoadingOverlay;
		s_pLoadingOverlay = NULL;
	}
	if ( !s_pMainMenu )
		return;
	// GameUI outlives client.dll: it must forget our panel, or it calls into it at exit (EIP 0)
	if ( s_pGameUI )
	{
		s_pGameUI->SetMainMenuOverride( 0 );
		s_pGameUI = NULL;
	}
	s_pMainMenu->RestoreStockMenu();
	s_pMainMenu->SetParent( (VPANEL)NULL );
	delete s_pMainMenu;
	s_pMainMenu = NULL;
}

CON_COMMAND( cl_rpm_mainmenu_dump, "HL2RPM: the panels of GameUI's root (names, popup, visible)" )
{
	VPANEL root = enginevgui->GetPanel( PANEL_GAMEUIDLL );
	for ( int i = 0; i < ipanel()->GetChildCount( root ); i++ )
	{
		VPANEL c = ipanel()->GetChild( root, i );
		Msg( "%s popup %d visible %d\n", ipanel()->GetName( c ), ipanel()->IsPopup( c ), ipanel()->IsVisible( c ) );
		for ( int j = 0; j < ipanel()->GetChildCount( c ); j++ )
		{
			VPANEL d = ipanel()->GetChild( c, j );
			Msg( "    %s popup %d visible %d\n", ipanel()->GetName( d ), ipanel()->IsPopup( d ), ipanel()->IsVisible( d ) );
		}
	}
}
