//========= HL2RPM ============================================================//
//
// Purpose: WEATHER_POST - wet surfaces, puddles, height fog and atmospheric
//          aerial perspective (weather_post_ps30).
//
//=============================================================================//

#include "deferred_includes.h"
#include "lighting_helper.h"

#include "defconstruct_vs30.inc"
#include "weather_post_ps30.inc"
#include "meridian_glass_shelter.h"

#include "meridian_atmosphere.h"
#include "meridian_surface_air.h"

BEGIN_VS_SHADER( WEATHER_POST, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "the sky-view LUT of the procedural sky" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Filtered outdoor column heights" )
		SHADER_PARAM( MAPFOG, SHADER_PARAM_TYPE_INTEGER, "0", "Use authored Source range fog" )
		SHADER_PARAM( MAPCOLOR, SHADER_PARAM_TYPE_VEC4, "[0 0 0 0]", "World fog radiance + cap" )
		SHADER_PARAM( MAPSKY, SHADER_PARAM_TYPE_VEC4, "[0 0 0 0]", "3D sky fog radiance + cap" )
		SHADER_PARAM( MAPSPANS, SHADER_PARAM_TYPE_VEC4, "[0 0 0 0]", "World/sky fog intervals" )
		MERIDIAN_GLASS_PARAMS
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[SKYVIEWLUT]->IsDefined() )
			params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
	}

	SHADER_INIT
	{
		if ( !params[ROOFMAP]->IsDefined() )
			params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		LoadTexture( ROOFMAP );
		if ( params[SKYVIEWLUT]->IsDefined() )
			LoadTexture( SKYVIEWLUT );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER5, true );	// HL2RPM: procedural sky-view LUT (aerial perspective)
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER6, true );	// HL2RPM: half-res SSAO + SkyVisibility (indoor fog mask)
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );
			MERIDIAN_GLASS_SHADOW_STATE();

			// result = src.rgb + dest * src.a
			EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_SRC_ALPHA );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( weather_post_ps30 );
			SET_STATIC_PIXEL_SHADER( weather_post_ps30 );

			pShaderShadow->EnableSRGBWrite( true );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
			const ssaoData_t &ao = GetDeferredExt()->GetSSAOData();
			const giData_t &gi = GetDeferredExt()->GetGIData();

			const bool mapFog = params[MAPFOG]->GetIntValue() != 0;
			const bool bDebug = !mapFog && w.vecDebug.x > 0.5f;

			const float flCamSky = WPClamp01( gi.vecParams2.x );
			// Precompute sun alt for HAS_TWILIGHT dynamic combo
			Vector vecSunDirEarly = w.bEnabled ? w.vecSunDir.AsVector3D() : ( w.bEnabled ? w.vecSkyLightDir.AsVector3D() : light.vecLight.AsVector3D() );
			if ( vecSunDirEarly.LengthSqr() > 1e-8f )
				vecSunDirEarly.NormalizeInPlace();
			else
				vecSunDirEarly.Init( 0.0f, 0.0f, 1.0f );
			const float flSunAltEarly = RAD2DEG( asinf( clamp( vecSunDirEarly.z, -1.0f, 1.0f ) ) );
			const bool bTwilightEarly = ( flSunAltEarly > -8.0f && flSunAltEarly < 10.0f );
			const bool bHDRScene = GetDeferredExt()->IsHDRSceneActive() && !GetDeferredExt()->IsReflectionView();
			// When flCamSky >= 0.565, camSky*0.85 >= 0.48 -> outdoorMask == 1.0 identically (skips sNormals + sSSAO!)
			const bool bCameraOutdoor = !mapFog && !bDebug && ( flCamSky >= 0.565f );

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( weather_post_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( MAP_FOG, mapFog ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( DEBUGVIEW, bDebug ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( CAMERA_OUTDOOR, bCameraOutdoor ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_TWILIGHT, ( !mapFog && !bDebug && bTwilightEarly ) ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( IS_HDR, ( !mapFog && !bDebug && bHDRScene ) ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( weather_post_ps30 );

			// Always bind sNormals so CAMERA_OUTDOOR == 1 can detect 16x 3D skybox pixels beyond 4000u (0 reads <= 4000u)
			BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Normals() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );
			if ( bDebug )
				MERIDIAN_GLASS_BIND();
			if ( bDebug && GetDeferredExt()->GetTexture_RainMap() )
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_RainMap() );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			if ( mapFog )
			{
				float map[12];
				params[MAPCOLOR]->GetVecValue( map, 4 );
				params[MAPSKY]->GetVecValue( map + 4, 4 );
				params[MAPSPANS]->GetVecValue( map + 8, 4 );
				pShaderAPI->SetPixelShaderConstant( 34, map, 3, true );
			}
			else
			{
				CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );
				pShaderAPI->SetPixelShaderConstant( 8, w.matRainMap.Base(), 3, true );

				float flRainMap[4] = { w.vecRainMapParams.x, w.vecRainMapParams.y, w.vecRainMapParams.z, w.bRainMapValid ? 1.0f : 0.0f };
				pShaderAPI->SetPixelShaderConstant( 11, flRainMap, 1, true );

				const bool bSkyView = light.bEnabled && params[SKYVIEWLUT]->IsTexture();
				if ( bSkyView )
					BindTexture( SHADER_SAMPLER5, SKYVIEWLUT );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_BLACK );

				ITexture *pSSAO = GetDeferredExt()->GetTexture_SSAO();
				// Require SkyVis active (ao.vecApply.x > 0.5) so r_deferred_skyvis 0 doesn't read 1.0 indoors!
				const bool bAO = ao.bEnabled && pSSAO != NULL && ao.vecApply.w > 0.0f && ao.vecApply.x > 0.5f;
				if ( bAO )
					BindTexture( SHADER_SAMPLER6, pSSAO );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER6, TEXTURE_WHITE );

				if ( !bCameraOutdoor && !bDebug )
				{
					const bool valid = bAO && w.bRainMapValid && params[ROOFMAP]->IsTexture()
						&& !params[ROOFMAP]->GetTextureValue()->IsError();
					if ( valid )
						BindTexture( SHADER_SAMPLER3, ROOFMAP );
					else
						pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );
					const float range = w.vecRainMapParams.x > 1e-9f ?
						2.0f * w.vecRainMapParams.z / w.vecRainMapParams.x : 14000.0f;
					const float roof[4] = { ao.vecSkyOffset.x, ao.vecSkyOffset.y,
						ao.vecSkyOffset.z, valid ? range : 0.0f };
					pShaderAPI->SetPixelShaderConstant( 14, roof, 1, true );
				}
				SetMeridianAtmosphere( pShaderAPI, 0, bSkyView, bAO );
			}
		}

		Draw();
	}
END_SHADER

#include "meridian_particle_air_ps30.inc"
BEGIN_VS_SHADER( MERIDIAN_PARTICLE_AIR, "View-dependent scattering for overlapping billboards" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky view" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Outdoor column heights" )
	END_SHADER_PARAMS
	SHADER_INIT_PARAMS()
	{
		params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
	}
	SHADER_INIT
	{
		LoadTexture( SKYVIEWLUT );
		LoadTexture( ROOFMAP );
	}
	SHADER_FALLBACK
	{
		return 0;
	}
	HL2RPM_EXTENDED_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableBlending( false );
			pShaderShadow->EnableSRGBWrite( false );
			EnableMeridianSurfaceAir( pShaderShadow );
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );
			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_particle_air_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_particle_air_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_particle_air_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_particle_air_ps30 );
			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			BindMeridianSurfaceAir( this, pShaderAPI, true, false,
				params[SKYVIEWLUT]->GetTextureValue(), params[ROOFMAP]->GetTextureValue(),
				SHADER_SAMPLER12, false, true );
			SetMeridianParticleDimensions( pShaderAPI, true );
		}
		Draw();
	}
END_SHADER
