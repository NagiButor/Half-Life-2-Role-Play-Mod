//========= HL2RPM (Phase 3) ==================================================//
//
// Purpose: HL2RPM_SKY_IBL - Generates the 256x128 RGBA16F Dynamic Prefiltered
//          Sky IBL Octahedral Atlas (Levels 0..3 GGX Specular + Level 4 Diffuse).
//
//=============================================================================//

#include "deferred_includes.h"

#include "screenspace_vs30.inc"
#include "hl2rpm_sky_ibl_ps30.inc"
#include "meridian_reflect_table_ps30.inc"

extern bool HL2RPM_GetSkySeenConstants( float *pLightDir4, float *pParams4 );

BEGIN_VS_SHADER( HL2RPM_SKY_IBL, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( LEVEL, SHADER_PARAM_TYPE_INTEGER, "0", "0 = sharp sky, 1..3 = GGX prefilter, 4 = diffuse irradiance" )
		SHADER_PARAM( PROBE, SHADER_PARAM_TYPE_INTEGER, "0", "0 = procedural sky IBL, 1 = real-time 360 camera environment probe IBL" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Hillaire sky-view LUT" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[LEVEL]->IsDefined() )
			params[LEVEL]->SetIntValue( 0 );
		if ( !params[PROBE]->IsDefined() )
			params[PROBE]->SetIntValue( 0 );
		if ( !params[SKYVIEWLUT]->IsDefined() )
			params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
	}

	SHADER_INIT
	{
		if ( params[SKYVIEWLUT]->IsDefined() )
			LoadTexture( SKYVIEWLUT );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		const int iLevel = clamp( params[LEVEL]->GetIntValue(), 0, 4 );
		const int iProbe = clamp( params[PROBE]->GetIntValue(), 0, 1 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			if ( iLevel == 0 )
			{
				for ( int i = 7; i <= 9; ++i )
				{
					pShaderShadow->EnableTexture( (Sampler_t)i, true );
					pShaderShadow->EnableSRGBRead( (Sampler_t)i, true );
				}
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
			}
			if ( iProbe == 1 && iLevel == 0 )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			}
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( LEVEL, iLevel );
			SET_STATIC_PIXEL_SHADER_COMBO( PROBE, iProbe );
			SET_STATIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );

			if ( iLevel == 0 )
			{
				if ( params[SKYVIEWLUT]->IsTexture() )
					BindTexture( SHADER_SAMPLER0, SKYVIEWLUT );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

				if ( iProbe == 1 )
				{
					ITexture *pFaces = GetDeferredExt()->GetTexture_EnvFaces();
					if ( pFaces && !pFaces->IsError() )
						BindTexture( SHADER_SAMPLER1, pFaces );
					else
						pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
				}
			}
			else
			{
				ITexture *pSrc = ( iProbe == 1 ) ? GetDeferredExt()->GetTexture_EnvIBLSrc() : GetDeferredExt()->GetTexture_SkyIBLSrc();
				if ( pSrc && !pSrc->IsError() )
					BindTexture( SHADER_SAMPLER0, pSrc );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
			}

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			if ( iLevel == 0 )
			{
				const bool art = w.bEnabled && w.vecSkyArt.w != 0 && w.skyArt[0] && w.skyArt[1] && w.skyArt[2];
				for ( int i = 0; i < 3; ++i )
				{
					const Sampler_t sampler = (Sampler_t)( 7 + i );
					if ( art )
						BindTexture( sampler, w.skyArt[i] );
					else
						pShaderAPI->BindStandardTexture( sampler, TEXTURE_NORMALIZATION_CUBEMAP );
				}
				const float noArt[4] = { 0, 0, 0, 0 };
				pShaderAPI->SetPixelShaderConstant( 35, art ? w.vecSkyArt.Base() : noArt, 1, true );
				ITexture *a = GetDeferredExt()->GetTexture_CloudRaw();
				ITexture *b = GetDeferredExt()->GetTexture_CloudHistory();
				bool dome = w.bEnabled && a && b && !a->IsError() && !b->IsError()
					&& w.vecCloudCacheA.z > 0 && w.vecCloudCacheB.z > 0;
				if ( dome )
				{
					BindTexture( SHADER_SAMPLER2, a );
					BindTexture( SHADER_SAMPLER3, b );
				}
				else
				{
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );
				}
				const float zero[4] = { 0, 0, 0, 0 };
				pShaderAPI->SetPixelShaderConstant( 7, dome ? w.vecCloudCacheA.Base() : zero, 1, true );
				pShaderAPI->SetPixelShaderConstant( 8, dome ? w.vecCloudCacheB.Base() : zero, 1, true );
			}

			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();

			float c0[4] = { 0, 0, 1, 0 };
			float c1[4] = { 20.0f, 0, 0.85f, 0 };
			HL2RPM_GetSkySeenConstants( c0, c1 );
			// Force linear HDR LUT path for FP16 IBL atlas
			if ( c1[3] > 0.5f )
				c1[3] = 2.0f;
			// True daytime factor (NOT moon elevation c0[2], which stays high at night!)
			// m_flNightFactor lives in w.vecMoonDir.w (NOT w.vecSunColor.w!)
			const float flNight = w.bEnabled ? clamp( w.vecMoonDir.w, 0.0f, 1.0f ) : 0.0f;
			const float flSunZ = w.bEnabled ? w.vecSunDir.z : c0[2];
			c0[3] = ( 1.0f - flNight ) * clamp( flSunZ * 3.0f, 0.0f, 1.0f );
			// Apply weather sky brightness & balanced night scale matching procsky_atmo (avoiding 6.7x black-void double-dimming)
			const float flSkyBright = w.bEnabled ? clamp( w.vecAtmoParams.z, 0.05f, 2.0f ) : 1.0f;
			const float flNightSkyDim = 1.0f - 0.45f * flNight;
			c1[0] *= flSkyBright * flNightSkyDim;

			const float flDarkness = w.bEnabled ? clamp( w.vecCloudParams0.w, 0.0f, 1.0f ) : 0.0f;
			const float c2[4] = {
				w.bEnabled ? w.vecSkyZenith.x : light.ambh.x,
				w.bEnabled ? w.vecSkyZenith.y : light.ambh.y,
				w.bEnabled ? w.vecSkyZenith.z : light.ambh.z,
				flDarkness
			};

			const float flFogAmt = w.bEnabled ? clamp( w.vecFogParams.x * 12.0f, 0.0f, 0.65f ) : 0.0f;
			const float c3[4] = {
				w.bEnabled ? w.vecFogColor.x : light.ambh.x * 0.85f,
				w.bEnabled ? w.vecFogColor.y : light.ambh.y * 0.85f,
				w.bEnabled ? w.vecFogColor.z : light.ambh.z * 0.85f,
				flFogAmt
			};

			// Use pre-lightning sky light diffuse so transient lightning strikes never bake into IBL for 15 frames!
			const float flDiffR = w.bEnabled ? w.vecSkyLightDiff.x : ( light.bEnabled ? light.diff.x : 0.0f );
			const float flDiffG = w.bEnabled ? w.vecSkyLightDiff.y : ( light.bEnabled ? light.diff.y : 0.0f );
			const float flDiffB = w.bEnabled ? w.vecSkyLightDiff.z : ( light.bEnabled ? light.diff.z : 0.0f );
			const float flAmbLR = w.bEnabled ? ( w.vecSkyHorizon.x * 0.55f ) : light.ambl.x;
			const float flAmbLG = w.bEnabled ? ( w.vecSkyHorizon.y * 0.55f ) : light.ambl.y;
			const float flAmbLB = w.bEnabled ? ( w.vecSkyHorizon.z * 0.55f ) : light.ambl.z;

			// Ground hemisphere bounce color: subtle grounded albedo * (sky + direct sun bounce)
			const float flTileRes = ( iLevel == 0 ) ? 128.0f : 64.0f;
			const float c4[4] = {
				Max( flAmbLR * 0.45f + flDiffR * 0.05f, 0.005f ),
				Max( flAmbLG * 0.45f + flDiffG * 0.05f, 0.005f ),
				Max( flAmbLB * 0.45f + flDiffB * 0.05f, 0.005f ),
				flTileRes
			};

			// Subtle sun aureole tint in IBL (clamped, pre-lightning, gated to daytime sun, with sky desaturation in .w)
			const float flSkyDesat = w.bEnabled ? clamp( w.vecAtmoParams.y, 0.0f, 1.0f ) : 0.0f;
			const float flAureoleScale = 0.25f * ( 1.0f - flNight );
			const float c5[4] = {
				Min( flDiffR * flAureoleScale, 1.5f ),
				Min( flDiffG * flAureoleScale, 1.5f ),
				Min( flDiffB * flAureoleScale, 1.5f ),
				flSkyDesat
			};

			// Golden-hour / twilight horizon glow matching procsky_atmo so sunset puddles & glass reflect warm sunset skies!
			const float flSunAltDeg = RAD2DEG( asinf( clamp( flSunZ, -1.0f, 1.0f ) ) );
			const float flGolden = clamp( ( 10.0f - flSunAltDeg ) / 9.0f, 0.0f, 1.0f ) * clamp( ( flSunAltDeg + 2.0f ) / 3.0f, 0.0f, 1.0f );
			const float flCivil = clamp( ( flSunAltDeg + 7.0f ) / 5.0f, 0.0f, 1.0f ) * ( 1.0f - clamp( flSunAltDeg / 4.0f, 0.0f, 1.0f ) );
			const float flTwilStr = clamp( flGolden * 0.65f + flCivil * 0.55f, 0.0f, 1.0f ) * ( 1.0f - clamp( c1[1] * 0.75f, 0.0f, 0.75f ) );
			const float c6[4] = {
				flTwilStr * ( 0.45f + flDiffR * 0.28f ),
				flTwilStr * ( 0.22f + flDiffG * 0.16f ),
				flTwilStr * ( 0.10f + flDiffB * 0.08f ),
				flNight
			};

			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, c3, 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, c4, 1, true );
			pShaderAPI->SetPixelShaderConstant( 5, c5, 1, true );
			pShaderAPI->SetPixelShaderConstant( 6, c6, 1, true );
		}
		Draw();
	}
