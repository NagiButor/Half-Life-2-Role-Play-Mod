//========= HL2RPM ============================================================//
//
// Purpose: Implementation of client-side x64 SP netconfig, .tga thumbnail
//          capture & RGBA preview loader, F5/F9 quicksave/quickload support,
//          HUD save toast, and CRPMMainMenu Save & Load pages.
//
//=============================================================================//
#include "cbase.h"
#include "hl2rpm_save_client.h"
#include "bitmap/tgawriter.h"
#include "tier1/callqueue.h"
#include "hl2rpm_gpuprof_d3d.h"
#include "deferred/cdeferred_manager_client.h"
#include "igamesystem.h"
#include "iviewrender.h"
#include "ienginevgui.h"
#include "filesystem.h"
#include "inputsystem/iinputsystem.h"
#include "tier1/fmtstr.h"
#include "tier1/utlbuffer.h"
#include "iefx.h"
#include "decals.h"
#include "model_types.h"
#include "engine/IStaticPropMgr.h"
#include "c_te_legacytempents.h"
#include "hl2rpm_items.h"
#include "hl2rpm_ui.h"
#include <vgui/ISurface.h>
#include <vgui/IVGui.h>
#include <vgui/IPanel.h>
#include <vgui/IScheme.h>
#include <vgui_controls/Panel.h>
#include <time.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

static ConVar cl_rpm_f5_quicksave( "cl_rpm_f5_quicksave", "1", FCVAR_ARCHIVE, "HL2RPM: F5 triggers Quicksave (save quick) in singleplayer" );
static ConVar cl_rpm_save_toast( "cl_rpm_save_toast", "1", FCVAR_ARCHIVE, "HL2RPM: show HUD notification on quicksave / autosave" );

static CRPMMainMenuSaveLoadView s_MenuSaveLoadView;
static bool s_bPauseThumbValid = false;

CRPMMainMenuSaveLoadView *HL2RPMSaveClient_GetMenuView()
{
	return &s_MenuSaveLoadView;
}

static bool IsClientRussian()
{
	return !Q_stricmp( RPMItems::Language(), "russian" );
}

//=============================================================================
// 1. Singleplayer x64 Loopback NetConfig (fixes SendProxy -1 crash & 20Hz lag)
//=============================================================================
void HL2RPMSaveClient_EnforceSingleplayerNetConfig( bool bEarlyInit )
{
	if ( !cvar )
		return;

	// Always disable cl_localnetworkbackdoor on 2025 MP x64 engine before any map load!
	if ( ConVar *pBackdoor = cvar->FindVar( "cl_localnetworkbackdoor" ) )
	{
		if ( pBackdoor->GetInt() != 0 )
			pBackdoor->SetValue( 0 );
	}

	if ( bEarlyInit || ( gpGlobals && gpGlobals->maxClients == 1 ) )
	{
		static const struct { const char *name; float val; } s_ClientSPVars[] =
		{
			{ "rate",					1048576.0f },
			{ "cl_updaterate",			67.0f },
			{ "cl_cmdrate",				67.0f },
			{ "cl_interp_ratio",		1.0f },
			{ "cl_interp",				0.015f },
			{ "mp_decals",				2048.0f },
		};
		for ( int i = 0; i < ARRAYSIZE( s_ClientSPVars ); ++i )
		{
			if ( ConVar *pVar = cvar->FindVar( s_ClientSPVars[i].name ) )
				pVar->SetValue( s_ClientSPVars[i].val );
		}
	}
}

//=============================================================================
// 2. HUD Save Toast Notification
//=============================================================================
static float s_flSaveToastUntil = 0.0f;
static float s_flSaveToastStart = 0.0f;
static char  s_szSaveToastText[128] = "";

static void TriggerSaveToast( const char *pszText )
{
	if ( !cl_rpm_save_toast.GetBool() || !pszText || !pszText[0] )
		return;
	const float now = (float)Plat_FloatTime();
	s_flSaveToastStart = now;
	s_flSaveToastUntil = now + 2.6f;
	Q_strncpy( s_szSaveToastText, pszText, sizeof( s_szSaveToastText ) );
}

class CRPMSaveToastOverlay : public Panel
{
	DECLARE_CLASS_SIMPLE( CRPMSaveToastOverlay, Panel );
public:
	CRPMSaveToastOverlay( VPANEL parent ) : BaseClass( NULL, "RPMSaveToastOverlay" )
	{
		SetParent( parent );
		SetProportional( false );
		SetPaintBackgroundEnabled( false );
		SetPaintBorderEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetZPos( 120 );
		m_hFont = INVALID_FONT;
		m_iLastScreenH = 0;
		ivgui()->AddTickSignal( GetVPanel(), 30 );
	}

	virtual void OnTick() override
	{
		const float now = (float)Plat_FloatTime();
		const bool bShow = ( now < s_flSaveToastUntil ) && engine->IsInGame() && !engine->IsLevelMainMenuBackground();
		if ( bShow != IsVisible() )
			SetVisible( bShow );
		if ( bShow )
		{
			int sw, sh;
			surface()->GetScreenSize( sw, sh );
			SetBounds( 0, 0, sw, sh );
		}
	}

	virtual void Paint() override
	{
		const float now = (float)Plat_FloatTime();
		if ( now >= s_flSaveToastUntil || !s_szSaveToastText[0] )
			return;

		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		if ( m_hFont == INVALID_FONT || m_iLastScreenH != sh )
		{
			m_iLastScreenH = sh;
			if ( m_hFont == INVALID_FONT )
				m_hFont = surface()->CreateFont();
			surface()->SetFontGlyphSet( m_hFont, "Tahoma", Max( 13, (int)( sh * 0.0185f ) ), 700, 0, 0, ISurface::FONTFLAG_ANTIALIAS | ISurface::FONTFLAG_DROPSHADOW );
		}

		float alpha = 1.0f;
		const float elapsed = now - s_flSaveToastStart;
		const float remain = s_flSaveToastUntil - now;
		if ( elapsed < 0.22f )
			alpha = elapsed / 0.22f;
		else if ( remain < 0.45f )
			alpha = remain / 0.45f;
		alpha = clamp( alpha, 0.0f, 1.0f );

		wchar_t wsz[128];
		V_UTF8ToUnicode( s_szSaveToastText, wsz, sizeof( wsz ) );
		int tw = 0, th = 0;
		surface()->GetTextSize( m_hFont, wsz, tw, th );

		const int padX = RPMUI::Sc( 16 );
		const int padY = RPMUI::Sc( 10 );
		const int boxW = tw + padX * 2;
		const int boxH = th + padY * 2;
		const int boxX = RPMUI::Sc( 32 );
		const int boxY = RPMUI::Sc( 32 );
		const RPMUI::Palette_t &pal = RPMUI::Pal();

		// Standard HL2 HUD rounded translucent box in current suit color
		RPMUI::Plate( boxX, boxY, boxW, boxH, (int)( 108 * alpha ), RPMUI::Sc( 7 ) );

		surface()->DrawSetTextFont( m_hFont );
		surface()->DrawSetTextColor( pal.accent.r(), pal.accent.g(), pal.accent.b(), (int)( 255 * alpha ) );
		surface()->DrawSetTextPos( boxX + padX, boxY + ( boxH - th ) / 2 );
		surface()->DrawPrintText( wsz, wcslen( wsz ) );
	}

private:
	HFont m_hFont;
	int   m_iLastScreenH;
};

static CRPMSaveToastOverlay *s_pToastOverlay = NULL;

//=============================================================================
// 3. Thumbnail Capture (.tga) & Client Commands (F5/F9)
//=============================================================================
void HL2RPMSaveClient_OnEnterPauseMenu()
{
	if ( !view || !engine->IsInGame() || engine->IsLevelMainMenuBackground() )
		return;

	g_pFullFileSystem->CreateDirHierarchy( HL2RPM_SAVE_DIR, "MOD" );
	view->WriteSaveGameScreenshotOfSize( HL2RPM_PAUSE_THUMB_REL, HL2RPM_THUMB_WIDTH, HL2RPM_THUMB_HEIGHT, false, false );
	s_bPauseThumbValid = true;
}

static void CollectActiveShells( CUtlBuffer &outBuf )
{
	if ( !tempents || !engine )
		return;
	CUtlVector<RPMSavedShell_t> shells;
	tempents->CollectActiveShells( shells );
	if ( !shells.Count() ) return;

	char szMap[64];
	memset( szMap, 0, sizeof( szMap ) );
	const char *pszLevel = engine->GetLevelName();
	if ( pszLevel && pszLevel[0] )
	{
		Q_FileBase( pszLevel, szMap, sizeof( szMap ) );
		Q_strlower( szMap );
	}

	outBuf.PutUnsignedInt( HL2RPM_SHELLS_REPLAY_MAGIC );
	outBuf.PutUnsignedInt( 1u );
	outBuf.Put( szMap, sizeof( szMap ) );
	outBuf.PutUnsignedInt( (uint32)shells.Count() );
	outBuf.Put( shells.Base(), shells.Count() * (int)sizeof( RPMSavedShell_t ) );
}

// Only two checkpoint types can be outstanding: an ordinary save and a
// dangerous one waiting for the server to confirm survival. Hold their sidecar
// data in memory so a slow disk cannot shift a thumbnail by several seconds.
struct SavePreview_t
{
	int serial;
	bool requested;
	char slot[128];
	CUtlBuffer shells;
	CUtlBuffer tga;

