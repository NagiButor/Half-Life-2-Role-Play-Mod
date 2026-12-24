//========= HL2RPM (Phase 4) ==================================================//
//
// Purpose: Quarter-Res Temporal Multi-Bounce Screen-Space Global Illumination (SSGI)
//          + Camera Sky Visibility (for indoor light shafts).
//
// Pipeline (runs in PerformLighting right after direct Sun + Point/Spot lamps):
//   Pass 0: Quarter-Res Cosine-Weighted Depth-Pyramid Raymarch -> _rt_hl2rpm_ssgi_raw
//   Pass 1: Quarter-Res Temporal Reprojection + adaptive lighting response -> _rt_hl2rpm_ssgi_hist[cur]
//   Copy:   Save Quarter-Res Mip 2 Depth -> _rt_hl2rpm_ssgi_depth_prev (for next frame)
//   Pass 2: Quarter-Res Edge-Avoiding A-Trous Wavelet Denoise (stride 1) -> _rt_hl2rpm_ssgi_raw
//   Pass 3: Quarter-Res Edge-Avoiding A-Trous Wavelet Denoise (stride 2) -> _rt_hl2rpm_ssgi_denoised
//   Pass 4: Full-Res Depth/Normal Bilateral Upsample & PBR Apply (ONE, ONE onto _rt_hl2rpm_scene)
//
//=============================================================================//

#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_gi.h"
#include "deferred/deferred_rt.h"
#include "deferred/deferred_gpuprof.h"
#include "weather/c_weather_system.h"

#include "materialsystem/itexture.h"
#include "tier1/KeyValues.h"
#include "tier1/callqueue.h"
#include "engine/IEngineTrace.h"
#include "view_shared.h"
#include "viewrender.h"

#include "tier0/memdbgon.h"

// Real Phase 4 SSGI ConVars
static ConVar r_deferred_gi( "r_deferred_gi", "1", FCVAR_ARCHIVE,
	"Real-time GPU Screen-Space Global Illumination (Temporal Multi-Bounce SSGI)" );
static ConVar r_deferred_gi_quality( "r_deferred_gi_quality", "2", FCVAR_ARCHIVE,
	"SSGI quality: 0 = Off, 1 = Low (1x6), 2 = Medium (2x7), 3 = High (2x8) with a 32-frame sample pattern", true, 0, true, 3 );
static ConVar r_deferred_ssgi_rays( "r_deferred_ssgi_rays", "0", FCVAR_ARCHIVE,
	"SSGI rays per quarter-res pixel override (0 = use r_deferred_gi_quality preset, 1..6 = explicit override)", true, 0, true, 6 );
static ConVar r_deferred_ssgi_steps( "r_deferred_ssgi_steps", "0", FCVAR_ARCHIVE,
	"SSGI steps per ray override (0 = use r_deferred_gi_quality preset, 4..14 = explicit override)", true, 0, true, 14 );
static ConVar r_deferred_gi_intensity( "r_deferred_gi_intensity", "1.45", FCVAR_ARCHIVE,
	"SSGI diffuse bounce intensity multiplier", true, 0.0f, true, 4.0f );
static ConVar r_deferred_gi_multibounce( "r_deferred_gi_multibounce", "0.60", FCVAR_ARCHIVE,
	"Multi-bounce feedback strength (feeds previous frame denoised GI back into bounce rays)", true, 0.0f, true, 0.85f );
static ConVar r_deferred_gi_sky_open( "r_deferred_gi_sky_open", "1.10", FCVAR_ARCHIVE,
	"Indoor skylight fill when SSGI rays exit through open windows/skylights", true, 0.0f, true, 3.0f );
static ConVar r_deferred_gi_ray_length( "r_deferred_gi_ray_length", "1.0", FCVAR_ARCHIVE,
	"SSGI maximum world trace distance scale (1.0 = 420 units)", true, 0.25f, true, 2.5f );
static ConVar r_deferred_gi_temporal_alpha( "r_deferred_gi_temporal_alpha", "0.045", 0,
	"Minimum temporal blend weight for SSGI convergence (lower = smoother, higher = faster response)", true, 0.03f, true, 0.5f );
static ConVar r_deferred_gi_debug( "r_deferred_gi_debug", "0", FCVAR_CHEAT,
	"SSGI debug mode (0 = off)" );

