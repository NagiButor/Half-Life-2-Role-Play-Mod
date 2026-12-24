//========= HL2RPM (Phase 3) ==================================================//
//
// Purpose: HL2RPM_MIRROR - Unified Full-Deferred Specular IBL + Local Cubemap
//          + 2-Tier Depth-Pyramid SSR Resolver (3 passes via static PASS 0..2):
//            PASS 0: Half-Res Glossy Depth-Pyramid SSR -> _rt_hl2rpm_ssr
//            PASS 1: Half-Res Roughness/Depth/Normal Bilateral Blur -> _rt_hl2rpm_ssr_blur
//            PASS 2: Full-Res Unified Specular IBL + Local Cubemap + 2-Tier SSR Resolve
//                    (pure additive ONE, ONE directly onto _rt_hl2rpm_scene!)
//
//=============================================================================//

#include "deferred_includes.h"
#include "deferred_local_probe.h"
#include "hl2rpm_pbr.h"

#include "defconstruct_vs30.inc"
#include "hl2rpm_mirror_ps30.inc"

ConVar r_deferred_reflections( "r_deferred_reflections", "1", FCVAR_ARCHIVE,
	"Screen-space reflection rays. IBL and planar puddle reflections are controlled independently." );
static ConVar r_deferred_reflections_room( "r_deferred_reflections_room", "0.38", 0,
	"Indoor specular IBL intensity scale when no local env_cubemap is active", true, 0.0f, true, 2.0f );
static ConVar r_deferred_reflections_strength( "r_deferred_reflections_strength", "1.0", FCVAR_ARCHIVE,
	"Master scale for PBR specular IBL & SSR reflections", true, 0.0f, true, 4.0f );
static ConVar r_deferred_reflections_glass_f0( "r_deferred_reflections_glass_f0", "0.14", 0,
	"F0 reflectance for opaque facade glass windows (SHADINGMODEL_GLASS_FACADE)", true, 0.0f, true, 1.0f );
static ConVar r_deferred_reflections_debug( "r_deferred_reflections_debug", "0", FCVAR_CHEAT,
	"Reflections debug: r = Fresnel (x3), g = SSR confidence, b = sky visibility" );
static ConVar r_deferred_ssr_max_roughness( "r_deferred_ssr_max_roughness", "0.22", FCVAR_ARCHIVE,
	"Maximum perceptual roughness that traces Half-Res Glossy SSR (higher uses 360° EnvProbe IBL)", true, 0.12f, true, 0.85f );
static ConVar r_deferred_ssr_mirror_roughness( "r_deferred_ssr_mirror_roughness", "0.14", 0,
	"Perceptual roughness threshold for Tier 1 Full-Res crisp mirror/puddle SSR", true, 0.04f, true, 0.30f );
static ConVar r_deferred_pcc_debug( "r_deferred_pcc_debug", "0", 0,
	"Local probe visualization: 1 = reflected radiance, 2 = projected box coverage", true, 0, true, 2 );
static ConVar r_deferred_ibl_local_cubemap( "r_deferred_ibl_local_cubemap", "1", FCVAR_ARCHIVE,
	"Blend local env_cubemap reflections indoors where sky visibility is low" );

// Exposure of the procedural sky ($exposure of materials/skybox/sky_proc_atmo_01*.vmt)
static ConVar r_deferred_reflections_sky_exposure( "r_deferred_reflections_sky_exposure", "20", 0,
	"Reflections of the sky: the exposure the procedural sky is drawn with", true, 0.0f, true, 1000.0f );
static ConVar r_deferred_reflections_clouds( "r_deferred_reflections_clouds", "0.85", 0,
	"Reflections of the sky: how much of it the clouds hide, at full coverage", true, 0.0f, true, 1.0f );

bool HL2RPM_GetSkySeenConstants( float *pLightDir4, float *pParams4 )
{
	const weatherData_t &w = GetDeferredExt()->GetWeatherData();
	const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
	const Vector4D &dir = w.bEnabled ? w.vecSkyLightDir : light.vecLight;
	pLightDir4[0] = dir.x;
	pLightDir4[1] = dir.y;
	pLightDir4[2] = dir.z;
	pLightDir4[3] = 0.0f;
	pParams4[0] = r_deferred_reflections_sky_exposure.GetFloat();
	pParams4[1] = w.bEnabled ? w.vecCloudParams0.x : 0.0f;
	pParams4[2] = r_deferred_reflections_clouds.GetFloat();
	const bool bHDRSky = GetDeferredExt()->IsHDRSceneActive() && !GetDeferredExt()->IsReflectionView();
	pParams4[3] = light.bEnabled ? ( bHDRSky ? 2.0f : 1.0f ) : 0.0f;
	return light.bEnabled;
}