	void Reset()
	{
		serial = 0;
		requested = false;
		slot[0] = 0;
		shells.Purge();
		tga.Purge();
	}

	void PublishImage()
	{
		const int bytes = tga.TellPut();
		if ( slot[0] && bytes > 0 )
		{
			CFmtStr name( "//MOD/SAVE/%s.tga", slot );
			g_pFullFileSystem->AsyncWrite( name.Access(), tga.Detach(), bytes, true );
		}
	}
};
static SavePreview_t s_previews[2];

static SavePreview_t &BeginPreview( int serial, uint32 flags )
{
	SavePreview_t &p = s_previews[( flags & RPMSAVE_FLAG_DANGEROUS ) ? 1 : 0];
	p.Reset();
	p.serial = serial;
	CollectActiveShells( p.shells );
	p.requested = engine->IsInGame() && !engine->IsPaused() &&
		GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
	return p;
}

CON_COMMAND_F( rpm_save_stage, "Stage the frame belonging to this checkpoint", FCVAR_HIDDEN )
{
	if ( args.ArgC() == 3 && Q_atoi( args[1] ) > 0 && engine->IsInGame() )
		BeginPreview( Q_atoi( args[1] ), Q_atoi( args[2] ) );
}

static bool ValidThumbSlot( const char *name )
{
	if ( !name || !name[0] )
		return false;
	for ( size_t i = 0; name[i]; ++i )
	{
		const char c = name[i];
		if ( i >= sizeof( s_previews[0].slot ) - 1 || !( ( c >= '0' && c <= '9' ) ||
			( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || c == '-' || c == '_' ) )
			return false;
	}
	return true;
}

static ConVar r_hl2rpm_thumbnail_async( "r_hl2rpm_thumbnail_async", "1", FCVAR_NONE,
	"Capture save thumbnails with a nonblocking D3D9 readback. 0 uses the material system." );

namespace
{
enum CaptureState { CAPTURE_IDLE, CAPTURE_QUEUED, CAPTURE_POLL, CAPTURE_READY, CAPTURE_FALLBACK };
struct ThumbnailRead_t
{
	CInterlockedInt status;
	int step;
	Rect_t src;
	unsigned char rgb[HL2RPM_THUMB_WIDTH * HL2RPM_THUMB_HEIGHT * 3];
	double readMS;
	int index, serial;
	bool discard;
};
static ThumbnailRead_t s_read;

// The render queue has exclusive use of step, src, rgb and readMS until it
// publishes a result. Save filenames and engine calls stay on the main thread.
void RT_ThumbnailStep()
{
	const double start = Plat_FloatTime();
	const Rect_t &r = s_read.src;
	const int result = GPUThumbD3D_Step( s_read.step++, r.x, r.y, r.width, r.height,
		HL2RPM_THUMB_WIDTH, HL2RPM_THUMB_HEIGHT, s_read.rgb );
	s_read.readMS += 1000 * ( Plat_FloatTime() - start );
	s_read.status = result < 0 ? CAPTURE_FALLBACK : result > 0 ? CAPTURE_READY : CAPTURE_POLL;
}

void QueueThumbTask( void ( *fn )() )
{
	CMatRenderContextPtr ctx( materials );
	ICallQueue *queue = ctx->GetCallQueue();
	if ( queue )
		queue->QueueCall( fn );
	else
		fn();
}

void CancelThumbnail()
{
	s_previews[0].Reset();
	s_previews[1].Reset();
	if ( s_read.status != CAPTURE_IDLE )
	{
		s_read.discard = true;
		QueueThumbTask( GPUThumbD3D_Release );
	}
}
}

void HL2RPMSaveClient_CaptureFrame( int x, int y, int width, int height )
{
	const int state = s_read.status;
	if ( state == CAPTURE_QUEUED || ( state == CAPTURE_IDLE && !s_previews[0].requested && !s_previews[1].requested ) || width <= 0 || height <= 0 )
		return;

	const int w = HL2RPM_THUMB_WIDTH, h = HL2RPM_THUMB_HEIGHT;
	Rect_t src = { x, y, width, height };
	if ( s_read.discard )
	{
		s_read.discard = false;
		s_read.status = CAPTURE_IDLE;
		return;
	}
	if ( state == CAPTURE_IDLE )
	{
		s_read.index = s_previews[0].requested ? 0 : 1;
		SavePreview_t &p = s_previews[s_read.index];
		p.requested = false;
		s_read.serial = p.serial;
		s_read.readMS = 0;
		s_read.step = 0;
		s_read.src = src;
		static bool tried = false;
		if ( r_hl2rpm_thumbnail_async.GetBool() && !GPUProfD3D_HasDevice() && !tried )
		{
			tried = true;
			char info[256];
			GPUProfD3D_FindDevice( info, sizeof( info ) );
		}
		if ( r_hl2rpm_thumbnail_async.GetBool() && GPUProfD3D_HasDevice() )
		{
			s_read.status = CAPTURE_QUEUED;
			QueueThumbTask( RT_ThumbnailStep );
			return;
		}
	}
	else if ( state == CAPTURE_POLL )
	{
		s_read.status = CAPTURE_QUEUED;
		QueueThumbTask( RT_ThumbnailStep );
		return;
	}
	if ( state != CAPTURE_READY )
	{
		const double start = Plat_FloatTime();
		CMatRenderContextPtr ctx( materials );
		Rect_t dst = { 0, 0, w, h };
		V_memset( s_read.rgb, 0, sizeof( s_read.rgb ) );
		ctx->ReadPixelsAndStretch( &src, &dst, s_read.rgb, IMAGE_FORMAT_RGB888, w * 3 );
		s_read.readMS += 1000 * ( Plat_FloatTime() - start );
	}
	const double copied = Plat_FloatTime();
	SavePreview_t &p = s_previews[s_read.index];
	if ( p.serial == s_read.serial )
	{
		p.tga.EnsureCapacity( w * h * 3 + 1024 );
		if ( TGAWriter::WriteToBuffer( s_read.rgb, p.tga, w, h, IMAGE_FORMAT_RGB888, IMAGE_FORMAT_RGB888 ) )
			p.PublishImage();
	}
	static ConVarRef debug( "sv_rpm_save_debug", true );
	if ( debug.IsValid() && debug.GetBool() )
		Msg( "[rpm-capture] %d read=%.2f tga=%.2f async=%d steps=%d\n", s_read.serial,
			s_read.readMS, 1000 * ( Plat_FloatTime() - copied ), (int)( state == CAPTURE_READY ), s_read.step );
	s_read.status = CAPTURE_IDLE;
}

CON_COMMAND_F( rpm_save_capture_thumb, "Internal: capture or copy .tga thumbnail for a saved slot", FCVAR_HIDDEN )
{
	if ( args.ArgC() < 2 )
		return;

	const char *pszSlot = args[1];
	if ( !ValidThumbSlot( pszSlot ) )
		return;
	const uint32 saveFlags = ( args.ArgC() >= 3 ) ? (uint32)Q_atoi( args[2] ) : 0u;

	g_pFullFileSystem->CreateDirHierarchy( HL2RPM_SAVE_DIR, "MOD" );
	const double startCapture = Plat_FloatTime();
	const int serial = args.ArgC() > 3 ? Q_atoi( args[3] ) : 0;
	SavePreview_t *preview = NULL;
	if ( serial > 0 )
	{
		for ( int i = 0; i < ARRAYSIZE( s_previews ); ++i )
			if ( s_previews[i].serial == serial ) preview = &s_previews[i];
	}
	if ( !preview ) preview = &BeginPreview( serial, saveFlags );
	V_strncpy( preview->slot, pszSlot, sizeof( preview->slot ) );
	CFmtStr relShells( "SAVE/%s%s", pszSlot, HL2RPM_SHELLS_EXT );
	if ( preview->shells.TellPut() > 0 )
		g_pFullFileSystem->WriteFile( relShells.Access(), "MOD", preview->shells );
	else if ( g_pFullFileSystem->FileExists( relShells.Access(), "MOD" ) )
		g_pFullFileSystem->RemoveFile( relShells.Access(), "MOD" );
	preview->shells.Purge();
	CFmtStr relTga( "SAVE/%s.tga", pszSlot );

	bool bCopiedPauseThumb = false;
	if ( engine->IsPaused() && s_bPauseThumbValid && g_pFullFileSystem->FileExists( HL2RPM_PAUSE_THUMB_REL, "MOD" ) )
	{
		CUtlBuffer pauseBuf;
		if ( g_pFullFileSystem->ReadFile( HL2RPM_PAUSE_THUMB_REL, "MOD", pauseBuf ) )
		{
			bCopiedPauseThumb = g_pFullFileSystem->WriteFile( relTga.Access(), "MOD", pauseBuf );
		}
	}

	const double startDraw = Plat_FloatTime();
	if ( bCopiedPauseThumb )
		preview->Reset();
	else if ( preview->tga.TellPut() > 0 )
		preview->PublishImage();
	else if ( !preview->requested && !( s_read.status != CAPTURE_IDLE && s_read.serial == serial ) &&
		view && engine->IsInGame() )
	{
		// The Forward renderer and paused menu do not produce a live Deferred frame.
		view->WriteSaveGameScreenshotOfSize( relTga.Access(), HL2RPM_THUMB_WIDTH, HL2RPM_THUMB_HEIGHT, false, false );
	}

	const double startRefresh = Plat_FloatTime();
	if ( saveFlags & RPMSAVE_FLAG_QUICKSAVE )
	{
		TriggerSaveToast( IsClientRussian() ? "БЫСТРОЕ СОХРАНЕНИЕ" : "QUICKSAVED" );
	}
	else if ( ( saveFlags & RPMSAVE_FLAG_AUTOSAVE ) && !( saveFlags & RPMSAVE_FLAG_DANGEROUS ) )
	{
		TriggerSaveToast( IsClientRussian() ? "АВТОСОХРАНЕНИЕ" : "AUTOSAVED" );
	}
	else if ( saveFlags == 0 )
	{
		TriggerSaveToast( IsClientRussian() ? "ИГРА СОХРАНЕНА" : "GAME SAVED" );
	}

	if ( engine->IsPaused() )
		s_MenuSaveLoadView.RefreshSlots();
	static ConVarRef debug( "sv_rpm_save_debug", true );
	if ( debug.IsValid() && debug.GetBool() )
		Msg( "[rpm-thumb] %s shells=%.2f draw=%.2f refresh=%.2f\n", pszSlot,
			1000 * (startDraw - startCapture), 1000 * (startRefresh - startDraw), 1000 * (Plat_FloatTime() - startRefresh) );
}

struct PendingClientDecal_t
{
	RPMClientReplayDecal_t	rec;
	int						waitFrames;
	int						readyFrames;
};

static CUtlVector<PendingClientDecal_t> s_PendingDecals;

static void LoadStagedDecalsFromDisk()
{
	if ( !g_pFullFileSystem || !g_pFullFileSystem->FileExists( HL2RPM_RESTORE_DECALS_REL, "MOD" ) )
		return;

	CUtlBuffer buf;
	const bool bRead = g_pFullFileSystem->ReadFile( HL2RPM_RESTORE_DECALS_REL, "MOD", buf );
	g_pFullFileSystem->RemoveFile( HL2RPM_RESTORE_DECALS_REL, "MOD" );
	if ( !bRead || buf.GetBytesRemaining() < (int)( sizeof( uint32 ) * 3 ) )
		return;

	const uint32 magic = buf.GetUnsignedInt();
	const uint32 version = buf.GetUnsignedInt();
	const uint32 count = buf.GetUnsignedInt();
	if ( magic != HL2RPM_DECALS_REPLAY_MAGIC || version != 1u || count > 4096u )
		return;

	const uint32 neededBytes = count * (uint32)sizeof( RPMClientReplayDecal_t );
	if ( (uint32)buf.GetBytesRemaining() < neededBytes )
		return;

	s_PendingDecals.RemoveAll();
	s_PendingDecals.EnsureCapacity( (int)count );
	for ( uint32 i = 0; i < count; ++i )
	{
		PendingClientDecal_t item;
		buf.Get( &item.rec, sizeof( RPMClientReplayDecal_t ) );
		item.rec.material[sizeof( item.rec.material ) - 1] = '\0';
		item.waitFrames = 0;
		item.readyFrames = 0;
		s_PendingDecals.AddToTail( item );
	}
}

static void ProcessPendingDecalReplay()
{
	if ( !engine->IsInGame() || engine->IsLevelMainMenuBackground() )
		return;

	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pLocal || !effects || !cl_entitylist )
		return;

	// Belt-and-suspenders: pick up staged decals on first active client frame if command arrived early
	if ( s_PendingDecals.Count() == 0 && g_pFullFileSystem && g_pFullFileSystem->FileExists( HL2RPM_RESTORE_DECALS_REL, "MOD" ) )
	{
		LoadStagedDecalsFromDisk();
	}

	if ( s_PendingDecals.Count() <= 0 )
		return;

	C_BaseEntity *pWorld = cl_entitylist->GetEnt( 0 );
	if ( !pWorld || !pWorld->GetModel() )
		return;

	for ( int i = 0; i < s_PendingDecals.Count(); )
	{
		PendingClientDecal_t &entry = s_PendingDecals[i];
		RPMClientReplayDecal_t &r = entry.rec;

		int decalIndex = effects->Draw_DecalIndexFromName( r.material );
		if ( decalIndex < 0 && decalsystem )
			decalIndex = decalsystem->GetDecalIndexForName( r.material );

		if ( decalIndex < 0 )
		{
			s_PendingDecals.Remove( i );
			continue;
		}

		const Vector vPos( r.vecPos[0], r.vecPos[1], r.vecPos[2] );
		const Vector vStart( r.vecStart[0], r.vecStart[1], r.vecStart[2] );

		if ( r.kind == RPM_DECAL_WORLD )
		{
			effects->DecalShoot( decalIndex, 0, pWorld->GetModel(), pWorld->GetAbsOrigin(), pWorld->GetAbsAngles(), vPos, NULL, r.flags );
			s_PendingDecals.Remove( i );
			continue;
		}
		else if ( r.kind == RPM_DECAL_STATICPROP )
		{
			if ( staticpropmgr && r.hitbox > 0 )
			{
				Vector shotDir = vPos - vStart;
				const float flLen = VectorNormalize( shotDir );
				const Vector rayStart = ( flLen > 0.01f ) ? vStart : ( vPos + Vector( 0.0f, 0.0f, 8.0f ) );
				const Vector traceExt = ( flLen > 0.01f ) ? ( vStart + shotDir * ( flLen + 8.0f ) ) : ( vPos - Vector( 0.0f, 0.0f, 8.0f ) );
				trace_t tr;
				staticpropmgr->AddDecalToStaticProp( rayStart, traceExt, r.hitbox - 1, decalIndex, true, tr );
			}
			s_PendingDecals.Remove( i );
			continue;
		}
		else if ( r.kind == RPM_DECAL_PROJECTED )
		{
			const QAngle ang( r.angRotation[0], r.angRotation[1], r.angRotation[2] );
			Vector fwd, endpos;
			AngleVectors( ang, &fwd );
			VectorMA( vPos, r.flDistance, fwd, endpos );

			trace_t tr;
			CTraceFilterHitAll traceFilter;
			UTIL_TraceLine( vPos, endpos, MASK_ALL, &traceFilter, &tr );
			if ( tr.fraction < 1.0f && tr.m_pEnt )
			{
				if ( tr.hitbox != 0 && staticpropmgr )
					staticpropmgr->AddDecalToStaticProp( vPos, endpos, tr.hitbox - 1, decalIndex, false, tr );
				else
					tr.m_pEnt->AddDecal( vPos, endpos, endpos, tr.hitbox, decalIndex, false, tr );
			}
			s_PendingDecals.Remove( i );
			continue;
		}
		else if ( r.kind == RPM_DECAL_ENTITY )
		{
			C_BaseEntity *pEnt = ( r.entIndex > 0 ) ? cl_entitylist->GetEnt( r.entIndex ) : NULL;
			if ( !pEnt || !pEnt->GetModel() )
			{
				if ( ++entry.waitFrames <= 120 )
				{
					++i;
					continue;
				}
				s_PendingDecals.Remove( i );
				continue;
			}

			const int modelType = modelinfo->GetModelType( pEnt->GetModel() );
			if ( modelType == mod_studio && ++entry.readyFrames < 3 )
			{
				++i;
				continue;
			}

			Vector worldPos, worldStart;
			VectorTransform( vPos, pEnt->EntityToWorldTransform(), worldPos );
			VectorTransform( vStart, pEnt->EntityToWorldTransform(), worldStart );

			Vector shotDir = worldPos - worldStart;
			const float flLen = VectorNormalize( shotDir );
			if ( modelType == mod_brush && flLen <= 0.01f )
			{
				effects->DecalShoot( decalIndex, r.entIndex, pEnt->GetModel(), pEnt->GetAbsOrigin(), pEnt->GetAbsAngles(), worldPos, NULL, r.flags );
			}
			else if ( flLen > 0.01f )
			{
				trace_t tr;
				const Vector traceExt = worldStart + shotDir * ( flLen + 8.0f );
				pEnt->AddDecal( worldStart, traceExt, worldPos, r.hitbox, decalIndex, true, tr );
			}

			s_PendingDecals.Remove( i );
			continue;
		}

		s_PendingDecals.Remove( i );
	}
}