// Hidden compatibility stubs so legacy config.cfg files never print "Unknown command"
static ConVar r_deferred_gi_sky_desat_stub( "r_deferred_gi_sky_desat", "0.25", FCVAR_HIDDEN, "Legacy GI stub" );
static ConVar r_deferred_gi_ao_stub( "r_deferred_gi_ao", "0.75", FCVAR_HIDDEN, "Legacy GI stub" );
static ConVar r_deferred_gi_fadeout_stub( "r_deferred_gi_fadeout", "100.0", FCVAR_HIDDEN, "Legacy GI stub" );
static ConVar r_deferred_gi_budget_ms_stub( "r_deferred_gi_budget_ms", "1.0", FCVAR_HIDDEN, "Legacy GI stub" );
static ConVar r_deferred_gi_bounce_stub( "r_deferred_gi_bounce", "1.0", FCVAR_HIDDEN, "Legacy GI stub" );
static ConVar r_deferred_gi_min_stub( "r_deferred_gi_min", "0.07", FCVAR_HIDDEN, "Legacy GI stub" );
static ConVar r_deferred_gi_sky_gamma_stub( "r_deferred_gi_sky_gamma", "0.5", FCVAR_HIDDEN, "Legacy GI stub" );
static ConVar r_deferred_gi_rays_stub( "r_deferred_gi_rays", "192", FCVAR_HIDDEN, "Legacy GI stub" );
static ConVar r_deferred_gi_sky_boost_stub( "r_deferred_gi_sky_boost", "4", FCVAR_HIDDEN, "Legacy GI stub" );

// Camera sky visibility state
static float s_flCameraSky = 1.0f;
static float s_flSkySamples[9] = { 1, 1, 1, 1, 1, 1, 1, 1, 1 };
static int s_iSkyRayIdx = 0;

// Quarter-Res SSGI render targets (total ~4.6 MB at 1080p vs 14.3 MB half-res -> -9.7 MB VRAM;
// dedicated _rt_hl2rpm_ssgi_denoised survives into HL2RPM_MIRROR Pass 2 for zero-cost fused apply!)
static CTextureReference g_tex_SSGIRaw;
static CTextureReference g_tex_SSGIHist[2];
static CTextureReference g_tex_SSGIDepthPrev;
static CTextureReference g_tex_SSGIDenoised;

// Materials
static IMaterial *g_pMatSSGI[5] = { NULL, NULL, NULL, NULL, NULL };
static IMaterial *g_pMatSSGI0Half = NULL;
static IMaterial *g_pMatSSGIDepthCopy = NULL;
static bool g_bSSGIMatsInit = false;

// Temporal reprojection state
static int g_iSSGIHistCur = 0;
static bool g_bSSGIHistoryValid = false;
static int g_iLastSSGIFrame = -100;
static float g_flPrevSSGIFov = 0.0f;
static float g_flPrevSSGINight = 0.0f;
static Vector g_vecCurCamPos( 0, 0, 0 );
static Vector g_vecCurCamFwd( 1, 0, 0 );
static VMatrix g_matCurW2S;
static Vector g_vecPrevCamPos( 0, 0, 0 );
static Vector g_vecPrevCamFwd( 1, 0, 0 );
static VMatrix g_matPrevW2S;
static bool g_bHavePrevMatrix = false;

void InitGIRTs()
{
	const unsigned int fp16Flags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
	const unsigned int depthFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE;

	g_tex_SSGIRaw.Shutdown();
	g_tex_SSGIHist[0].Shutdown();
	g_tex_SSGIHist[1].Shutdown();
	g_tex_SSGIDepthPrev.Shutdown();
	g_tex_SSGIDenoised.Shutdown();

	g_tex_SSGIRaw.Init( CreateFrameSizedRT( "_rt_hl2rpm_ssgi_raw", 4,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, fp16Flags ) );
	g_tex_SSGIHist[0].Init( CreateFrameSizedRT( "_rt_hl2rpm_ssgi_hist0", 4,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, fp16Flags ) );
	g_tex_SSGIHist[1].Init( CreateFrameSizedRT( "_rt_hl2rpm_ssgi_hist1", 4,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, fp16Flags ) );
	g_tex_SSGIDepthPrev.Init( CreateFrameSizedRT( "_rt_hl2rpm_ssgi_depth_prev", 4,
		IMAGE_FORMAT_R32F, MATERIAL_RT_DEPTH_NONE, depthFlags ) );
	g_tex_SSGIDenoised.Init( CreateFrameSizedRT( "_rt_hl2rpm_ssgi_denoised", 4,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, fp16Flags ) );

	g_bSSGIHistoryValid = false;
	g_bHavePrevMatrix = false;
}

