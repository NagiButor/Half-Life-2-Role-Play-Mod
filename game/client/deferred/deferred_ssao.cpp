//========= HL2RPM ============================================================//
//
// Purpose: Ambient occlusion for the deferred global light.
//
//  - SSAO: half resolution horizon-style occlusion from the G-buffer
//    (deferred_ssao_ps30), depth-aware separable blur (deferred_ssaoblur_ps30).
//  - Sky visibility: the top-down occlusion map of the weather (the rain map)
//    tells how much sky a point sees; under roofs and inside buildings the
//    sky light drops to a dim bounce level inside. Filter into two
//    256x256 world-space maps. Both are published together.
//
// Both only affect the sky / bounce light of the global light
// (lightingpass_global_ps30); lamps and the sun keep their own shadows.
//
//=============================================================================//

#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_ssao.h"
#include "weather/weather_render.h"

#include "materialsystem/itexture.h"
#include "view_shared.h"
#include "tier1/KeyValues.h"
#include "tier1/callqueue.h"

#include "tier0/memdbgon.h"

ConVar r_deferred_ssao( "r_deferred_ssao", "1", FCVAR_ARCHIVE,
	"Ambient occlusion: 0 off, 1 GTAO with bent normals and movable contacts, 2 movable contacts only", true, 0, true, 2 );
static ConVar r_deferred_ao_compact( "r_deferred_ao_compact", "1", FCVAR_NONE,
	"Reuse the bent normal channels for joint depth reconstruction when GTAO is disabled." );
static ConVar r_deferred_ssao_radius( "r_deferred_ssao_radius", "56", FCVAR_ARCHIVE, "GTAO world radius (units)" );
static ConVar r_deferred_ssao_intensity( "r_deferred_ssao_intensity", "1.15", FCVAR_ARCHIVE, "GTAO contrast power" );
static ConVar r_deferred_skyvis( "r_deferred_skyvis", "1", FCVAR_ARCHIVE, "Sky light dims under roofs and indoors (top-down occlusion map)" );
static ConVar r_deferred_skyvis_indoor( "r_deferred_skyvis_indoor", "0.35", FCVAR_ARCHIVE, "Part of the sky light left deep indoors (0..1)" );

#define SKYVIS_RES 256	// 32 units per texel at 8192 rainmap size (24 at 6144); exact 1/8 of RAINMAP_RES

static CTextureReference g_tex_SSAO;
static CTextureReference g_tex_SSAOBlur;
static ConVar r_deferred_skyvis_frames( "r_deferred_skyvis_frames", "4", FCVAR_ARCHIVE,
	"Frames per sky visibility refresh after moving, 1 runs synchronously", true, 1, true, 8 );
static ConVar r_deferred_skyvis_log( "r_deferred_skyvis_log", "0", 0,
	"Log the sky visibility refresh band and previous UVZ offset" );
static CTextureReference g_tex_SkyWork[2];
static bool s_SkyReady;
static int s_SkyRow = -1;
static Vector4D s_Published;
static Vector4D s_SkyOffset;

static void ResetSkyVisibility()
{
	s_SkyReady = false;
	s_SkyRow = -1;
	s_SkyOffset.Init();
}

static CTextureReference g_tex_SkyVis;
static CTextureReference g_tex_SkyVisWide;	// the same with a 512 unit disk (high covers)
static IMaterial *g_pMatSSAO = NULL;
static IMaterial *g_pMatSSAOBlurH = NULL;
static IMaterial *g_pMatSSAOBlurV = NULL;
static IMaterial *g_pMatSkyVis = NULL;
static IMaterial *g_pMatSkyVisWide = NULL;