static CUtlVector<RPMSavedShell_t> s_PendingShells;
static int s_nPendingShellReadyFrames = 0;

static void LoadStagedShellsFromDisk()
{
	if ( !g_pFullFileSystem || !g_pFullFileSystem->FileExists( HL2RPM_RESTORE_SHELLS_REL, "MOD" ) )
		return;

	CUtlBuffer buf;
	const bool bRead = g_pFullFileSystem->ReadFile( HL2RPM_RESTORE_SHELLS_REL, "MOD", buf );
	g_pFullFileSystem->RemoveFile( HL2RPM_RESTORE_SHELLS_REL, "MOD" );
	if ( !bRead || buf.GetBytesRemaining() < (int)( sizeof( uint32 ) * 3 + 64 ) )
		return;

	const uint32 magic = buf.GetUnsignedInt();
	const uint32 version = buf.GetUnsignedInt();
	char szSavedMap[64];
	buf.Get( szSavedMap, sizeof( szSavedMap ) );
	szSavedMap[sizeof( szSavedMap ) - 1] = '\0';
	const uint32 count = buf.GetUnsignedInt();
	if ( magic != HL2RPM_SHELLS_REPLAY_MAGIC || version != 1u || count > 2048u )
		return;

	// Verify map matches if both are known
	if ( szSavedMap[0] && engine && engine->GetLevelName() && engine->GetLevelName()[0] )
	{
		char szCurMap[64];
		Q_FileBase( engine->GetLevelName(), szCurMap, sizeof( szCurMap ) );
		if ( szCurMap[0] && Q_stricmp( szSavedMap, szCurMap ) != 0 )
			return;
	}

	const uint32 neededBytes = count * (uint32)sizeof( RPMSavedShell_t );
	if ( (uint32)buf.GetBytesRemaining() < neededBytes )
		return;

	s_PendingShells.RemoveAll();
	s_PendingShells.SetCount( (int)count );
	buf.Get( s_PendingShells.Base(), (int)neededBytes );
	for ( int i = 0; i < s_PendingShells.Count(); ++i )
		s_PendingShells[i].modelName[sizeof( s_PendingShells[i].modelName ) - 1] = '\0';
	s_nPendingShellReadyFrames = 0;
}