static bool EnsureSSGIMaterials()
{
	if ( !g_bSSGIMatsInit )
	{
		g_bSSGIMatsInit = true;
		for ( int i = 0; i < 5; i++ )
		{
			KeyValues *pKV = new KeyValues( "DEFERRED_SSGI" );
			pKV->SetInt( "$pass", i );
			g_pMatSSGI[i] = materials->CreateMaterial( VarArgs( "__hl2rpm_ssgi_%d", i ), pKV );
			if ( g_pMatSSGI[i] )
			{
				g_pMatSSGI[i]->IncrementReferenceCount();
				g_pMatSSGI[i]->Refresh();
			}
		}

		// Immutable half-res scene variant for Pass 0 (zero IMaterialVar mutation under mat_queue_mode 2)
		{
			KeyValues *pKVHalf = new KeyValues( "DEFERRED_SSGI" );
			pKVHalf->SetInt( "$pass", 0 );
			pKVHalf->SetString( "$scenetex", "_rt_hl2rpm_scene_half" );
			g_pMatSSGI0Half = materials->CreateMaterial( "__hl2rpm_ssgi_0_half", pKVHalf );
			if ( g_pMatSSGI0Half )
			{
				g_pMatSSGI0Half->IncrementReferenceCount();
				g_pMatSSGI0Half->Refresh();
			}
		}

		// Point-copy the mip 2 rectangle of the depth atlas for next frame.
		KeyValues *pKVCopy = new KeyValues( "HL2RPM_DEPTH_MIP" );
		pKVCopy->SetInt( "$mode", 1 );
		pKVCopy->SetInt( "$src", 1 );
		g_pMatSSGIDepthCopy = materials->CreateMaterial( "__hl2rpm_ssgi_depth_copy", pKVCopy );
		if ( g_pMatSSGIDepthCopy )
		{
			g_pMatSSGIDepthCopy->IncrementReferenceCount();
			g_pMatSSGIDepthCopy->Refresh();
		}
	}

	for ( int i = 0; i < 5; i++ )
	{
		if ( !g_pMatSSGI[i] || g_pMatSSGI[i]->IsErrorMaterial() )
			return false;
	}
	return g_pMatSSGIDepthCopy && !g_pMatSSGIDepthCopy->IsErrorMaterial();
}

void ShutdownGI()
{
	for ( int i = 0; i < 5; i++ )
	{
		if ( g_pMatSSGI[i] )
		{
			g_pMatSSGI[i]->DecrementReferenceCount();
			g_pMatSSGI[i] = NULL;
		}
	}
	if ( g_pMatSSGI0Half )
	{
		g_pMatSSGI0Half->DecrementReferenceCount();
		g_pMatSSGI0Half = NULL;
	}
	if ( g_pMatSSGIDepthCopy )
	{
		g_pMatSSGIDepthCopy->DecrementReferenceCount();
		g_pMatSSGIDepthCopy = NULL;
	}
	g_tex_SSGIRaw.Shutdown();
	g_tex_SSGIHist[0].Shutdown();
	g_tex_SSGIHist[1].Shutdown();
	g_tex_SSGIDepthPrev.Shutdown();
	g_tex_SSGIDenoised.Shutdown();
	g_bSSGIMatsInit = false;
	g_bSSGIHistoryValid = false;
	g_bHavePrevMatrix = false;
}

// A switch is a real change in incident light. One frame of low SSGI
// samples is normally treated as noise. Give the filter an explicit
// spatial hint instead of dropping history throughout the view.
static Vector s_SwitchCentre( 0, 0, 0 );
static float s_flSwitchRadius = 0.0f;

void DeferredGI_LightSwitched( const Vector &origin, float radius )
{
	if ( !g_bSSGIHistoryValid || !( radius > 0.0f ) || !IsFinite( radius ) || !origin.IsValid() )
		return;

	// Merge switches received before the next SSGI pass into one sphere.
	if ( s_flSwitchRadius > 0.0f )
	{
		const Vector offset = origin - s_SwitchCentre;
		const float distance = offset.Length();
		if ( distance + radius <= s_flSwitchRadius )
			return;
		if ( distance + s_flSwitchRadius > radius && distance > 0.001f )
		{
			const float combined = ( distance + radius + s_flSwitchRadius ) * 0.5f;
			s_SwitchCentre += offset * ( ( combined - s_flSwitchRadius ) / distance );
			s_flSwitchRadius = combined;
			return;
		}
	}
	s_SwitchCentre = origin;
	s_flSwitchRadius = radius;
}