static FORCEINLINE float MirClamp01( float x ) { return ( x < 0.0f ) ? 0.0f : ( ( x > 1.0f ) ? 1.0f : x ); }
static FORCEINLINE float MirSmooth01( float x ) { x = MirClamp01( x ); return x * x * ( 3.0f - 2.0f * x ); }
static FORCEINLINE float MirRemap01( float x, float a, float b ) { return MirClamp01( ( x - a ) / ( b - a ) ); }

void CommitDeferredEnvironment( IShaderDynamicAPI *pShaderAPI, bool combined, bool local )
{
	const weatherData_t &w = GetDeferredExt()->GetWeatherData();
	const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
	const ssaoData_t &ao = GetDeferredExt()->GetSSAOData();
	const giData_t &gi = GetDeferredExt()->GetGIData();
	// c1..c3: Fallback Sky Zenith, Sky Horizon, Ground bounce + Local Cubemap exposure scale in c1.w
	const float flSkyBoost = GetGISkyBoost( gi, w );
	const float flEnvScale = w.bEnabled ? clamp( w.vecSkyZenith.w, 0.05f, 1.35f ) : 0.75f;
	float c1[4] = { 0.45f, 0.52f, 0.62f, flEnvScale * 0.65f };
	float c2[4] = { 0.55f, 0.58f, 0.62f, 0.0f };
	float c3[4] = { 0.14f, 0.14f, 0.14f, 0.0f };
	if ( light.bEnabled )
	{
		for ( int i = 0; i < 3; i++ )
		{
			c1[i] = light.ambh[i] * flSkyBoost;
			c2[i] = ( light.ambh[i] * 0.6f + light.ambl[i] * 0.4f ) * flSkyBoost * 1.15f;
			c3[i] = ( light.ambl[i] * flSkyBoost + light.diff[i] * 0.25f ) * 0.20f;
		}
	}
	// c4: Indoor ambient fallback RGB + w = IBL mode (0 = none, 1 = SkyIBL only, 2 = live 360° EnvProbe IBL!)
	const float flRoomScale = r_deferred_reflections_room.GetFloat();
	const float flIndoorFloor = Max( ao.vecApply.y, 0.08f );
	ITexture *pEnvProbeCheck = GetDeferredExt()->IsEnvProbeValid() ? GetDeferredExt()->GetTexture_EnvIBL() : NULL;
	const bool bEnvProbeValid = ( pEnvProbeCheck != NULL && !pEnvProbeCheck->IsError() );
	ITexture *pSkyIBLCheck = GetDeferredExt()->GetTexture_SkyIBL();
	const bool bSkyIBLValid = ( pSkyIBLCheck != NULL && !pSkyIBLCheck->IsError() );
	float c4[4] = {
		Max( ( c1[0] * 0.40f + c3[0] * 0.60f ) * flRoomScale * ( 0.65f + flIndoorFloor ), 0.004f ),
		Max( ( c1[1] * 0.40f + c3[1] * 0.60f ) * flRoomScale * ( 0.65f + flIndoorFloor ), 0.004f ),
		Max( ( c1[2] * 0.40f + c3[2] * 0.60f ) * flRoomScale * ( 0.65f + flIndoorFloor ), 0.004f ),
		bEnvProbeValid ? 2.0f : ( bSkyIBLValid ? 1.0f : 0.0f )
	};
	if ( combined )
	{
		c4[3] = clamp( gi.vecParams2.x, 0.0f, 1.0f );
		const float settings[4] = { r_deferred_reflections_strength.GetFloat(), r_deferred_reflections_glass_f0.GetFloat(),
			c1[3], local ? 1.0f : 0.0f };
		pShaderAPI->SetPixelShaderConstant( 100, c4, 1, true );
		pShaderAPI->SetPixelShaderConstant( 101, settings, 1, true );
		return;
	}
	pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
	pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );
	pShaderAPI->SetPixelShaderConstant( 3, c3, 1, true );
	pShaderAPI->SetPixelShaderConstant( 4, c4, 1, true );
}