static void ProcessPendingShellReplay()
{
	if ( !engine->IsInGame() || engine->IsLevelMainMenuBackground() )
		return;

	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pLocal || !tempents )
		return;

	// Belt-and-suspenders: pick up staged shells on first active client frame if command arrived early
	if ( s_PendingShells.Count() == 0 && g_pFullFileSystem && g_pFullFileSystem->FileExists( HL2RPM_RESTORE_SHELLS_REL, "MOD" ) )
	{
		LoadStagedShellsFromDisk();
	}

	if ( s_PendingShells.Count() <= 0 )
		return;

	// Wait 2 active in-game frames so CTempEnts::LevelInit / Clear has finished
	if ( ++s_nPendingShellReadyFrames < 2 )
		return;

	tempents->RestoreSavedShells( s_PendingShells.Base(), s_PendingShells.Count() );
	s_PendingShells.RemoveAll();
	s_nPendingShellReadyFrames = 0;
}

CON_COMMAND_F( rpm_save_client_restored, "Internal: client post-restore sync", FCVAR_HIDDEN )
{
	HL2RPMSaveClient_EnforceSingleplayerNetConfig( false );
	LoadStagedDecalsFromDisk();
	LoadStagedShellsFromDisk();
}

CON_COMMAND( rpm_quicksave, "HL2RPM: Quicksave current game (F5 / F6)" )
{
	if ( engine->IsInGame() && !engine->IsLevelMainMenuBackground() )
		engine->ClientCmd_Unrestricted( "save quick\n" );
}

CON_COMMAND( rpm_quickload, "HL2RPM: Quickload last quicksave (F9)" )
{
	engine->ClientCmd_Unrestricted( "load quick\n" );
}

class CHL2RPMSaveClientSystem : public CAutoGameSystemPerFrame
{
public:
	CHL2RPMSaveClientSystem()
		: CAutoGameSystemPerFrame( "CHL2RPMSaveClientSystem" ),
		  m_bF5WasDown( false ),
		  m_bF9WasDown( false )
	{
	}

	virtual bool Init() override
	{
		HL2RPMSaveClient_EnforceSingleplayerNetConfig( true );
		materials->AddReleaseFunc( GPUThumbD3D_Release );
		return true;
	}

	virtual void LevelInitPreEntity() override
	{
		HL2RPMSaveClient_EnforceSingleplayerNetConfig( false );
		s_bPauseThumbValid = false;
		if ( !s_pToastOverlay && enginevgui )
		{
			VPANEL clientRoot = enginevgui->GetPanel( PANEL_CLIENTDLL );
			if ( clientRoot )
				s_pToastOverlay = new CRPMSaveToastOverlay( clientRoot );
		}
	}

	virtual void LevelShutdownPreEntity() override
	{
		CancelThumbnail();
		s_PendingDecals.RemoveAll();
		s_PendingShells.RemoveAll();
		s_nPendingShellReadyFrames = 0;
	}

	virtual void Shutdown() override
	{
		materials->RemoveReleaseFunc( GPUThumbD3D_Release );
		CancelThumbnail();
		s_PendingDecals.RemoveAll();
		s_PendingShells.RemoveAll();
		s_nPendingShellReadyFrames = 0;
		if ( s_pToastOverlay )
		{
			s_pToastOverlay->MarkForDeletion();
			s_pToastOverlay = NULL;
		}
	}

	virtual void Update( float frametime ) override
	{
		if ( !inputsystem || !engine->IsInGame() || engine->IsLevelMainMenuBackground() )
		{
			m_bF5WasDown = false;
			m_bF9WasDown = false;
			return;
		}

		ProcessPendingDecalReplay();
		ProcessPendingShellReplay();

		const bool bMenuOrConsoleUp = engine->IsPaused() || engine->Con_IsVisible() || surface()->IsCursorVisible();
		const bool bF5Down = inputsystem->IsButtonDown( KEY_F5 );
		const bool bF9Down = inputsystem->IsButtonDown( KEY_F9 );

		if ( !bMenuOrConsoleUp )
		{
			// Support F5 Quicksave even when legacy config.cfg still has F5 bound to 'jpeg'
			if ( bF5Down && !m_bF5WasDown && cl_rpm_f5_quicksave.GetBool() )
			{
				const char *pszSaveBind = engine->Key_LookupBinding( "save quick" );
				if ( !pszSaveBind || Q_stricmp( pszSaveBind, "F5" ) != 0 )
					engine->ClientCmd_Unrestricted( "save quick\n" );
			}

			// Support F9 Quickload even if unbound in custom config
			if ( bF9Down && !m_bF9WasDown )
			{
				const char *pszLoadBind = engine->Key_LookupBinding( "load quick" );
				if ( !pszLoadBind || !pszLoadBind[0] )
					engine->ClientCmd_Unrestricted( "load quick\n" );
			}
		}

		m_bF5WasDown = bF5Down;
		m_bF9WasDown = bF9Down;
	}

private:
	bool m_bF5WasDown;
	bool m_bF9WasDown;
};

static CHL2RPMSaveClientSystem g_HL2RPMSaveClientSystem;

//=============================================================================
// 4. Newest Save Scanner for CRPMMainMenu ("Continue")
//=============================================================================
bool HL2RPMSaveClient_FindNewestSave(
	char *pszOutSlot,
	int maxSlotLen,
	char *pszOutHint,
	int maxHintLen,
	bool bRussian )
{
	if ( pszOutSlot && maxSlotLen > 0 )
		pszOutSlot[0] = '\0';
	if ( pszOutHint && maxHintLen > 0 )
		pszOutHint[0] = '\0';

	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
	uint64 newestTime = 0;
	RPMSaveFileHeader_t bestHdr;
	memset( &bestHdr, 0, sizeof( bestHdr ) );
	char szBestSlot[MAX_PATH] = "";

	for ( const char *pszFile = g_pFullFileSystem->FindFirstEx( "SAVE/*.rpmsav", "MOD", &hFind );
		  pszFile != NULL;
		  pszFile = g_pFullFileSystem->FindNext( hFind ) )
	{
		if ( !Q_stricmp( pszFile, "autosavedangerous.rpmsav" ) )
			continue;

		CFmtStr relPath( "SAVE/%s", pszFile );
		FileHandle_t fh = g_pFullFileSystem->Open( relPath.Access(), "rb", "MOD" );
		if ( fh != FILESYSTEM_INVALID_HANDLE )
		{
			RPMSaveFileHeader_t hdr;
			if ( g_pFullFileSystem->Read( &hdr, sizeof( hdr ), fh ) == (int)sizeof( hdr ) &&
				 memcmp( hdr.magic, HL2RPM_SAVE_MAGIC_STR, 8 ) == 0 &&
				 !( hdr.flags & RPMSAVE_FLAG_DANGEROUS ) &&
				 hdr.saveTimestampUTC >= newestTime )
			{
				newestTime = hdr.saveTimestampUTC;
				bestHdr = hdr;
				Q_StripExtension( pszFile, szBestSlot, sizeof( szBestSlot ) );
			}
			g_pFullFileSystem->Close( fh );
		}
	}
	if ( hFind != FILESYSTEM_INVALID_FIND_HANDLE )
		g_pFullFileSystem->FindClose( hFind );

	if ( !szBestSlot[0] )
		return false;

	if ( pszOutSlot && maxSlotLen > 0 )
		Q_strncpy( pszOutSlot, szBestSlot, maxSlotLen );

	if ( pszOutHint && maxHintLen > 0 )
	{
		time_t tt = (time_t)bestHdr.saveTimestampUTC;
		struct tm *lt = localtime( &tt );
		char szWhen[64] = "";
		if ( lt )
			strftime( szWhen, sizeof( szWhen ), "%d.%m.%Y  %H:%M", lt );

		const char *pszLabel = bestHdr.saveTitle[0] ? bestHdr.saveTitle : szBestSlot;
		Q_snprintf( pszOutHint, maxHintLen, "%s  %s  —  %s",
			bRussian ? "Последнее сохранение:" : "Last save:",
			pszLabel, szWhen );
	}
	return true;
}