void DeferredGI_Reset()
{
	s_flSwitchRadius = 0.0f;
	s_flCameraSky = 1.0f;
	for ( int i = 0; i < 9; i++ )
		s_flSkySamples[i] = 1.0f;
	s_iSkyRayIdx = 0;
	g_bSSGIHistoryValid = false;
	g_bHavePrevMatrix = false;
}

void DeferredGI_OnRTContentLost()
{
	g_bSSGIHistoryValid = false;
	g_bHavePrevMatrix = false;
}

void DeferredGI_SetMainViewMatrix( const Vector &origin, const Vector &fwd, const VMatrix &matWorldToScreenTex )
{
	g_vecCurCamPos = origin;
	g_vecCurCamFwd = fwd;
	g_matCurW2S = matWorldToScreenTex;
}

void DeferredGI_UpdateCameraSky( const Vector &origin )
{
	static const Vector s_Dirs[9] = {
		Vector(  0.000f,  0.000f, 1.000f ),
		Vector(  0.500f,  0.000f, 0.866f ),
		Vector( -0.500f,  0.000f, 0.866f ),
		Vector(  0.000f,  0.500f, 0.866f ),
		Vector(  0.000f, -0.500f, 0.866f ),
		Vector(  0.577f,  0.577f, 0.577f ),
		Vector( -0.577f,  0.577f, 0.577f ),
		Vector(  0.577f, -0.577f, 0.577f ),
		Vector( -0.577f, -0.577f, 0.577f ),
	};

	if ( enginetrace )
	{
		Ray_t ray;
		trace_t tr;
		CTraceFilterWorldOnly filter;
		ray.Init( origin, origin + s_Dirs[ s_iSkyRayIdx ] * 2048.0f );
		enginetrace->TraceRay( ray, MASK_SOLID_BRUSHONLY, &filter, &tr );
		const bool bHitSky = ( !tr.DidHit() ) || ( ( tr.surface.flags & SURF_SKY ) != 0 );
		s_flSkySamples[ s_iSkyRayIdx ] = bHitSky ? 1.0f : 0.0f;
		s_iSkyRayIdx = ( s_iSkyRayIdx + 1 ) % 9;
	}

	float flSum = 0.0f;
	for ( int i = 0; i < 9; i++ )
		flSum += s_flSkySamples[i];
	const float flTarget = flSum * ( 1.0f / 9.0f );
	const float flBlend = 1.0f - expf( -clamp( gpGlobals->absoluteframetime, 0.0f, 0.2f ) / 0.4f );
	s_flCameraSky += ( flTarget - s_flCameraSky ) * flBlend;

	giData_t gi;
	gi.bEnabled = false;
	gi.vecParams2.Init( s_flCameraSky, 1.0f, 0.0f, r_deferred_gi_temporal_alpha.GetFloat() );
	QUEUE_FIRE( CommitGIData, gi );
}

float DeferredGI_GetCameraSky()
{
	return s_flCameraSky;
}