void InitSSAORTs()
{
	ResetSkyVisibility();
	const unsigned int flags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;

	// HL2RPM: allocate SSAO buffers at exact half resolution (saves ~12 MB VRAM at 1080p
	// and avoids unused 3/4 quadrant bandwidth; flUVScale adapts dynamically below).
	// Release prior references first so RT_SIZE_LITERAL targets can shrink/grow on resolution changes.
	g_tex_SSAO.Shutdown();
	g_tex_SSAOBlur.Shutdown();
	g_tex_SSAO.Init( CreateFrameSizedRT( "_rt_hl2rpm_ssao", 2, IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_NONE, flags ) );
	g_tex_SSAOBlur.Init( CreateFrameSizedRT( "_rt_hl2rpm_ssao_blur", 2, IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_NONE, flags ) );

	// the sky visibility map: r open part around a point on its own top, g the same under a
	// cover, b the depth of the top (deferred_skyvis_ps30); bilinear
	g_tex_SkyVis.Init( materials->CreateNamedRenderTargetTextureEx2(
		"_rt_hl2rpm_skyvis",
		SKYVIS_RES, SKYVIS_RES,
		RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_RGBA16161616F,
		MATERIAL_RT_DEPTH_NONE,
		flags, 0 ) );
	g_tex_SkyVisWide.Init( materials->CreateNamedRenderTargetTextureEx2(
		"_rt_hl2rpm_skyvis_wide",
		SKYVIS_RES, SKYVIS_RES,
		RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_RGBA16161616F,
		MATERIAL_RT_DEPTH_NONE,
		flags, 0 ) );
	// Extra 1 MiB for two staging surfaces. Rain itself continues to
	// read the most recent depth map even during a long sky refresh.
	for ( int i = 0; i < 2; ++i )
	{
		g_tex_SkyWork[i].Init( materials->CreateNamedRenderTargetTextureEx2(
			i ? "_rt_hl2rpm_skyvis_build_wide" : "_rt_hl2rpm_skyvis_build",
			SKYVIS_RES, SKYVIS_RES, RT_SIZE_NO_CHANGE,
			IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, flags, 0 ) );
	}
}

static IMaterial *CreateSSAOMaterial( const char *pszName, const char *pszShader, int iDirection,
	const char *pszTextureVar = NULL, const char *pszTexture = NULL )
{
	KeyValues *pKV = new KeyValues( pszShader );
	if ( iDirection >= 0 )
		pKV->SetInt( "$direction", iDirection );
	if ( pszTextureVar && pszTexture )
		pKV->SetString( pszTextureVar, pszTexture );
	IMaterial *pMat = materials->CreateMaterial( pszName, pKV );
	if ( pMat )
		pMat->IncrementReferenceCount();
	return pMat;
}

static bool IsMaterialOk( IMaterial *pMat )
{
	return pMat && !pMat->IsErrorMaterial();
}

static bool EnsureSSAOMaterials()
{
	if ( !g_pMatSSAO )
	{
		KeyValues *pKV = new KeyValues( "DEFERRED_SSAO" );
		pKV->SetString( "$skyvismap", "_rt_hl2rpm_skyvis" );
		pKV->SetString( "$raindepth", "_rt_hl2rpm_rainmap_raw" );
		pKV->SetString( "$skyvismapwide", "_rt_hl2rpm_skyvis_wide" );
		g_pMatSSAO = materials->CreateMaterial( "__hl2rpm_ssao", pKV );
		if ( g_pMatSSAO )
			g_pMatSSAO->IncrementReferenceCount();
		g_pMatSSAOBlurH = CreateSSAOMaterial( "__hl2rpm_ssao_blur_h", "DEFERRED_SSAOBLUR", 0 );
		g_pMatSSAOBlurV = CreateSSAOMaterial( "__hl2rpm_ssao_blur_v", "DEFERRED_SSAOBLUR", 1 );
		g_pMatSkyVis = CreateSSAOMaterial( "__hl2rpm_skyvis", "DEFERRED_SKYVIS", -1, "$basetexture", "_rt_hl2rpm_rainmap_raw" );
		{
			KeyValues *pWide = new KeyValues( "DEFERRED_SKYVIS" );
			pWide->SetString( "$basetexture", "_rt_hl2rpm_rainmap_raw" );
			pWide->SetFloat( "$radius", 512.0f );
			g_pMatSkyVisWide = materials->CreateMaterial( "__hl2rpm_skyvis_wide", pWide );
			if ( g_pMatSkyVisWide )
				g_pMatSkyVisWide->IncrementReferenceCount();
		}
	}
	return IsMaterialOk( g_pMatSSAO ) && IsMaterialOk( g_pMatSSAOBlurH ) && IsMaterialOk( g_pMatSSAOBlurV );
}