//=============================================================================
// 5. Minimal Uncompressed 24/32-bit TGA -> VGUI RGBA Texture Loader
//=============================================================================
static bool LoadSaveTGAToSurfaceTexture( const char *pszRelPath, int &ioTexId, int &outW, int &outH )
{
	CUtlBuffer tgaBuf;
	if ( !g_pFullFileSystem->ReadFile( pszRelPath, "MOD", tgaBuf ) || tgaBuf.TellMaxPut() < 18 )
		return false;

	const uint8 *pBytes = (const uint8 *)tgaBuf.Base();
	const int totalLen = tgaBuf.TellMaxPut();

	const uint8 idLen = pBytes[0];
	const uint8 colorMapType = pBytes[1];
	const uint8 imageType = pBytes[2];
	const int width = (int)pBytes[12] | ( (int)pBytes[13] << 8 );
	const int height = (int)pBytes[14] | ( (int)pBytes[15] << 8 );
	const uint8 bpp = pBytes[16];
	const uint8 desc = pBytes[17];

	if ( colorMapType != 0 || imageType != 2 || width <= 0 || height <= 0 || width > 4096 || height > 4096 )
		return false;
	if ( bpp != 24 && bpp != 32 )
		return false;

	const int bytesPerPixel = bpp / 8;
	const int dataOffset = 18 + (int)idLen;
	const int neededBytes = width * height * bytesPerPixel;
	if ( dataOffset + neededBytes > totalLen )
		return false;

	CUtlVector<uint8> rgba;
	rgba.SetCount( width * height * 4 );

	const bool bTopOrigin = ( desc & 0x20 ) != 0;
	const uint8 *pSrcBase = pBytes + dataOffset;

	for ( int y = 0; y < height; ++y )
	{
		const int srcRow = bTopOrigin ? y : ( height - 1 - y );
		const uint8 *pSrc = pSrcBase + srcRow * width * bytesPerPixel;
		uint8 *pDst = rgba.Base() + y * width * 4;
		for ( int x = 0; x < width; ++x )
		{
			pDst[0] = pSrc[2]; // R
			pDst[1] = pSrc[1]; // G
			pDst[2] = pSrc[0]; // B
			pDst[3] = ( bytesPerPixel == 4 ) ? pSrc[3] : 255;
			pSrc += bytesPerPixel;
			pDst += 4;
		}
	}

	if ( ioTexId == -1 )
		ioTexId = surface()->CreateNewTextureID( true );

	// vguimatsurface / D3D9 allocates power-of-two procedural textures (e.g. 512x512 for 512x288)
	// and leaves unpopulated rows filled with the purple-black checkerboard while DrawTexturedRect
	// samples V across 0..1 of the underlying POT texture. Resample into exact POT 512x256 RGBA so
	// 100% of UV=[0..1, 0..1] is valid image data on both existing 512x288 TGAs and future saves.
	static const int kPotW = 512;
	static const int kPotH = 256;
	if ( width == kPotW && height == kPotH )
	{
		surface()->DrawSetTextureRGBA( ioTexId, rgba.Base(), kPotW, kPotH, true, true );
	}
	else
	{
		CUtlVector<uint8> rgbaPot;
		rgbaPot.SetCount( kPotW * kPotH * 4 );

		for ( int dstY = 0; dstY < kPotH; ++dstY )
		{
			const float v = ( height > 1 ) ? ( ( ( dstY + 0.5f ) * (float)height / (float)kPotH ) - 0.5f ) : 0.0f;
			const float vClamped = clamp( v, 0.0f, (float)( height - 1 ) );
			const int y0 = (int)vClamped;
			const int y1 = Min( y0 + 1, height - 1 );
			const float fy = vClamped - (float)y0;

			const uint8 *pRow0 = rgba.Base() + y0 * width * 4;
			const uint8 *pRow1 = rgba.Base() + y1 * width * 4;
			uint8 *pDst = rgbaPot.Base() + dstY * kPotW * 4;

			for ( int dstX = 0; dstX < kPotW; ++dstX )
			{
				const float u = ( width > 1 ) ? ( ( ( dstX + 0.5f ) * (float)width / (float)kPotW ) - 0.5f ) : 0.0f;
				const float uClamped = clamp( u, 0.0f, (float)( width - 1 ) );
				const int x0 = (int)uClamped;
				const int x1 = Min( x0 + 1, width - 1 );
				const float fx = uClamped - (float)x0;

				const uint8 *p00 = pRow0 + x0 * 4;
				const uint8 *p10 = pRow0 + x1 * 4;
				const uint8 *p01 = pRow1 + x0 * 4;
				const uint8 *p11 = pRow1 + x1 * 4;

				for ( int c = 0; c < 4; ++c )
				{
					const float top = p00[c] + ( p10[c] - p00[c] ) * fx;
					const float bot = p01[c] + ( p11[c] - p01[c] ) * fx;
					const int val = (int)( top + ( bot - top ) * fy + 0.5f );
					pDst[c] = (uint8)clamp( val, 0, 255 );
				}
				pDst += 4;
			}
		}

		surface()->DrawSetTextureRGBA( ioTexId, rgbaPot.Base(), kPotW, kPotH, true, true );
	}

	outW = width;
	outH = height;
	return true;
}

//=============================================================================
// 6. CRPMMainMenuSaveLoadView Implementation (PAGE_LOAD & PAGE_SAVE)
//=============================================================================
static const int kVisibleSaveRows = 8;

static void DrawMenuUTF8( HFont font, int x, int y, Color c, const char *utf8, int maxWidth = 0 )
{
	if ( !utf8 || !utf8[0] )
		return;
	wchar_t wsz[256];
	V_UTF8ToUnicode( utf8, wsz, sizeof( wsz ) );
	int len = (int)wcslen( wsz );
	if ( maxWidth > 0 )
	{
		int tw = 0, th = 0;
		surface()->GetTextSize( font, wsz, tw, th );
		while ( len > 3 && tw > maxWidth )
		{
			wsz[--len] = L'\0';
			wsz[len - 1] = L'.';
			wsz[len - 2] = L'.';
			surface()->GetTextSize( font, wsz, tw, th );
		}
	}
	surface()->DrawSetTextFont( font );
	surface()->DrawSetTextColor( c );
	surface()->DrawSetTextPos( x, y );
	surface()->DrawPrintText( wsz, len );
}

static int MeasureMenuUTF8( HFont font, const char *utf8 )
{
	if ( !utf8 || !utf8[0] )
		return 0;
	wchar_t wsz[256];
	V_UTF8ToUnicode( utf8, wsz, sizeof( wsz ) );
	int tw = 0, th = 0;
	surface()->GetTextSize( font, wsz, tw, th );
	return tw;
}

CRPMMainMenuSaveLoadView::CRPMMainMenuSaveLoadView()
	: m_eMode( MODE_LOAD ),
	  m_flOpenTime( 0.0f ),
	  m_iSelected( 0 ),
	  m_iHoverRow( -1 ),
	  m_iHoverBtn( BTN_NONE ),
	  m_iScrollOffset( 0 ),
	  m_bConfirmDelete( false ),
	  m_iPreviewTexId( -1 ),
	  m_bPreviewValid( false ),
	  m_iPreviewW( HL2RPM_THUMB_WIDTH ),
	  m_iPreviewH( HL2RPM_THUMB_HEIGHT ),
	  m_flKeyRepeat( 0.0f )
{
	memset( m_bKeyDown, 0, sizeof( m_bKeyDown ) );
}

CRPMMainMenuSaveLoadView::~CRPMMainMenuSaveLoadView()
{
}

void CRPMMainMenuSaveLoadView::Open( Mode_t mode, float flNow )
{
	m_eMode = mode;
	m_flOpenTime = flNow;
	m_iHoverRow = -1;
	m_iHoverBtn = BTN_NONE;
	m_iScrollOffset = 0;
	m_bConfirmDelete = false;
	m_LoadedThumbSlot.Clear();
	RefreshSlots();
	SelectIndex( 0 );
}

void CRPMMainMenuSaveLoadView::RefreshSlots()
{
	m_Slots.RemoveAll();

	if ( m_eMode == MODE_SAVE )
	{
		SaveSlotEntry_t newEntry;
		newEntry.bIsNewSlotRow = true;
		newEntry.slotName = "";
		memset( &newEntry.header, 0, sizeof( newEntry.header ) );
		m_Slots.AddToTail( newEntry );
	}

	CUtlVector<SaveSlotEntry_t> diskSlots;
	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
	for ( const char *pszFile = g_pFullFileSystem->FindFirstEx( "SAVE/*.rpmsav", "MOD", &hFind );
		  pszFile != NULL;
		  pszFile = g_pFullFileSystem->FindNext( hFind ) )
	{
		if ( !Q_stricmp( pszFile, "autosavedangerous.rpmsav" ) )
			continue;

		CFmtStr relPath( "SAVE/%s", pszFile );
		FileHandle_t fh = g_pFullFileSystem->Open( relPath.Access(), "rb", "MOD" );
		if ( fh != FILESYSTEM_INVALID_HANDLE )
		{
			RPMSaveFileHeader_t hdr;
			if ( g_pFullFileSystem->Read( &hdr, sizeof( hdr ), fh ) == (int)sizeof( hdr ) &&
				 memcmp( hdr.magic, HL2RPM_SAVE_MAGIC_STR, 8 ) == 0 &&
				 !( hdr.flags & RPMSAVE_FLAG_DANGEROUS ) )
			{
				char szBase[128];
				Q_StripExtension( pszFile, szBase, sizeof( szBase ) );
				SaveSlotEntry_t &se = diskSlots[diskSlots.AddToTail()];
				se.bIsNewSlotRow = false;
				se.slotName = szBase;
				se.header = hdr;
			}
			g_pFullFileSystem->Close( fh );
		}
	}
	if ( hFind != FILESYSTEM_INVALID_FIND_HANDLE )
		g_pFullFileSystem->FindClose( hFind );

	// Sort newest-first by saveTimestampUTC
	for ( int i = 0; i < diskSlots.Count(); ++i )
	{
		for ( int j = i + 1; j < diskSlots.Count(); ++j )
		{
			if ( diskSlots[j].header.saveTimestampUTC > diskSlots[i].header.saveTimestampUTC )
			{
				SaveSlotEntry_t tmp = diskSlots[i];
				diskSlots[i] = diskSlots[j];
				diskSlots[j] = tmp;
			}
		}
	}

	for ( int i = 0; i < diskSlots.Count(); ++i )
		m_Slots.AddToTail( diskSlots[i] );

	if ( m_iSelected >= m_Slots.Count() )
		m_iSelected = Max( 0, m_Slots.Count() - 1 );

	m_LoadedThumbSlot.Clear();
	LoadPreviewThumbnailForSelection();
}