void DeferredGI_Render( const CViewSetup &view )
{
	const int iQuality = r_deferred_gi.GetBool() ? clamp( r_deferred_gi_quality.GetInt(), 0, 3 ) : 0;
	if ( iQuality <= 0 || r_deferred_gi_intensity.GetFloat() <= 0.001f )
	{
		g_bSSGIHistoryValid = false;
		return;
	}

	if ( !g_tex_SSGIRaw.IsValid() || !g_tex_SSGIHist[0].IsValid() || !g_tex_SSGIHist[1].IsValid()
		|| !g_tex_SSGIDepthPrev.IsValid() || !g_tex_SSGIDenoised.IsValid() )
		return;

	ITexture *pDenoised = g_tex_SSGIDenoised;
	ITexture *pDepthMip = GetDefRT_DepthMip();
	if ( !pDenoised || pDenoised->IsError() || !pDepthMip || pDepthMip->IsError() )
		return;

	if ( !EnsureSSGIMaterials() )
		return;

	int wHalf = 0, hHalf = 0, atlasW = 0, atlasH = 0;
	GetDefRT_DepthMipLayout( wHalf, hHalf, atlasW, atlasH );
	const int wQ = Min( wHalf / 2, Min( g_tex_SSGIRaw->GetActualWidth(), pDenoised->GetActualWidth() ) );
	const int hQ = Min( hHalf / 2, Min( g_tex_SSGIRaw->GetActualHeight(), pDenoised->GetActualHeight() ) );
	if ( wQ < 4 || hQ < 4 )
		return;

	// Detect teleport / cut (> 256 units jump in one frame) or non-consecutive frame to drop stale history cleanly
	const int gap = gpGlobals->framecount - g_iLastSSGIFrame;
	const bool bConsecutive = gap > 0 && gap <= 2;
	const C_WeatherSystem *weather = GetWeatherSystem();
	const float night = weather && weather->IsActive() ? weather->GetNightFactor() : 0.0f;
	const bool bCut = fabsf( g_flPrevSSGIFov - view.fov ) > 15.0f ||
		DotProduct( g_vecPrevCamFwd, g_vecCurCamFwd ) < 0.5f || fabsf( night - g_flPrevSSGINight ) > 0.25f;
	const bool bTeleported = g_bHavePrevMatrix && ( ( g_vecCurCamPos - g_vecPrevCamPos ).LengthSqr() > ( 256.0f * 256.0f ) );
	const bool bHistValid = g_bSSGIHistoryValid && g_bHavePrevMatrix && bConsecutive && !bTeleported && !bCut;

	// Quarter-Res SSGI with a repeating 32-frame angular sequence. Bound the phase before converting to float.
	// + 2-pass A-Trous wavelet denoiser converges 2 rays/frame smoothly to ~32 effective rays!
	static const float s_flRays[4]  = { 0.0f, 1.0f, 2.0f, 2.0f };
	static const float s_flSteps[4] = { 0.0f, 6.0f, 7.0f, 8.0f };
	const float flRays  = ( r_deferred_ssgi_rays.GetInt() > 0 ) ? (float)r_deferred_ssgi_rays.GetInt() : s_flRays[ iQuality ];
	const float flSteps = ( r_deferred_ssgi_steps.GetInt() > 0 ) ? (float)r_deferred_ssgi_steps.GetInt() : s_flSteps[ iQuality ];

	// Ping-pong temporal history
	g_iSSGIHistCur = 1 - g_iSSGIHistCur;
	ITexture *pRaw = g_tex_SSGIRaw;
	ITexture *pHistCur = g_tex_SSGIHist[ g_iSSGIHistCur ];
	ITexture *pHistPrev = g_tex_SSGIHist[ 1 - g_iSSGIHistCur ];
	ITexture *pDepthPrev = g_tex_SSGIDepthPrev;

	giData_t gi;
	gi.bEnabled = true;
	gi.vecParams0.Init(
		r_deferred_gi_intensity.GetFloat(),
		r_deferred_gi_multibounce.GetFloat(),
		r_deferred_gi_sky_open.GetFloat(),
		flRays );
	gi.vecParams1.Init(
		420.0f * r_deferred_gi_ray_length.GetFloat(),
		flSteps,
		(float)( gpGlobals->framecount & 31 ),
		bHistValid ? 1.0f : 0.0f );
	gi.vecParams2.Init(
		s_flCameraSky,
		1.0f, // sky boost stays 1.0 (never artificially inflate sky ambient!)
		(float)r_deferred_gi_debug.GetInt(),
		r_deferred_gi_temporal_alpha.GetFloat() );
	gi.vecPrevCamPos.Init( g_vecPrevCamPos.x, g_vecPrevCamPos.y, g_vecPrevCamPos.z, 0.0f );
	gi.vecPrevCamFwd.Init( g_vecPrevCamFwd.x, g_vecPrevCamFwd.y, g_vecPrevCamFwd.z, 0.0f );
	gi.matPrevViewToScreenTex = bHistValid ? g_matPrevW2S : g_matCurW2S;

	// Row 2 is unused by UV reprojection (rows 0, 1 and 3). The
	// temporal pass uses it for the switch sphere, in world units.
	const float reach = s_flSwitchRadius + Min( gi.vecParams1.x * 0.5f, 256.0f );
	gi.matPrevViewToScreenTex[2][0] = s_SwitchCentre.x;
	gi.matPrevViewToScreenTex[2][1] = s_SwitchCentre.y;
	gi.matPrevViewToScreenTex[2][2] = s_SwitchCentre.z;
	gi.matPrevViewToScreenTex[2][3] = bHistValid && s_flSwitchRadius > 0.0f ? reach * reach : 0.0f;
	s_flSwitchRadius = 0.0f;

	QUEUE_FIRE( CommitGIData, gi );
	QUEUE_FIRE( CommitTexture_SSGI, pRaw, pHistPrev, pHistCur, pDepthPrev, pDenoised );

	CMatRenderContextPtr pRenderContext( materials );

	// Pass 0: Quarter-Res Cosine-Weighted Depth-Pyramid SSGI Raymarch -> _rt_hl2rpm_ssgi_raw
	{
		GPUPROF_SCOPE( "ssgi_ray" );
		static ConVarRef r_deferred_scene_half_ref( "r_deferred_scene_half" );
		const bool bUseHalf = ( !r_deferred_scene_half_ref.IsValid() || r_deferred_scene_half_ref.GetBool() )
			&& GetDefRT_SceneHalf() != NULL && g_pMatSSGI0Half && !g_pMatSSGI0Half->IsErrorMaterial();
		pRenderContext->PushRenderTargetAndViewport( pRaw, 0, 0, wQ, hQ );
		DrawLightPassFullscreen( bUseHalf ? g_pMatSSGI0Half : g_pMatSSGI[0], wQ, hQ );
		pRenderContext->PopRenderTargetAndViewport();
	}

	// Pass 1: Quarter-Res Temporal Reprojection + adaptive lighting response -> _rt_hl2rpm_ssgi_hist[cur]
	{
		GPUPROF_SCOPE( "ssgi_temp" );
		pRenderContext->PushRenderTargetAndViewport( pHistCur, 0, 0, wQ, hQ );
		DrawLightPassFullscreen( g_pMatSSGI[1], wQ, hQ );
		pRenderContext->PopRenderTargetAndViewport();

		// Save current frame's Quarter-Res Mip 2 depth -> _rt_hl2rpm_ssgi_depth_prev for NEXT frame's disocclusion check!
		pRenderContext->PushRenderTargetAndViewport( pDepthPrev, 0, 0, wQ, hQ );
		pRenderContext->DrawScreenSpaceRectangle( g_pMatSSGIDepthCopy,
			0, 0, wQ, hQ,
			wHalf, 0, wHalf + wQ - 1, hQ - 1,
			atlasW, atlasH );
		pRenderContext->PopRenderTargetAndViewport();
	}

	// Pass 2 & 3: Edge-Avoiding A-Trous Wavelet Denoise (stride 1 -> stride 2) -> _rt_hl2rpm_ssgi_denoised
	{
		GPUPROF_SCOPE( "ssgi_denoise" );
		pRenderContext->PushRenderTargetAndViewport( pRaw, 0, 0, wQ, hQ );
		DrawLightPassFullscreen( g_pMatSSGI[2], wQ, hQ );
		pRenderContext->PopRenderTargetAndViewport();

		pRenderContext->PushRenderTargetAndViewport( pDenoised, 0, 0, wQ, hQ );
		DrawLightPassFullscreen( g_pMatSSGI[3], wQ, hQ );
		pRenderContext->PopRenderTargetAndViewport();
	}

	// Pass 4: Normal full-res bilateral SSGI apply is now FUSED into HL2RPM_MIRROR Pass 2 (0 extra G-Buffer reads!).
	// Only run standalone Pass 4 for r_deferred_gi_debug visualizers.
	if ( r_deferred_gi_debug.GetInt() > 0 )
	{
		GPUPROF_SCOPE( "ssgi_apply" );
		pRenderContext->SetStencilEnable( true );
		pRenderContext->SetStencilFailOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilZFailOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilPassOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
		pRenderContext->SetStencilReferenceValue( 1 );
		pRenderContext->SetStencilTestMask( 0x01 );
		pRenderContext->SetStencilWriteMask( 0x00 );
		DrawLightPassFullscreen( g_pMatSSGI[4], view.width, view.height );
		pRenderContext->SetStencilEnable( false );
	}

	// Record current view state for next frame's reprojection
	g_vecPrevCamPos = g_vecCurCamPos;
	g_vecPrevCamFwd = g_vecCurCamFwd;
	g_matPrevW2S = g_matCurW2S;
	g_bHavePrevMatrix = true;
	g_bSSGIHistoryValid = true;
	g_iLastSSGIFrame = gpGlobals->framecount;
	g_flPrevSSGIFov = view.fov;
	g_flPrevSSGINight = night;
}