END_SHADER


// Render the off-screen fallback lights once, before water and glass.
// Relative addressing of c41..104 in a loop is lowered to hundreds of
// cmp instructions in *each* ps_3_0 material permutation by FXC.
BEGIN_VS_SHADER( MERIDIAN_REFLECT_TABLE, "" )
	BEGIN_SHADER_PARAMS
	END_SHADER_PARAMS
	SHADER_INIT_PARAMS() {}
	SHADER_INIT {}
	SHADER_FALLBACK { return 0; }
	HL2RPM_EXTENDED_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );
			DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspace_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_reflect_table_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_reflect_table_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_reflect_table_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_reflect_table_ps30 );
			const reflectLightsData_t &lights = GetDeferredExt()->GetReflectLights();
			COMPILE_TIME_ASSERT( MAX_REFLECT_LIGHTS == 16 && sizeof( reflectLight_t ) == 4 * sizeof( Vector4D ) );
			pShaderAPI->SetPixelShaderConstant( 40, lights.lights[0].posRadius.Base(), 4 * MAX_REFLECT_LIGHTS, true );
		}
		Draw();
	}
END_SHADER

#include "defconstruct_vs30.inc"

#include "meridian_probe_mix_ps30.inc"

// Small FP16 working set for the main light. Binding uses the queued
// view's immutable source atlas, never a material variable changed in flight.
BEGIN_VS_SHADER( MERIDIAN_PROBE_MIX, "" )
	BEGIN_SHADER_PARAMS
	END_SHADER_PARAMS
	SHADER_INIT_PARAMS() {}
	SHADER_INIT {}
	SHADER_FALLBACK { return 0; }
	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );
			DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspace_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_probe_mix_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_probe_mix_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_probe_mix_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_probe_mix_ps30 );
			const deferredBakeField_t &src = GetDeferredExt()->GetBakeField();
			if ( src.irradiance )
				BindTexture( SHADER_SAMPLER0, src.irradiance );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
			const float factors[] = { src.gridOrigin.w, src.gridScale.w > 0.001f ? src.gridScale.w : 0.0f, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 0, src.timeSlots.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, factors, 1, true );
		}
		Draw();
	}