void CRPMMainMenuSaveLoadView::SelectIndex( int idx )
{
	if ( m_Slots.Count() <= 0 )
	{
		m_iSelected = -1;
		m_bPreviewValid = false;
		return;
	}

	m_iSelected = clamp( idx, 0, m_Slots.Count() - 1 );
	m_bConfirmDelete = false;

	if ( m_iSelected < m_iScrollOffset )
		m_iScrollOffset = m_iSelected;
	else if ( m_iSelected >= m_iScrollOffset + kVisibleSaveRows )
		m_iScrollOffset = m_iSelected - kVisibleSaveRows + 1;

	LoadPreviewThumbnailForSelection();
}

void CRPMMainMenuSaveLoadView::LoadPreviewThumbnailForSelection()
{
	if ( m_iSelected < 0 || m_iSelected >= m_Slots.Count() )
	{
		m_bPreviewValid = false;
		return;
	}

	const SaveSlotEntry_t &sel = m_Slots[m_iSelected];
	if ( sel.bIsNewSlotRow )
	{
		if ( s_bPauseThumbValid && LoadSaveTGAToSurfaceTexture( HL2RPM_PAUSE_THUMB_REL, m_iPreviewTexId, m_iPreviewW, m_iPreviewH ) )
		{
			m_bPreviewValid = true;
			m_LoadedThumbSlot = "__pause__";
		}
		else
		{
			m_bPreviewValid = false;
		}
		return;
	}

	if ( m_LoadedThumbSlot == sel.slotName && m_bPreviewValid )
		return;

	CFmtStr tgaRel( "SAVE/%s.tga", sel.slotName.Get() );
	m_bPreviewValid = LoadSaveTGAToSurfaceTexture( tgaRel.Access(), m_iPreviewTexId, m_iPreviewW, m_iPreviewH );
	m_LoadedThumbSlot = sel.slotName;
}

void CRPMMainMenuSaveLoadView::ExecutePrimaryAction( bool &bOutWantsBack )
{
	if ( m_iSelected < 0 || m_iSelected >= m_Slots.Count() )
		return;

	const SaveSlotEntry_t &sel = m_Slots[m_iSelected];
	surface()->PlaySound( "ui/buttonclickrelease.wav" );

	if ( m_eMode == MODE_LOAD )
	{
		if ( !sel.bIsNewSlotRow && !sel.slotName.IsEmpty() )
		{
			engine->ClientCmd_Unrestricted( CFmtStr( "progress_enable\nload %s\n", sel.slotName.Get() ).Access() );
			bOutWantsBack = true;
		}
	}
	else // MODE_SAVE
	{
		char szTargetSlot[128];
		if ( sel.bIsNewSlotRow )
		{
			time_t nowT = time( NULL );
			struct tm *lt = localtime( &nowT );
			if ( lt )
				strftime( szTargetSlot, sizeof( szTargetSlot ), "save_%Y%m%d_%H%M%S", lt );
			else
				Q_snprintf( szTargetSlot, sizeof( szTargetSlot ), "save_%d", RandomInt( 1000, 9999 ) );
		}
		else
		{
			Q_strncpy( szTargetSlot, sel.slotName.Get(), sizeof( szTargetSlot ) );
		}

		engine->ClientCmd_Unrestricted( CFmtStr( "save %s\ngamemenucommand ResumeGame\n", szTargetSlot ).Access() );
		bOutWantsBack = true;
	}
}

void CRPMMainMenuSaveLoadView::ExecuteDeleteAction()
{
	if ( m_iSelected < 0 || m_iSelected >= m_Slots.Count() )
		return;

	const SaveSlotEntry_t &sel = m_Slots[m_iSelected];
	if ( sel.bIsNewSlotRow || sel.slotName.IsEmpty() )
		return;

	if ( !m_bConfirmDelete )
	{
		m_bConfirmDelete = true;
		surface()->PlaySound( "ui/buttonrollover.wav" );
		return;
	}

	surface()->PlaySound( "ui/buttonclickrelease.wav" );
	CFmtStr savPath( "SAVE/%s.rpmsav", sel.slotName.Get() );
	CFmtStr tgaPath( "SAVE/%s.tga", sel.slotName.Get() );
	CFmtStr shlPath( "SAVE/%s%s", sel.slotName.Get(), HL2RPM_SHELLS_EXT );
	g_pFullFileSystem->RemoveFile( savPath.Access(), "MOD" );
	g_pFullFileSystem->RemoveFile( tgaPath.Access(), "MOD" );
	if ( g_pFullFileSystem->FileExists( shlPath.Access(), "MOD" ) )
		g_pFullFileSystem->RemoveFile( shlPath.Access(), "MOD" );
	m_bConfirmDelete = false;
	RefreshSlots();
	SelectIndex( m_iSelected );
}

const char *CRPMMainMenuSaveLoadView::GetFooterHint( bool bRussian ) const
{
	if ( m_bConfirmDelete )
	{
		return bRussian
			? "Нажмите «ПОДТВЕРДИТЬ» ещё раз, чтобы безвозвратно удалить выбранное сохранение."
			: "Click CONFIRM DELETE again to permanently remove the selected save.";
	}
	if ( m_eMode == MODE_SAVE )
	{
		return bRussian
			? "Enter / Двойной щелчок — сохранить игру  |  Del — удалить слот  |  ПКМ / Backspace — назад"
			: "Enter / Double-click — Save game  |  Del — Delete slot  |  RMB / Backspace — Back";
	}
	return bRussian
		? "Enter / Двойной щелчок — загрузить сохранение  |  Del — удалить слот  |  ПКМ / Backspace — назад"
		: "Enter / Double-click — Load save  |  Del — Delete slot  |  RMB / Backspace — Back";
}

void CRPMMainMenuSaveLoadView::ComputeLayout(
	int sw, int sh,
	int &listX, int &listY, int &listW, int &rowH,
	int &cardX, int &cardY, int &cardW, int &cardH ) const
{
	listX = (int)( sw * 0.062f );
	listY = (int)( sh * 0.325f );
	listW = (int)( sw * 0.385f );
	rowH  = (int)( sh * 0.056f );

	cardX = (int)( sw * 0.475f );
	cardY = listY;
	cardW = (int)( sw * 0.455f );
	cardH = kVisibleSaveRows * rowH;
}

int CRPMMainMenuSaveLoadView::HitTestRow( int x, int y, int sw, int sh ) const
{
	int listX, listY, listW, rowH, cardX, cardY, cardW, cardH;
	ComputeLayout( sw, sh, listX, listY, listW, rowH, cardX, cardY, cardW, cardH );

	if ( x < listX || x >= listX + listW || y < listY )
		return -1;

	const int relRow = ( y - listY ) / Max( 1, rowH );
	if ( relRow < 0 || relRow >= kVisibleSaveRows )
		return -1;

	const int idx = m_iScrollOffset + relRow;
	return ( idx >= 0 && idx < m_Slots.Count() ) ? idx : -1;
}

int CRPMMainMenuSaveLoadView::HitTestButton( int x, int y, int sw, int sh ) const
{
	int listX, listY, listW, rowH, cardX, cardY, cardW, cardH;
	ComputeLayout( sw, sh, listX, listY, listW, rowH, cardX, cardY, cardW, cardH );

	const int btnY = cardY + cardH + (int)( sh * 0.018f );
	const int btnH = (int)( sh * 0.046f );
	const int gap  = (int)( sw * 0.012f );

	if ( y >= btnY && y < btnY + btnH )
	{
		const int wPrimary = (int)( cardW * 0.42f );
		const int wDelete  = (int)( cardW * 0.34f );
		const int wBack    = cardW - wPrimary - wDelete - gap * 2;

		if ( x >= cardX && x < cardX + wPrimary )
			return BTN_PRIMARY;
		if ( x >= cardX + wPrimary + gap && x < cardX + wPrimary + gap + wDelete )
			return BTN_DELETE;
		if ( x >= cardX + wPrimary + wDelete + gap * 2 && x < cardX + wPrimary + wDelete + gap * 2 + wBack )
			return BTN_BACK;
	}
	return BTN_NONE;
}

void CRPMMainMenuSaveLoadView::OnCursorMoved( int x, int y, int sw, int sh )
{
	const int r = HitTestRow( x, y, sw, sh );
	const int b = HitTestButton( x, y, sw, sh );
	if ( ( r != m_iHoverRow && r >= 0 ) || ( b != m_iHoverBtn && b != BTN_NONE ) )
		surface()->PlaySound( "ui/buttonrollover.wav" );
	m_iHoverRow = r;
	m_iHoverBtn = b;
}

