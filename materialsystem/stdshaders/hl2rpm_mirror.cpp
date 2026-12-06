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
#include "hl2rpm_pbr.h"

#include "defconstruct_vs30.inc"
#include "hl2rpm_mirror_ps30.inc"

ConVar r_deferred_reflections( "r_deferred_reflections", "1", FCVAR_ARCHIVE,
	"Unified PBR Specular IBL + 2-Tier Depth-Pyramid SSR reflections (0 = IBL only)" );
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

BEGIN_VS_SHADER( HL2RPM_MIRROR, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "2", "0=half-res glossy SSR, 1=bilateral blur, 2=full-res unified IBL+SSR resolve" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[PASS]->IsDefined() )
			params[PASS]->SetIntValue( 2 );
	}

	SHADER_INIT
	{
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iPass = clamp( params[PASS]->GetIntValue(), 0, 2 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );

			if ( iPass == 2 )
			{
				// Full-Res Unified IBL+SSR Resolve: pure additive into linear FP16 _rt_hl2rpm_scene!
				pShaderShadow->EnableAlphaWrites( false );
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
				pShaderShadow->EnableTexture( SHADER_SAMPLER7, true ); // _rt_hl2rpm_scenecopy (Linear FP16 HDR!)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER8, true ); // _rt_hl2rpm_ssr_blur (FP16)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER9, true ); // Local env_cubemap (when active)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER9, g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE );
				pShaderShadow->EnableTexture( SHADER_SAMPLER10, true ); // _rt_hl2rpm_puddle_refl (Linear FP16 HDR)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER10, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER11, true ); // _rt_hl2rpm_ssgi_denoised (Quarter-Res FP16 fused SSGI!)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER11, false );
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

			ITexture *pLocalCube = ( iPass == 2 && r_deferred_ibl_local_cubemap.GetBool() )
				? GetDeferredExt()->GetTexture_LocalCubemap() : NULL;
			const bool bHasLocalCube = ( pLocalCube != NULL && !pLocalCube->IsError() );

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_mirror_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_LOCAL_CUBEMAP, bHasLocalCube ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_mirror_ps30 );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );

			BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Normals() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );

			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			ITexture *pSceneCopy = GetDeferredExt()->GetTexture_SceneCopy();
			const int iSSRSteps = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_HL2RPM_SSR );
			const bool bHaveDepthMip = ( pDepthMip != NULL && !pDepthMip->IsError() );
			const bool bHaveScene = ( pSceneCopy != NULL && !pSceneCopy->IsError() );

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

				if ( iSSRSteps > 0 && bHaveScene )
					BindTexture( SHADER_SAMPLER7, pSceneCopy );
				else if ( iSSRSteps > 0 )
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER7, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER7, TEXTURE_BLACK );

				ITexture *pSSRBlur = GetDeferredExt()->GetTexture_SSRBlur();
				if ( iSSRSteps > 0 && pSSRBlur && !pSSRBlur->IsError() )
					BindTexture( SHADER_SAMPLER8, pSSRBlur );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER8, TEXTURE_BLACK );

				if ( bHasLocalCube )
					BindTexture( SHADER_SAMPLER9, pLocalCube );

				ITexture *pPuddleRefl = GetDeferredExt()->GetTexture_PuddleRefl();
				const Vector4D &vecPuddlePlane = GetDeferredExt()->GetPuddlePlanarParams();
				const bool bHavePuddleRefl = ( pPuddleRefl != NULL && !pPuddleRefl->IsError() && vecPuddlePlane.y > 0.5f );
				if ( bHavePuddleRefl )
					BindTexture( SHADER_SAMPLER10, pPuddleRefl );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER10, TEXTURE_BLACK );

				ITexture *pSSGIDen = GetDeferredExt()->GetTexture_SSGIDenoised();
				const bool bFusedSSGI = gi.bEnabled && gi.vecParams0.x > 0.001f && gi.vecParams2.z < 0.5f
					&& pSSGIDen != NULL && !pSSGIDen->IsError() && bHaveDepthMip;
				if ( bFusedSSGI )
					BindTexture( SHADER_SAMPLER11, pSSGIDen );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER11, TEXTURE_BLACK );
			}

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
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, c3, 1, true );

			// c4: Indoor ambient fallback RGB + w = IBL mode (0 = none, 1 = SkyIBL only, 2 = live 360° EnvProbe IBL!)
			const float flRoomScale = r_deferred_reflections_room.GetFloat();
			const float flIndoorFloor = Max( ao.vecApply.y, 0.08f );
			ITexture *pEnvProbeCheck = GetDeferredExt()->IsEnvProbeValid() ? GetDeferredExt()->GetTexture_EnvIBL() : NULL;
			const bool bEnvProbeValid = ( pEnvProbeCheck != NULL && !pEnvProbeCheck->IsError() );
			ITexture *pSkyIBLCheck = GetDeferredExt()->GetTexture_SkyIBL();
			const bool bSkyIBLValid = ( pSkyIBLCheck != NULL && !pSkyIBLCheck->IsError() );
			const float c4[4] = {
				Max( ( c1[0] * 0.40f + c3[0] * 0.60f ) * flRoomScale * ( 0.65f + flIndoorFloor ), 0.004f ),
				Max( ( c1[1] * 0.40f + c3[1] * 0.60f ) * flRoomScale * ( 0.65f + flIndoorFloor ), 0.004f ),
				Max( ( c1[2] * 0.40f + c3[2] * 0.60f ) * flRoomScale * ( 0.65f + flIndoorFloor ), 0.004f ),
				bEnvProbeValid ? 2.0f : ( bSkyIBLValid ? 1.0f : 0.0f )
			};
			pShaderAPI->SetPixelShaderConstant( 4, c4, 1, true );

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

			// c14..c17: World -> Planar Puddle Reflection UV matrix; c18: (planeZ, valid, invW, invH)
			ITexture *pPuddleReflCheck = GetDeferredExt()->GetTexture_PuddleRefl();
			const Vector4D &vecPuddlePlane = GetDeferredExt()->GetPuddlePlanarParams();
			const bool bPuddleValid = ( pPuddleReflCheck != NULL && !pPuddleReflCheck->IsError() && vecPuddlePlane.y > 0.5f );
			pShaderAPI->SetPixelShaderConstant( 14, GetDeferredExt()->GetPuddleReflWorldToTexBase(), 4, true );
			const float c18[4] = {
				vecPuddlePlane.x,
				bPuddleValid ? 1.0f : 0.0f,
				vecPuddlePlane.z,
				vecPuddlePlane.w
			};
			pShaderAPI->SetPixelShaderConstant( 18, c18, 1, true );

			// c19: Fused Quarter-Res SSGI Apply (x = intensity or 0 if off/debug, yz = 1/wQuarter, 1/hQuarter, w = 0)
			ITexture *pSSGIDenC = GetDeferredExt()->GetTexture_SSGIDenoised();
			const bool bFusedSSGIC = ( iPass == 2 ) && gi.bEnabled && gi.vecParams0.x > 0.001f && gi.vecParams2.z < 0.5f
				&& pSSGIDenC != NULL && !pSSGIDenC->IsError() && bHaveDepthMip;
			const float flQW = Max( floorf( atlasInfo.x * 0.5f ), 1.0f );
			const float flQH = Max( floorf( atlasInfo.y * 0.5f ), 1.0f );
			const float c19[4] = {
				bFusedSSGIC ? gi.vecParams0.x : 0.0f,
				( atlasInfo.x > 1.0f ) ? ( 1.0f / flQW ) : ( 1.0f / 320.0f ),
				( atlasInfo.y > 1.0f ) ? ( 1.0f / flQH ) : ( 1.0f / 180.0f ),
				0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 19, c19, 1, true );
		}

		Draw();
	}
END_SHADER