BEGIN_VS_SHADER( HL2RPM_MIRROR, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "2", "0=half-res glossy SSR, 1=bilateral blur, 2=full-res unified IBL+SSR resolve" )
		SHADER_PARAM( SCENETEX, SHADER_PARAM_TYPE_TEXTURE, "", "Optional scene color RT override (e.g. _rt_hl2rpm_scene_half)" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky-view LUT for fused atmospheric fog (PASS 2)" )
		SHADER_PARAM( FUSEFOG, SHADER_PARAM_TYPE_INTEGER, "0", "1 = fuse WEATHER_POST height fog + aerial perspective into PASS 2" )
		SHADER_PARAM( FORCESSR, SHADER_PARAM_TYPE_INTEGER, "-1", "-1 = auto/convar, 0 = force HAS_SSR=0 (PASS 2 occlusion skip)" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[PASS]->IsDefined() )
			params[PASS]->SetIntValue( 2 );
		if ( !params[SKYVIEWLUT]->IsDefined() )
			params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		if ( !params[FUSEFOG]->IsDefined() )
			params[FUSEFOG]->SetIntValue( 0 );
		if ( !params[FORCESSR]->IsDefined() )
			params[FORCESSR]->SetIntValue( -1 );
	}

	SHADER_INIT
	{
		if ( params[SCENETEX]->IsDefined() )
			LoadTexture( SCENETEX );
		if ( params[SKYVIEWLUT]->IsDefined() )
			LoadTexture( SKYVIEWLUT );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		const int iPass = clamp( params[PASS]->GetIntValue(), 0, 2 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );

			if ( iPass == 2 )
			{
				// Pure additive (ONE, ONE) on immutable FUSEFOG=0 materials; (ONE, SRC_ALPHA) when FUSEFOG=1!
				pShaderShadow->EnableAlphaWrites( false );
				if ( params[FUSEFOG]->GetIntValue() != 0 )
					EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_SRC_ALPHA );
				else
					EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
				pShaderShadow->EnableSRGBWrite( true );

				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_defNormals
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defProjDepth
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // _rt_defAlbedo (HW sRGB->linear!)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // _rt_defMaterial
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true ); // _rt_hl2rpm_ssao (AO + SkyVis)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER5, true ); // _rt_hl2rpm_sky_ibl (FP16)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER6, true ); // _rt_hl2rpm_depth_mip (R32F)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER7, true ); // _rt_hl2rpm_ssr (unblurred premultiplied half-res Tier-1 SSR!)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER8, true ); // _rt_hl2rpm_ssr_blur (FP16)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER9, true ); // Local env_cubemap (when active)
				// A map may contain both FP16 time slots and LDR BSP probes.
				// Use the bound texture's format for decoding in the shader.
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER9, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER14, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER14, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER15, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER15, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER10, true ); // _rt_hl2rpm_puddle_refl (Linear FP16 HDR)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER10, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER11, true ); // _rt_hl2rpm_ssgi_denoised (Quarter-Res FP16 fused SSGI!)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER11, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER12, true ); // procedural sky-view LUT (fused weather_fog!)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER12, false );
			}
			else
			{
				// PASS 0 (Half-Res Glossy SSR) & PASS 1 (Bilateral Blur): write RGBA16F directly
				pShaderShadow->EnableAlphaWrites( true );
				pShaderShadow->EnableBlending( false );
				pShaderShadow->EnableSRGBWrite( false );

				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_defNormals
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defProjDepth
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // PASS 0: DepthMip, PASS 1: _rt_hl2rpm_ssr
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
				if ( iPass == 0 )
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // _rt_hl2rpm_scenecopy (Linear FP16 HDR!)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER4, true ); // _rt_defAlbedo (HW sRGB->linear for metallic hit IBL!)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER5, true ); // _rt_defMaterial (Metalness + F0)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER6, true ); // _rt_hl2rpm_ssao (AO + SkyVis)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER7, true ); // _rt_hl2rpm_sky_ibl (FP16)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
				}
				else
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // _rt_hl2rpm_depth_mip (R32F Mip 1, fallback sDepth)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
				}
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_mirror_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( hl2rpm_mirror_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
			const ssaoData_t &ao = GetDeferredExt()->GetSSAOData();
			const giData_t &gi = GetDeferredExt()->GetGIData();

			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			ITexture *pSceneOverride = ( params[SCENETEX]->IsTexture() ) ? params[SCENETEX]->GetTextureValue() : NULL;
			ITexture *pSceneCopy = ( pSceneOverride && !pSceneOverride->IsError() ) ? pSceneOverride : GetDeferredExt()->GetTexture_SceneCopy();
			const int iSSRSteps = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_HL2RPM_SSR );
			const bool bHaveDepthMip = ( pDepthMip != NULL && !pDepthMip->IsError() );
			const bool bHaveScene = ( pSceneCopy != NULL && !pSceneCopy->IsError() );

			ITexture *pPuddleRefl = GetDeferredExt()->GetTexture_PuddleRefl();
			const Vector4D &vecPuddlePlane = GetDeferredExt()->GetPuddlePlanarParams();
			const bool bPuddleTarget = pPuddleRefl != NULL && !pPuddleRefl->IsError();

			ITexture *pSSGIDen = GetDeferredExt()->GetTexture_SSGIDenoised();
			const bool bFusedSSGI = ( iPass == 2 ) && gi.bEnabled && gi.vecParams0.x > 0.001f && gi.vecParams2.z < 0.5f
				&& pSSGIDen != NULL && !pSSGIDen->IsError() && bHaveDepthMip;
			const bool bForceNoSSR = ( params[FORCESSR]->GetIntValue() == 0 );
			const bool bDoSSR = ( iPass == 2 ) && !bForceNoSSR && r_deferred_reflections.GetBool() && bHaveDepthMip && ( iSSRSteps > 0 );
			const bool bHavePuddleRefl = ( iPass == 2 ) && bPuddleTarget;
			const float flAerialDensity = Max( w.vecSkyHorizon.w, 0.0f );
			const bool bFuseFog = ( iPass == 2 ) && ( params[FUSEFOG]->GetIntValue() != 0 )
				&& ( w.vecDebug.x <= 0.5f ) && ( ( w.vecFogParams.x > 0.0f ) || ( flAerialDensity > 0.0f ) );

			const deferredLocalProbe_t &probe = GetDeferredExt()->GetLocalProbe();
			ITexture *pLocalCube = ( iPass == 2 && r_deferred_ibl_local_cubemap.GetBool() )
				? probe.pA : NULL;
			const bool bHasLocalCube = ( pLocalCube != NULL && !pLocalCube->IsError() );

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_mirror_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_LOCAL_CUBEMAP, bHasLocalCube ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_SSR, bDoSSR ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_PUDDLE, bHavePuddleRefl ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_SSGI, bFusedSSGI ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_FOG, bFuseFog ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PACKED_DEPTH, iPass == 2 && ao.bEnabled && ao.vecParams1.w > 0.5f ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_mirror_ps30 );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );

			BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Normals() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );

			if ( iPass == 0 )
			{
				if ( bHaveDepthMip )
					BindTexture( SHADER_SAMPLER2, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Depth() );

				if ( iSSRSteps > 0 && bHaveScene )
					BindTexture( SHADER_SAMPLER3, pSceneCopy );
				else if ( iSSRSteps > 0 )
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );

				BindTexture( SHADER_SAMPLER4, GetDeferredExt()->GetTexture_Albedo() );
				BindTexture( SHADER_SAMPLER5, GetDeferredExt()->GetTexture_Material() );

				ITexture *pSSAO = GetDeferredExt()->GetTexture_SSAO();
				const bool bAO = ao.bEnabled && pSSAO != NULL && !pSSAO->IsError() && ao.vecApply.w > 0.0f;
				if ( bAO )
					BindTexture( SHADER_SAMPLER6, pSSAO );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER6, TEXTURE_WHITE );

				ITexture *pEnvProbeIBL = GetDeferredExt()->IsEnvProbeValid() ? GetDeferredExt()->GetTexture_EnvIBL() : NULL;
				ITexture *pSpecIBL = ( pEnvProbeIBL && !pEnvProbeIBL->IsError() ) ? pEnvProbeIBL : GetDeferredExt()->GetTexture_SkyIBL();
				if ( pSpecIBL != NULL && !pSpecIBL->IsError() )
					BindTexture( SHADER_SAMPLER7, pSpecIBL );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER7, TEXTURE_BLACK );
			}
			else if ( iPass == 1 )
			{
				ITexture *pSSR = GetDeferredExt()->GetTexture_SSR();
				if ( pSSR && !pSSR->IsError() )
					BindTexture( SHADER_SAMPLER2, pSSR );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );

				if ( bHaveDepthMip )
					BindTexture( SHADER_SAMPLER3, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_Depth() );
			}
			else
			{
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Albedo() );
				BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_Material() );

				ITexture *pSSAO = GetDeferredExt()->GetTexture_SSAO();
				const bool bAO = ao.bEnabled && pSSAO != NULL && !pSSAO->IsError() && ao.vecApply.w > 0.0f;
				if ( bAO )
					BindTexture( SHADER_SAMPLER4, pSSAO );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_WHITE );

				ITexture *pEnvProbeIBL = GetDeferredExt()->IsEnvProbeValid() ? GetDeferredExt()->GetTexture_EnvIBL() : NULL;
				ITexture *pSkyIBL = ( pEnvProbeIBL && !pEnvProbeIBL->IsError() ) ? pEnvProbeIBL : GetDeferredExt()->GetTexture_SkyIBL();
				const bool bSkyIBL = ( pSkyIBL != NULL && !pSkyIBL->IsError() );
				if ( bSkyIBL )
					BindTexture( SHADER_SAMPLER5, pSkyIBL );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_BLACK );

				if ( bHaveDepthMip )
					BindTexture( SHADER_SAMPLER6, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER6, GetDeferredExt()->GetTexture_Depth() );

				ITexture *pSSRRaw = GetDeferredExt()->GetTexture_SSR();
				if ( iSSRSteps > 0 && pSSRRaw && !pSSRRaw->IsError() )
					BindTexture( SHADER_SAMPLER7, pSSRRaw );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER7, TEXTURE_BLACK );

				ITexture *pSSRBlur = GetDeferredExt()->GetTexture_SSRBlur();
				if ( iSSRSteps > 0 && pSSRBlur && !pSSRBlur->IsError() )
					BindTexture( SHADER_SAMPLER8, pSSRBlur );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER8, TEXTURE_BLACK );

				if ( bHasLocalCube )
				{
					BindTexture( SHADER_SAMPLER9, pLocalCube );
					BindTexture( SHADER_SAMPLER13, probe.pB ? probe.pB : pLocalCube );
					const deferredProbeSample_t &from = probe.previous;
					BindTexture( SHADER_SAMPLER14, from.pA ? from.pA : pLocalCube );
					BindTexture( SHADER_SAMPLER15, from.pB ? from.pB : pLocalCube );
					CommitDeferredProbe( pShaderAPI, 48, probe, r_deferred_pcc_debug.GetInt() );
					CommitDeferredProbe( pShaderAPI, 52, from, r_deferred_pcc_debug.GetInt() );
				}

				if ( bHavePuddleRefl )
					BindTexture( SHADER_SAMPLER10, pPuddleRefl );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER10, TEXTURE_BLACK );

				if ( bFusedSSGI )
					BindTexture( SHADER_SAMPLER11, pSSGIDen );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER11, TEXTURE_BLACK );

				if ( bFuseFog && light.bEnabled && params[SKYVIEWLUT]->IsTexture() )
					BindTexture( SHADER_SAMPLER12, SKYVIEWLUT );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER12, TEXTURE_BLACK );
			}

			CommitDeferredEnvironment( pShaderAPI, false, bHasLocalCube );

			// c5: Main camera forward xyz (exact WriteDepth basis!) + w = camera SkyVis fallback for viewmodels
			const float *pFwd = GetDeferredExt()->GetForwardBase();
			const float flCamSkyVis = clamp( gi.vecParams2.x, 0.0f, 1.0f );
			const float c5[4] = { pFwd[0], pFwd[1], pFwd[2], flCamSkyVis };
			pShaderAPI->SetPixelShaderConstant( 5, c5, 1, true );

			// c6: Depth Pyramid Atlas info (wHalf, hHalf, atlasW, atlasH)
			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
			pShaderAPI->SetPixelShaderConstant( 6, atlasInfo.Base(), 1, true );

			// c7: SSAO UV scale (x), half-res SSR texel size (yz = 1/wHalf, 1/hHalf), indoor ambient floor (w)
			const float flInvHalfW = ( atlasInfo.x > 1.0f ) ? ( 1.0f / atlasInfo.x ) : ( 1.0f / 640.0f );
			const float flInvHalfH = ( atlasInfo.y > 1.0f ) ? ( 1.0f / atlasInfo.y ) : ( 1.0f / 360.0f );
			const bool bAOValid = ao.bEnabled && GetDeferredExt()->GetTexture_SSAO() != NULL && ao.vecApply.w > 0.0f;
			const float c7[4] = { bAOValid ? ao.vecApply.w : 0.0f, flInvHalfW, flInvHalfH, ao.vecApply.y };
			pShaderAPI->SetPixelShaderConstant( 7, c7, 1, true );

			// c8..c11: World -> Main View Screen Texture matrix
			pShaderAPI->SetPixelShaderConstant( 8, GetDeferredExt()->GetMainViewToScreenTexBase(), 4, true );

			// c12: SSR steps (x), Tier-1 mirror roughness (y), Tier-2 max glossy roughness (z), PBR debug mode (w)
			extern ConVar r_deferred_pbr_debug;
			const float flMirrorR = clamp( r_deferred_ssr_mirror_roughness.GetFloat(), 0.04f, 0.30f );
			const float flMaxR = Max( r_deferred_ssr_max_roughness.GetFloat(), flMirrorR + 0.08f );
			const float c12[4] = {
				( r_deferred_reflections.GetBool() && bHaveDepthMip ) ? (float)iSSRSteps : 0.0f,
				flMirrorR,
				flMaxR,
				(float)clamp( r_deferred_pbr_debug.GetInt(), 0, 2 )
			};
			pShaderAPI->SetPixelShaderConstant( 12, c12, 1, true );

			// c13: strength (x), glass facade F0 (y), reflections debug (z), unused (w)
			const float c13[4] = {
				r_deferred_reflections_strength.GetFloat(),
				r_deferred_reflections_glass_f0.GetFloat(),
				(float)r_deferred_reflections_debug.GetInt(),
				(float)( pShaderAPI->CurrentTime() )
			};
			pShaderAPI->SetPixelShaderConstant( 13, c13, 1, true );

			// c14..c17: World -> Planar Puddle Reflection UV matrix; c18: (planeZ, reflection weight, invW, invH)
			pShaderAPI->SetPixelShaderConstant( 14, GetDeferredExt()->GetPuddleReflWorldToTexBase(), 4, true );
			const float c18[4] = {
				vecPuddlePlane.x,
				bPuddleTarget ? vecPuddlePlane.y : 0.0f,
				vecPuddlePlane.z,
				vecPuddlePlane.w
			};
			pShaderAPI->SetPixelShaderConstant( 18, c18, 1, true );

			// c19: Fused Quarter-Res SSGI Apply (x = intensity or 0 if off/debug, yz = 1/wQuarter, 1/hQuarter, w = 0)
			const float flQW = Max( floorf( atlasInfo.x * 0.5f ), 1.0f );
			const float flQH = Max( floorf( atlasInfo.y * 0.5f ), 1.0f );
			const float c19[4] = {
				bFusedSSGI ? gi.vecParams0.x : 0.0f,
				( atlasInfo.x > 1.0f ) ? ( 1.0f / flQW ) : ( 1.0f / 320.0f ),
				( atlasInfo.y > 1.0f ) ? ( 1.0f / flQH ) : ( 1.0f / 180.0f ),
				0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 19, c19, 1, true );

			// c20..c23: Precomputed Depth Pyramid Mip 1 & Mip 2 UV scale/bias/clamp rects (avoids per-pixel division)
			if ( bHaveDepthMip && atlasInfo.z > 1.0f && atlasInfo.w > 1.0f )
			{
				const float flWH = Max( atlasInfo.x, 1.0f );
				const float flHH = Max( atlasInfo.y, 1.0f );
				const float flInvAW = 1.0f / atlasInfo.z;
				const float flInvAH = 1.0f / atlasInfo.w;
				const float c20[4] = { flWH * flInvAW, flHH * flInvAH, 0.0f, 0.0f };
				const float c21[4] = { 0.5f * flInvAW, 0.5f * flInvAH, ( flWH - 0.5f ) * flInvAW, ( flHH - 0.5f ) * flInvAH };
				const float c22[4] = { flQW * flInvAW, flQH * flInvAH, flWH * flInvAW, 0.0f };
				const float c23[4] = { ( flWH + 0.5f ) * flInvAW, 0.5f * flInvAH, ( flWH + flQW - 0.5f ) * flInvAW, ( flQH - 0.5f ) * flInvAH };
				pShaderAPI->SetPixelShaderConstant( 20, c20, 1, true );
				pShaderAPI->SetPixelShaderConstant( 21, c21, 1, true );
				pShaderAPI->SetPixelShaderConstant( 22, c22, 1, true );
				pShaderAPI->SetPixelShaderConstant( 23, c23, 1, true );
			}
			else
			{
				const float cSB[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
				const float cLim[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
				pShaderAPI->SetPixelShaderConstant( 20, cSB, 1, true );
				pShaderAPI->SetPixelShaderConstant( 21, cLim, 1, true );
				pShaderAPI->SetPixelShaderConstant( 22, cSB, 1, true );
				pShaderAPI->SetPixelShaderConstant( 23, cLim, 1, true );
			}

			// c32..c47: Fused WEATHER_POST height fog + atmospheric aerial perspective (matches weather_post.cpp 1:1; skips c28..c31!)
			if ( bFuseFog )
			{
				const float flFogSkyColor = MirClamp01( w.vecSkyLight.w );
				const float flOvercast = MirSmooth01( MirRemap01( MirClamp01( w.vecCloudParams0.x ), 0.65f, 0.96f ) );
				const float flOvercastDim = 1.0f - flOvercast * MirClamp01( w.vecCloudParams0.w ) * 0.42f;
				const float flOpenSky = MirClamp01( ( 1.0f - flOvercast * 0.82f ) * ( flFogSkyColor / 0.85f ) );
				const float flNightFactor = w.bEnabled ? MirClamp01( w.vecMoonDir.w ) : 0.0f;

				pShaderAPI->SetPixelShaderConstant( 32, w.vecFogParams.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 33, w.vecFogColor.Base(), 1, true );
				const float c34[4] = { w.vecSkyZenith.x, w.vecSkyZenith.y, w.vecSkyZenith.z, flFogSkyColor };
				const float c35[4] = { w.vecSkyHorizon.x, w.vecSkyHorizon.y, w.vecSkyHorizon.z, flOvercastDim };
				pShaderAPI->SetPixelShaderConstant( 34, c34, 1, true );
				pShaderAPI->SetPixelShaderConstant( 35, c35, 1, true );
				const Vector4D &srcDir4 = w.bEnabled ? w.vecSkyLightDir : light.vecLight;
				const Vector4D &srcDiff4 = w.bEnabled ? w.vecSkyLightDiff : light.diff;
				const float c36[4] = { srcDir4.x, srcDir4.y, srcDir4.z, 0.0f };
				const float c37[4] = { srcDiff4.x, srcDiff4.y, srcDiff4.z, flNightFactor };
				pShaderAPI->SetPixelShaderConstant( 36, c36, 1, true );
				pShaderAPI->SetPixelShaderConstant( 37, c37, 1, true );

				static ConVarRef r_weather_fog_aerial_start( "r_weather_fog_aerial_start" );
				static ConVarRef r_weather_fog_aerial_falloff( "r_weather_fog_aerial_falloff" );
				static ConVarRef r_weather_fog_aerial_indoor( "r_weather_fog_aerial_indoor" );
				const float flAerialStart = r_weather_fog_aerial_start.IsValid() ? Max( r_weather_fog_aerial_start.GetFloat(), 0.0f ) : 650.0f;
				const float flAerialFalloff = r_weather_fog_aerial_falloff.IsValid() ? Max( r_weather_fog_aerial_falloff.GetFloat(), 0.0f ) : 0.14f;
				const float flIndoorFloor = r_weather_fog_aerial_indoor.IsValid() ? MirClamp01( r_weather_fog_aerial_indoor.GetFloat() ) : 0.0f;
				const float flSkyExposure = Max( r_deferred_reflections_sky_exposure.GetFloat(), 0.0f );
				const float c38[4] = { flAerialDensity, flAerialFalloff, flAerialStart, 1.0f / 1500.0f };
				pShaderAPI->SetPixelShaderConstant( 38, c38, 1, true );

				const bool bSkyView = light.bEnabled && params[SKYVIEWLUT]->IsTexture();
				const bool bSkyVisAO = bAOValid && ( ao.vecApply.x > 0.5f );
				const float c39[4] = { flCamSkyVis, bSkyVisAO ? ao.vecApply.w : 0.0f, bSkyView ? ( 0.55f + flOpenSky * 0.45f ) : 0.0f, flIndoorFloor };
				pShaderAPI->SetPixelShaderConstant( 39, c39, 1, true );

				Vector vecLightDir = srcDir4.AsVector3D();
				if ( vecLightDir.LengthSqr() > 1e-8f ) vecLightDir.NormalizeInPlace();
				else vecLightDir.Init( 0.0f, 0.0f, 1.0f );
				Vector vecSunDir = w.bEnabled ? w.vecSunDir.AsVector3D() : vecLightDir;
				if ( vecSunDir.LengthSqr() > 1e-8f ) vecSunDir.NormalizeInPlace();
				else vecSunDir = vecLightDir;

				float lightHX = vecLightDir.x, lightHY = vecLightDir.y;
				const float flLightHLen = sqrtf( lightHX * lightHX + lightHY * lightHY );
				if ( flLightHLen > 1e-4f ) { lightHX /= flLightHLen; lightHY /= flLightHLen; }
				else { lightHX = 1.0f; lightHY = 0.0f; }

				float sunHX = vecSunDir.x + 0.0001f, sunHY = vecSunDir.y;
				const float flSunHLen = sqrtf( sunHX * sunHX + sunHY * sunHY );
				if ( flSunHLen > 1e-6f ) { sunHX /= flSunHLen; sunHY /= flSunHLen; }
				else { sunHX = 1.0f; sunHY = 0.0f; }

				const float c40[4] = { lightHX, lightHY, flSkyExposure, bSkyView ? 1.0f : 0.0f };
				pShaderAPI->SetPixelShaderConstant( 40, c40, 1, true );

				const float flSunAltDeg = RAD2DEG( asinf( clamp( vecSunDir.z, -1.0f, 1.0f ) ) );
				const float flNightVis = MirSmooth01( MirRemap01( -flSunAltDeg, 2.0f, 18.0f ) );
				const float flAmbientFactor = 0.012f + flNightVis * ( 0.00035f - 0.012f );
				const float flGolden = MirSmooth01( 1.0f - MirRemap01( flSunAltDeg, 1.0f, 10.0f ) ) * MirSmooth01( MirRemap01( flSunAltDeg, -2.0f, 1.0f ) );
				const float flCivil = MirSmooth01( MirRemap01( flSunAltDeg, -7.0f, -2.0f ) ) * ( 1.0f - MirSmooth01( MirRemap01( flSunAltDeg, 0.0f, 4.0f ) ) );
				const float flNautical = MirSmooth01( MirRemap01( flSunAltDeg, -8.0f, -3.0f ) ) * ( 1.0f - MirSmooth01( MirRemap01( flSunAltDeg, -2.0f, 1.0f ) ) );
				const float flBlueHour = MirSmooth01( MirRemap01( -flSunAltDeg, 2.0f, 7.0f ) );
				const float flNight = MirSmooth01( MirRemap01( -flSunAltDeg, 8.0f, 12.0f ) );
				const float flSunriseBias = ( vecSunDir.y >= 0.0f ) ? 1.0f : 0.0f;

				const float flBlueT = MirClamp01( flBlueHour * 0.65f );
				const float flNightT = MirClamp01( flNight * 0.45f );
				const float bColR = 0.60f + flSunriseBias * ( 0.52f - 0.60f );
				const float bColG = 0.78f + flSunriseBias * ( 0.72f - 0.78f );
				const float bColB = 1.35f + flSunriseBias * ( 1.28f - 1.35f );
				const float c41[4] = {
					( ( 1.0f - flBlueT ) + flBlueT * bColR ) * ( ( 1.0f - flNightT ) + flNightT * 0.25f ),
					( ( 1.0f - flBlueT ) + flBlueT * bColG ) * ( ( 1.0f - flNightT ) + flNightT * 0.34f ),
					( ( 1.0f - flBlueT ) + flBlueT * bColB ) * ( ( 1.0f - flNightT ) + flNightT * 0.42f ),
					MirClamp01( w.vecAtmoParams.y )
				};
				pShaderAPI->SetPixelShaderConstant( 41, c41, 1, true );

				const Vector4D vecHalfAmb = MakeHalfAmbient( light.ambl, light.ambh );
				const float c42[4] = { Max( 0.0f, vecHalfAmb.x ) * flAmbientFactor, Max( 0.0f, vecHalfAmb.y ) * flAmbientFactor, Max( 0.0f, vecHalfAmb.z ) * flAmbientFactor, w.vecAtmoParams.z };
				pShaderAPI->SetPixelShaderConstant( 42, c42, 1, true );

				const bool bTwilightGlow = ( flGolden + flCivil + flNautical ) > 1e-4f;
				const float flAerosol = 1.15f;
				const Vector vecLightCol( Max( srcDiff4.x, 0.0f ), Max( srcDiff4.y, 0.0f ), Max( srcDiff4.z, 0.0f ) );
				const Vector vecGoldenCol = Vector( 1.00f, 0.76f + flSunriseBias * 0.12f, 0.40f + flSunriseBias * 0.18f ) * vecLightCol * ( flGolden * flAerosol );
				const Vector vecCivilTint( 1.00f, 0.42f + flSunriseBias * 0.23f, 0.18f + flSunriseBias * 0.22f );
				const Vector vecCivilWide = vecCivilTint * ( flCivil * flAerosol * 0.020f );
				const Vector vecCivilCol = vecCivilTint * vecLightCol * ( flCivil * flAerosol );
				const Vector vecVenusTint( 0.95f, 0.52f, 0.92f );

				const float c43[4] = { vecGoldenCol.x * 0.025f + vecCivilWide.x, vecGoldenCol.y * 0.025f + vecCivilWide.y, vecGoldenCol.z * 0.025f + vecCivilWide.z, bTwilightGlow ? 1.0f : 0.0f };
				const float c44[4] = { vecGoldenCol.x * 0.100f, vecGoldenCol.y * 0.100f, vecGoldenCol.z * 0.100f, sunHX };
				const float c45[4] = { vecCivilCol.x * 0.020f + vecVenusTint.x * ( flNautical * 0.002f ), vecCivilCol.y * 0.020f + vecVenusTint.y * ( flNautical * 0.002f ), vecCivilCol.z * 0.020f + vecVenusTint.z * ( flNautical * 0.002f ), sunHY };
				const float flHazeK = MirClamp01( ( w.vecAtmoParams.x - 1.0f ) * 0.25f + flAerialDensity * 1.4f );
				const float c46[4] = { vecCivilCol.x * 0.250f, vecCivilCol.y * 0.250f, vecCivilCol.z * 0.250f, flHazeK };
				const float c47[4] = { vecVenusTint.x * ( flNautical * 0.030f ), vecVenusTint.y * ( flNautical * 0.030f ), vecVenusTint.z * ( flNautical * 0.030f ), ( GetDeferredExt()->IsHDRSceneActive() && !GetDeferredExt()->IsReflectionView() ) ? 1.0f : 0.0f };
				pShaderAPI->SetPixelShaderConstant( 43, c43, 1, true );
				pShaderAPI->SetPixelShaderConstant( 44, c44, 1, true );
				pShaderAPI->SetPixelShaderConstant( 45, c45, 1, true );
				pShaderAPI->SetPixelShaderConstant( 46, c46, 1, true );
				pShaderAPI->SetPixelShaderConstant( 47, c47, 1, true );
				pShaderAPI->SetPixelShaderConstant( 56, w.vecPanorama.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 57, w.vecMapFog[0].Base(), 4, true );
			}
		}

		Draw();
	}
END_SHADER