void CRPMMainMenuSaveLoadView::OnMouseWheeled( int delta )
{
	if ( m_Slots.Count() <= kVisibleSaveRows )
		return;
	const int maxOff = Max( 0, m_Slots.Count() - kVisibleSaveRows );
	m_iScrollOffset = clamp( m_iScrollOffset - delta, 0, maxOff );
}

void CRPMMainMenuSaveLoadView::OnMousePressed( MouseCode code, int x, int y, int sw, int sh, bool &bOutWantsBack )
{
	bOutWantsBack = false;
	if ( code == MOUSE_RIGHT )
	{
		surface()->PlaySound( "ui/buttonclickrelease.wav" );
		bOutWantsBack = true;
		return;
	}
	if ( code != MOUSE_LEFT )
		return;

	const int row = HitTestRow( x, y, sw, sh );
	if ( row >= 0 )
	{
		if ( row == m_iSelected )
		{
			ExecutePrimaryAction( bOutWantsBack );
		}
		else
		{
			surface()->PlaySound( "ui/buttonclickrelease.wav" );
			SelectIndex( row );
		}
		return;
	}

	const int btn = HitTestButton( x, y, sw, sh );
	if ( btn == BTN_PRIMARY )
	{
		ExecutePrimaryAction( bOutWantsBack );
	}
	else if ( btn == BTN_DELETE )
	{
		ExecuteDeleteAction();
	}
	else if ( btn == BTN_BACK )
	{
		surface()->PlaySound( "ui/buttonclickrelease.wav" );
		bOutWantsBack = true;
	}
}

void CRPMMainMenuSaveLoadView::UpdateKeys( float flNow, bool &bOutWantsBack )
{
	bOutWantsBack = false;
	static const ButtonCode_t s_Keys[6] = { KEY_UP, KEY_DOWN, KEY_ENTER, KEY_PAD_ENTER, KEY_BACKSPACE, KEY_DELETE };
	bool down[6];
	for ( int i = 0; i < 6; ++i )
		down[i] = inputsystem->IsButtonDown( s_Keys[i] );

	if ( m_Slots.Count() > 0 )
	{
		int dir = 0;
		if ( down[0] && !m_bKeyDown[0] ) { dir = -1; m_flKeyRepeat = flNow + 0.35f; }
		else if ( down[1] && !m_bKeyDown[1] ) { dir = 1; m_flKeyRepeat = flNow + 0.35f; }
		else if ( ( down[0] || down[1] ) && flNow > m_flKeyRepeat ) { dir = down[0] ? -1 : 1; m_flKeyRepeat = flNow + 0.09f; }

		if ( dir != 0 )
		{
			SelectIndex( ( m_iSelected + dir + m_Slots.Count() ) % m_Slots.Count() );
			surface()->PlaySound( "ui/buttonrollover.wav" );
		}

		if ( ( down[2] && !m_bKeyDown[2] ) || ( down[3] && !m_bKeyDown[3] ) )
			ExecutePrimaryAction( bOutWantsBack );
		else if ( down[5] && !m_bKeyDown[5] )
			ExecuteDeleteAction();
	}

	if ( down[4] && !m_bKeyDown[4] )
	{
		surface()->PlaySound( "ui/buttonclickrelease.wav" );
		bOutWantsBack = true;
	}

	memcpy( m_bKeyDown, down, sizeof( m_bKeyDown ) );
}