ITexture *GetDefRT_SSAOBlur()
{
	return ( g_tex_SSAOBlur.IsValid() && !g_tex_SSAOBlur->IsError() ) ? (ITexture *)g_tex_SSAOBlur : NULL;
}

void ShutdownSSAO()
{
	DeferredGround_Shutdown();
	ResetSkyVisibility();
	if ( g_pMatSSAO ) { g_pMatSSAO->DecrementReferenceCount(); g_pMatSSAO = NULL; }
	if ( g_pMatSSAOBlurH ) { g_pMatSSAOBlurH->DecrementReferenceCount(); g_pMatSSAOBlurH = NULL; }
	if ( g_pMatSSAOBlurV ) { g_pMatSSAOBlurV->DecrementReferenceCount(); g_pMatSSAOBlurV = NULL; }
	if ( g_pMatSkyVis ) { g_pMatSkyVis->DecrementReferenceCount(); g_pMatSkyVis = NULL; }
	if ( g_pMatSkyVisWide ) { g_pMatSkyVisWide->DecrementReferenceCount(); g_pMatSkyVisWide = NULL; }
}

bool DeferredSSAO_RefreshPending()
{
	return s_SkyRow >= 0 || ( r_deferred_skyvis.GetBool() != s_SkyReady );
}

void DeferredSSAO_UpdateSkyVisibility( bool bRainMapUpdated )
{
	Vector4D projection;
	if ( !r_deferred_skyvis.GetBool() || !WeatherRender_RainProjection( projection )
		|| !g_tex_SkyVis.IsValid() || !g_tex_SkyVisWide.IsValid() || !EnsureSSAOMaterials()
		|| !IsMaterialOk( g_pMatSkyVis ) || !IsMaterialOk( g_pMatSkyVisWide ) )
	{
		ResetSkyVisibility();
		return;
	}

	// The top-down projection has a fixed orientation and depth range.
	// A recenter changes only translation. Preserve the previous lighting
	// in world space up to the point where both radii are ready to swap.
	if ( s_SkyReady )
	{
		s_SkyOffset = s_Published - projection;
		if ( fabsf( s_SkyOffset.x ) > 0.155f || fabsf( s_SkyOffset.y ) > 0.155f ||
			fabsf( s_SkyOffset.z ) > 0.08f || fabsf( s_SkyOffset.w ) > 0.1f )
			ResetSkyVisibility(); // teleport or changed scale
	}

	const int frames = r_deferred_skyvis_frames.GetInt();
	const bool stagger = s_SkyReady && frames > 1 && g_tex_SkyWork[0].IsValid() && g_tex_SkyWork[1].IsValid()
		&& !g_tex_SkyWork[0]->IsError() && !g_tex_SkyWork[1]->IsError();
	if ( bRainMapUpdated && stagger )
	{
		// Avoid the costly top-down scene draw and disk filtering in the
		// same frame. Supersede unfinished work if the raw map changes.
		s_SkyRow = 0;
		return;
	}
	const int r = SKYVIS_RES;
	const int first = stagger ? Max( s_SkyRow, 0 ) : 0;
	const int count = stagger ? Min( ( r + frames - 1 ) / frames, r - first ) : r;
	const bool finish = first + count >= r;
	CMatRenderContextPtr ctx( materials );
	for ( int i = 0; i < 2; ++i )
	{
		ITexture *dest = i ? (ITexture *)g_tex_SkyVisWide : (ITexture *)g_tex_SkyVis;
		ITexture *work = stagger ? (ITexture *)g_tex_SkyWork[i] : dest;
		// Keep the whole viewport for the shader's texel footprint, but
		// visit only the corresponding rows of the integration domain.
		ctx->PushRenderTargetAndViewport( work, 0, 0, r, r );
		ctx->DrawScreenSpaceRectangle( i ? g_pMatSkyVisWide : g_pMatSkyVis, 0, first, r, count,
			0, first, r - 1, first + count - 1, r, r );
		if ( stagger && finish )
		{
			Rect_t rect = { 0, 0, r, r };
			ctx->CopyRenderTargetToTextureEx( dest, 0, &rect, &rect );
		}
		ctx->PopRenderTargetAndViewport();
	}
	if ( r_deferred_skyvis_log.GetBool() )
		Msg( "[skyvis] frame=%d first=%d count=%d complete=%d offset=%.4f %.4f %.4f\n",
			gpGlobals->framecount, first, count, finish, s_SkyOffset.x, s_SkyOffset.y, s_SkyOffset.z );
	s_SkyRow = finish ? -1 : first + count;
	if ( finish )
	{
		s_SkyReady = true;
		s_Published = projection;
		s_SkyOffset.Init();
	}
}