END_SHADER

#include "meridian_refraction_ps30.inc"
// Refraction shares the main projection. The pre-water scene already
// contains lit materials on both sides of the plane, including caustic
// receivers outside the simplified planar lighting pass.
extern ConVar r_deferred_water_caustics;

BEGIN_VS_SHADER( MERIDIAN_REFRACTION, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PLANEZ, SHADER_PARAM_TYPE_FLOAT, "0", "Water plane height" )
		SHADER_PARAM( INSIDE, SHADER_PARAM_TYPE_INTEGER, "0", "Camera under the surface" )
	END_SHADER_PARAMS
	SHADER_INIT_PARAMS() {}
	SHADER_INIT {}
	SHADER_FALLBACK { return 0; }
	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableSRGBWrite( DEFCFG_USE_SRGB_CONVERSION != 0 );
			for ( int i = 0; i < 4; ++i )
			{
				pShaderShadow->EnableTexture( (Sampler_t)i, true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)i, i == 2 && DEFCFG_USE_SRGB_CONVERSION != 0 );
			}
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );
			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_refraction_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_refraction_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_refraction_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_refraction_ps30 );
			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Depth() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Normals() );
			BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Albedo() );
			BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_SceneCopy() );
			const float *eye = GetDeferredExt()->GetOriginBase();
			const float origin[4] = { eye[0], eye[1], eye[2], params[PLANEZ]->GetFloatValue() };
			const float water[4] = { r_deferred_water_caustics.GetFloat(),
				pShaderAPI->CurrentTime() * 0.6f, 1.0f / 48.0f, params[INSIDE]->GetIntValue() ? 1.0f : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 0, origin, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, water, 1, true );
		}
		Draw();
	}
END_SHADER