void CRPMMainMenuSaveLoadView::Paint(
	int sw, int sh,
	float flNow,
	float flPageAlpha,
	HFont hFontHeader,
	HFont hFontItem,
	HFont hFontSmall )
{
	const bool bRu = IsClientRussian();
	const float a = clamp( flPageAlpha, 0.0f, 1.0f );
	if ( a <= 0.01f )
		return;

	int listX, listY, listW, rowH, cardX, cardY, cardW, cardH;
	ComputeLayout( sw, sh, listX, listY, listW, rowH, cardX, cardY, cardW, cardH );

	// Section header
	const char *pszTitle = ( m_eMode == MODE_SAVE )
		? ( bRu ? "СОХРАНИТЬ ИГРУ" : "SAVE GAME" )
		: ( bRu ? "ЗАГРУЗИТЬ ИГРУ" : "LOAD GAME" );
	DrawMenuUTF8( hFontHeader, listX + (int)( sw * 0.008f ), listY - (int)( sh * 0.048f ), Color( 226, 132, 66, (int)( 235 * a ) ), pszTitle );

	// Left Slot List Backing
	surface()->DrawSetColor( 8, 10, 12, (int)( 158 * a ) );
	surface()->DrawFilledRect( listX, listY, listX + listW, listY + cardH );
	surface()->DrawSetColor( 255, 255, 255, (int)( 28 * a ) );
	surface()->DrawOutlinedRect( listX, listY, listX + listW, listY + cardH );

	const int accentW = Max( 3, (int)( sh * 0.0032f ) );
	const int itemTall = surface()->GetFontTall( hFontSmall );

	if ( m_Slots.Count() == 0 )
	{
		const char *pszEmpty = bRu ? "Нет сохранённых игр" : "No saved games found";
		DrawMenuUTF8( hFontItem, listX + (int)( sw * 0.018f ), listY + (int)( sh * 0.03f ), Color( 165, 170, 168, (int)( 200 * a ) ), pszEmpty );
	}
	else
	{
		const int endIdx = Min( m_Slots.Count(), m_iScrollOffset + kVisibleSaveRows );
		for ( int idx = m_iScrollOffset; idx < endIdx; ++idx )
		{
			const int row = idx - m_iScrollOffset;
			const int ry = listY + row * rowH;
			const SaveSlotEntry_t &se = m_Slots[idx];
			const bool bSel = ( idx == m_iSelected );
			const bool bHov = ( idx == m_iHoverRow );

			if ( bSel || bHov )
			{
				const int fillAlpha = bSel ? 72 : 36;
				surface()->DrawSetColor( 210, 214, 218, 255 );
				surface()->DrawFilledRectFade( listX, ry, listX + listW, ry + rowH - 1, (unsigned)( fillAlpha * a ), (unsigned)( 8 * a ), true );
				surface()->DrawSetColor( 226, 120, 52, (int)( ( bSel ? 245 : 155 ) * a ) );
				surface()->DrawFilledRect( listX, ry, listX + accentW, ry + rowH - 1 );
			}

			// Row bottom hairline
			surface()->DrawSetColor( 255, 255, 255, (int)( 16 * a ) );
			surface()->DrawFilledRect( listX + accentW, ry + rowH - 1, listX + listW - 4, ry + rowH );

			const int textX = listX + accentW + (int)( sw * 0.010f );
			const int textY = ry + ( rowH - itemTall ) / 2;

			if ( se.bIsNewSlotRow )
			{
				const char *pszNew = bRu ? "+  НОВОЕ СОХРАНЕНИЕ" : "+  NEW SAVE SLOT";
				DrawMenuUTF8( hFontSmall, textX, textY, Color( 236, 152, 78, (int)( 250 * a ) ), pszNew );
			}
			else
			{
				char szWhen[48] = "";
				time_t tt = (time_t)se.header.saveTimestampUTC;
				if ( struct tm *lt = localtime( &tt ) )
					strftime( szWhen, sizeof( szWhen ), "%d.%m  %H:%M", lt );

				const int whenW = MeasureMenuUTF8( hFontSmall, szWhen );
				DrawMenuUTF8( hFontSmall, listX + listW - whenW - (int)( sw * 0.012f ), textY, Color( 155, 162, 158, (int)( 215 * a ) ), szWhen );

				char szRowLabel[160];
				const char *pszTitleText = se.header.saveTitle[0] ? se.header.saveTitle : se.slotName.Get();
				if ( se.header.flags & RPMSAVE_FLAG_QUICKSAVE )
					Q_snprintf( szRowLabel, sizeof( szRowLabel ), "[%s] %s", bRu ? "БЫСТР" : "QUICK", se.header.locationName[0] ? se.header.locationName : pszTitleText );
				else if ( se.header.flags & RPMSAVE_FLAG_AUTOSAVE )
					Q_snprintf( szRowLabel, sizeof( szRowLabel ), "[%s] %s", bRu ? "АВТО" : "AUTO", se.header.locationName[0] ? se.header.locationName : pszTitleText );
				else
					Q_strncpy( szRowLabel, pszTitleText, sizeof( szRowLabel ) );

				const int maxTitleW = listW - whenW - (int)( sw * 0.036f );
				DrawMenuUTF8( hFontSmall, textX, textY, bSel ? Color( 245, 246, 240, (int)( 255 * a ) ) : Color( 208, 212, 206, (int)( 235 * a ) ), szRowLabel, maxTitleW );
			}
		}

		// Scrollbar thumb when > 8 slots
		if ( m_Slots.Count() > kVisibleSaveRows )
		{
			const int sbW = Max( 3, (int)( sw * 0.0025f ) );
			const int sbX = listX + listW - sbW - 2;
			const int thumbH = Max( 20, ( cardH * kVisibleSaveRows ) / m_Slots.Count() );
			const int thumbY = listY + ( ( cardH - thumbH ) * m_iScrollOffset ) / Max( 1, m_Slots.Count() - kVisibleSaveRows );
			surface()->DrawSetColor( 226, 120, 52, (int)( 190 * a ) );
			surface()->DrawFilledRect( sbX, thumbY, sbX + sbW, thumbY + thumbH );
		}
	}

	// Right Preview & Metadata Card
	surface()->DrawSetColor( 8, 10, 12, (int)( 172 * a ) );
	surface()->DrawFilledRect( cardX, cardY, cardX + cardW, cardY + cardH );
	surface()->DrawSetColor( 255, 255, 255, (int)( 30 * a ) );
	surface()->DrawOutlinedRect( cardX, cardY, cardX + cardW, cardY + cardH );

	// Preview 16:9 image frame
	const int pad = (int)( sw * 0.012f );
	const int imgW = cardW - pad * 2;
	const int imgH = Min( ( imgW * 9 ) / 16, (int)( cardH * 0.58f ) );
	const int imgX = cardX + pad;
	const int imgY = cardY + pad;

	if ( m_bPreviewValid && m_iPreviewTexId != -1 )
	{
		surface()->DrawSetColor( 255, 255, 255, (int)( 255 * a ) );
		surface()->DrawSetTexture( m_iPreviewTexId );
		surface()->DrawTexturedRect( imgX, imgY, imgX + imgW, imgY + imgH );
	}
	else
	{
		surface()->DrawSetColor( 16, 20, 24, (int)( 220 * a ) );
		surface()->DrawFilledRect( imgX, imgY, imgX + imgW, imgY + imgH );
		const char *pszNoImg = bRu ? "ПРЕДПРОСМОТР НЕДОСТУПЕН" : "NO PREVIEW AVAILABLE";
		const int nw = MeasureMenuUTF8( hFontSmall, pszNoImg );
		DrawMenuUTF8( hFontSmall, imgX + ( imgW - nw ) / 2, imgY + ( imgH - itemTall ) / 2, Color( 120, 126, 124, (int)( 180 * a ) ), pszNoImg );
	}

	// Subtle corner brackets around thumbnail
	const int br = Max( 8, (int)( sh * 0.012f ) );
	surface()->DrawSetColor( 226, 120, 52, (int)( 185 * a ) );
	surface()->DrawFilledRect( imgX, imgY, imgX + br, imgY + 2 );
	surface()->DrawFilledRect( imgX, imgY, imgX + 2, imgY + br );
	surface()->DrawFilledRect( imgX + imgW - br, imgY, imgX + imgW, imgY + 2 );
	surface()->DrawFilledRect( imgX + imgW - 2, imgY, imgX + imgW, imgY + br );
	surface()->DrawFilledRect( imgX, imgY + imgH - 2, imgX + br, imgY + imgH );
	surface()->DrawFilledRect( imgX, imgY + imgH - br, imgX + 2, imgY + imgH );
	surface()->DrawFilledRect( imgX + imgW - br, imgY + imgH - 2, imgX + imgW, imgY + imgH );
	surface()->DrawFilledRect( imgX + imgW - 2, imgY + imgH - br, imgX + imgW, imgY + imgH );

	// Metadata lines under thumbnail
	int metaY = imgY + imgH + (int)( sh * 0.016f );
	const int metaStep = itemTall + (int)( sh * 0.006f );

	if ( m_iSelected >= 0 && m_iSelected < m_Slots.Count() )
	{
		const SaveSlotEntry_t &sel = m_Slots[m_iSelected];
		if ( sel.bIsNewSlotRow )
		{
			DrawMenuUTF8( hFontItem, imgX, metaY, Color( 238, 240, 234, (int)( 250 * a ) ),
				bRu ? "Создать новый файл сохранения" : "Create a new save file", imgW );
			metaY += surface()->GetFontTall( hFontItem ) + (int)( sh * 0.010f );
			DrawMenuUTF8( hFontSmall, imgX, metaY, Color( 175, 182, 178, (int)( 225 * a ) ),
				bRu ? "Сохраняет текущую карту, все посещённые локации, квесты и инвентарь."
					: "Saves current map, all visited locations, quests, and inventory.", imgW );
		}
		else
		{
			const RPMSaveFileHeader_t &h = sel.header;
			const char *pszLoc = h.locationName[0] ? h.locationName : h.mapName;
			DrawMenuUTF8( hFontItem, imgX, metaY, Color( 242, 244, 238, (int)( 252 * a ) ), pszLoc, imgW );
			metaY += surface()->GetFontTall( hFontItem ) + (int)( sh * 0.008f );

			const int worldH = (int)h.worldHours;
			const int worldM = clamp( (int)( ( h.worldHours - worldH ) * 60.0f ), 0, 59 );
			const int playMin = (int)( h.totalPlaytimeSec / 60.0f );
			char szStats[192];
			if ( bRu )
			{
				Q_snprintf( szStats, sizeof( szStats ), "%s  •  Ур. %d  •  ОЗ %d/%d  •  День %d, %02d:%02d  •  В игре %dч %02dм",
					h.playerName[0] ? h.playerName : "Гражданин",
					h.playerLevel, h.playerHealth, h.playerMaxHealth,
					h.worldDay, worldH, worldM, playMin / 60, playMin % 60 );
			}
			else
			{
				Q_snprintf( szStats, sizeof( szStats ), "%s  •  Lv. %d  •  HP %d/%d  •  Day %d, %02d:%02d  •  Playtime %dh %02dm",
					h.playerName[0] ? h.playerName : "Citizen",
					h.playerLevel, h.playerHealth, h.playerMaxHealth,
					h.worldDay, worldH, worldM, playMin / 60, playMin % 60 );
			}
			DrawMenuUTF8( hFontSmall, imgX, metaY, Color( 226, 148, 86, (int)( 240 * a ) ), szStats, imgW );
			metaY += metaStep;

			if ( h.activeQuest[0] )
			{
				char szQuest[160];
				Q_snprintf( szQuest, sizeof( szQuest ), "%s %s", bRu ? "Задание:" : "Quest:", h.activeQuest );
				DrawMenuUTF8( hFontSmall, imgX, metaY, Color( 192, 198, 194, (int)( 230 * a ) ), szQuest, imgW );
				metaY += metaStep;
			}

			char szMapSlot[160];
			Q_snprintf( szMapSlot, sizeof( szMapSlot ), "%s: %s   |   %s: %s.rpmsav",
				bRu ? "Карта" : "Map", h.mapName, bRu ? "Файл" : "Slot", sel.slotName.Get() );
			DrawMenuUTF8( hFontSmall, imgX, metaY, Color( 142, 148, 146, (int)( 205 * a ) ), szMapSlot, imgW );
		}
	}

	// Action Buttons Row below Preview Card
	const int btnY = cardY + cardH + (int)( sh * 0.018f );
	const int btnH = (int)( sh * 0.046f );
	const int gap  = (int)( sw * 0.012f );
	const int wPrimary = (int)( cardW * 0.42f );
	const int wDelete  = (int)( cardW * 0.34f );
	const int wBack    = cardW - wPrimary - wDelete - gap * 2;

	const bool bHasSel = ( m_iSelected >= 0 && m_iSelected < m_Slots.Count() );
	const bool bCanDelete = bHasSel && !m_Slots[m_iSelected].bIsNewSlotRow;

	const char *pszPrimary = ( m_eMode == MODE_SAVE )
		? ( bRu ? "СОХРАНИТЬ" : "SAVE" )
		: ( bRu ? "ЗАГРУЗИТЬ" : "LOAD" );
	const char *pszDelete = m_bConfirmDelete
		? ( bRu ? "ПОДТВЕРДИТЬ?" : "CONFIRM?" )
		: ( bRu ? "УДАЛИТЬ" : "DELETE" );
	const char *pszBack = bRu ? "НАЗАД" : "BACK";

	struct BtnDraw_t { int x, w, id; const char *label; bool enabled; bool warn; } btns[3] =
	{
		{ cardX, wPrimary, BTN_PRIMARY, pszPrimary, bHasSel, false },
		{ cardX + wPrimary + gap, wDelete, BTN_DELETE, pszDelete, bCanDelete, m_bConfirmDelete },
		{ cardX + wPrimary + wDelete + gap * 2, wBack, BTN_BACK, pszBack, true, false },
	};

	for ( int b = 0; b < 3; ++b )
	{
		const bool bHov = btns[b].enabled && ( m_iHoverBtn == btns[b].id );
		if ( btns[b].warn )
			surface()->DrawSetColor( bHov ? 185 : 145, 42, 36, (int)( 220 * a ) );
		else if ( bHov )
			surface()->DrawSetColor( 226, 120, 52, (int)( 215 * a ) );
		else
			surface()->DrawSetColor( 16, 20, 24, (int)( ( btns[b].enabled ? 195 : 95 ) * a ) );

		surface()->DrawFilledRect( btns[b].x, btnY, btns[b].x + btns[b].w, btnY + btnH );
		surface()->DrawSetColor( bHov ? 255 : 200, bHov ? 220 : 205, bHov ? 185 : 200, (int)( ( btns[b].enabled ? 75 : 25 ) * a ) );
		surface()->DrawOutlinedRect( btns[b].x, btnY, btns[b].x + btns[b].w, btnY + btnH );

		const int lw = MeasureMenuUTF8( hFontSmall, btns[b].label );
		Color tc = btns[b].enabled
			? ( bHov ? Color( 255, 255, 255, (int)( 255 * a ) ) : Color( 224, 228, 222, (int)( 240 * a ) ) )
			: Color( 110, 114, 112, (int)( 120 * a ) );
		DrawMenuUTF8( hFontSmall, btns[b].x + ( btns[b].w - lw ) / 2, btnY + ( btnH - itemTall ) / 2, tc, btns[b].label );
	}
}