bool DeferredSSAO_WantsSkyVisibility()
{
	return r_deferred_skyvis.GetBool();
}

int DeferredSSAO_GetSkyVisResolution()
{
	return SKYVIS_RES;
}

void DeferredSSAO_Render( const CViewSetup &view )
{
	ssaoData_t data;

	// one half resolution pass for both: r = SSAO, g = sky visibility (see deferred_ssao_ps30)
	const bool bSSAO = r_deferred_ssao.GetInt() == 1;
	const bool bAO = ( r_deferred_ssao.GetBool() || r_deferred_skyvis.GetBool() ) && g_tex_SSAO.IsValid() && g_tex_SSAOBlur.IsValid() && EnsureSSAOMaterials();
	const int texW = bAO ? Max( 1, g_tex_SSAO->GetActualWidth() ) : 1;
	const int texH = bAO ? Max( 1, g_tex_SSAO->GetActualHeight() ) : 1;
	const int w = bAO ? clamp( view.width / 2, 1, texW ) : Max( 1, view.width / 2 );
	const int h = bAO ? clamp( view.height / 2, 1, texH ) : Max( 1, view.height / 2 );
	const float flUVScale = bAO ? (float)w / (float)texW : 0.0f;

	data.bEnabled = bAO;
	data.vecSkyOffset = s_SkyOffset;
	data.vecApply.Init( s_SkyReady && r_deferred_skyvis.GetBool() ? 1.0f : 0.0f,
		clamp( r_deferred_skyvis_indoor.GetFloat(), 0.0f, 1.0f ),
		0.0f,
		flUVScale );

	if ( bAO )
	{
		const float flRadius = Max( 4.0f, r_deferred_ssao_radius.GetFloat() );
		// AO pixels per world unit at view depth 1 (view.fov is the horizontal field of view)
		const float flProjScale = ( w * 0.5f ) / tanf( DEG2RAD( clamp( view.fov, 10.0f, 170.0f ) ) * 0.5f );
		// (intensity 0: the pass only computes the sky visibility)
		data.vecParams0.Init( flRadius, bSSAO ? Max( 0.0f, r_deferred_ssao_intensity.GetFloat() ) : 0.0f, 0.08f, flProjScale );
		// (the noise is fixed on the screen: turned every frame without a temporal filter,
		// what the blur leaves of it boiled on every corner)
		data.vecParams1.Init( 1.0f / w, 1.0f / h, h * 0.15f, !bSSAO && r_deferred_ao_compact.GetBool() ? 1.0f : 0.0f );
		data.vecBlurH.Init( 1.0f / w, 0.0f, 0.04f, flUVScale );
		data.vecBlurV.Init( 0.0f, 1.0f / h, 0.04f, flUVScale );
	}

	QUEUE_FIRE( CommitSSAOData, data );

	ITexture *pAO = g_tex_SSAO;
	ITexture *pBlur = g_tex_SSAOBlur;
	QUEUE_FIRE( CommitTexture_SSAO, pAO, pBlur );

	if ( !bAO )
		return;

	CMatRenderContextPtr pRenderContext( materials );

	pRenderContext->PushRenderTargetAndViewport( g_tex_SSAO, 0, 0, w, h );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatSSAO, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
	if ( r_deferred_ssao.GetBool() )
		DeferredGround_Draw( pRenderContext );
	pRenderContext->PopRenderTargetAndViewport();

	// SkyVis is already pre-filtered in the smooth 256x256 bilinear map; only run the separable
	// bilateral blur when GTAO (r_deferred_ssao) actually computed per-pixel noisy occlusion.
	if ( bSSAO )
	{
		pRenderContext->PushRenderTargetAndViewport( g_tex_SSAOBlur, 0, 0, w, h );
		pRenderContext->DrawScreenSpaceRectangle( g_pMatSSAOBlurH, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
		pRenderContext->PopRenderTargetAndViewport();

		pRenderContext->PushRenderTargetAndViewport( g_tex_SSAO, 0, 0, w, h );
		pRenderContext->DrawScreenSpaceRectangle( g_pMatSSAOBlurV, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
		pRenderContext->PopRenderTargetAndViewport();
	}
}

// HL2RPM debug: what the raw rain map depth holds (a stall - only when asked)
CON_COMMAND_F( r_deferred_rainraw_dump, "Debug: min / max / mean of the raw rain map depth (R32F)", FCVAR_CHEAT )
{
	ITexture *pRaw = materials->FindTexture( ( args.ArgC() > 1 ) ? args[1] : "_rt_hl2rpm_rainmap_raw", TEXTURE_GROUP_RENDER_TARGET, false );
	if ( !pRaw || pRaw->IsError() || pRaw->GetImageFormat() != IMAGE_FORMAT_R32F )
	{
		Msg( "[rainraw] no texture\n" );
		return;
	}
	const int w = pRaw->GetActualWidth();
	const int h = pRaw->GetActualHeight();
	CUtlVector< float > buf;
	buf.SetCount( w * h );
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushRenderTargetAndViewport( pRaw, 0, 0, w, h );
	pRenderContext->ReadPixels( 0, 0, w, h, (unsigned char *)buf.Base(), IMAGE_FORMAT_R32F );
	pRenderContext->PopRenderTargetAndViewport();
	float flMin = FLT_MAX, flMax = -FLT_MAX;
	double flSum = 0.0;
	int nOne = 0;
	for ( int i = 0; i < w * h; i++ )
	{
		flMin = Min( flMin, buf[i] );
		flMax = Max( flMax, buf[i] );
		flSum += buf[i];
		nOne += ( buf[i] > 0.9999f ) ? 1 : 0;
	}
	Msg( "[rainraw] %dx%d: min %.5f max %.5f mean %.5f, %d%% at 1.0; center %.5f\n", w, h, flMin, flMax, flSum / ( w * h ),
		nOne * 100 / ( w * h ), buf[ ( h / 2 ) * w + w / 2 ] );
}

class CSSAOShutdownSystem : public CAutoGameSystem
{
public:
	CSSAOShutdownSystem() : CAutoGameSystem( "CSSAOShutdownSystem" ) {}
	virtual void Shutdown()
	{
		IMaterial **mats[] = { &g_pMatSSAO, &g_pMatSSAOBlurH, &g_pMatSSAOBlurV, &g_pMatSkyVis, &g_pMatSkyVisWide };
		for ( int i = 0; i < ARRAYSIZE( mats ); i++ )
		{
			if ( *mats[i] )
			{
				( *mats[i] )->DecrementReferenceCount();
				*mats[i] = NULL;
			}
		}
		g_tex_SSAO.Shutdown();
		g_tex_SSAOBlur.Shutdown();
		g_tex_SkyVis.Shutdown();
		g_tex_SkyVisWide.Shutdown();
	}
};
static CSSAOShutdownSystem s_SSAOShutdownSystem;
