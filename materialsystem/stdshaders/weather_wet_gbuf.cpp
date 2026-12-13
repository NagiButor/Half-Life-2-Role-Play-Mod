//========= HL2RPM (Phase 2) ==================================================//
//
// Purpose: WEATHER_WET_GBUF - Pre-lighting G-Buffer Rain Wetness & Puddles Pass.
//          Uses unused _rt_hl2rpm_scene as scratch (0 extra VRAM!), then copies
//          modified normals/roughness into _rt_defNormals.rgb and multiplies
//          porosity darkening into _rt_defAlbedo.rgb before direct lighting.
//
//=============================================================================//

#include "deferred_includes.h"
#include "lighting_helper.h"

#include "defconstruct_vs30.inc"
#include "weather_wet_gbuf_ps30.inc"

#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( WEATHER_WET_GBUF, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "0", "0=compute to scratch, 1=write normals, 2=darken albedo" )
		SHADER_PARAM( SCRATCHTEX, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_scene", "scratch RT" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[PASS]->IsDefined() )
			params[PASS]->SetIntValue( 0 );
		if ( !params[SCRATCHTEX]->IsDefined() )
			params[SCRATCHTEX]->SetStringValue( "_rt_hl2rpm_scene" );
	}

	SHADER_INIT
	{
		if ( params[PASS]->GetIntValue() > 0 && params[SCRATCHTEX]->IsDefined() )
			LoadTexture( SCRATCHTEX );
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
			pShaderShadow->EnableSRGBWrite( false );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );

			if ( iPass == 0 )
			{
				pShaderShadow->EnableAlphaWrites( true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
				pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER3 );
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
			}
			else if ( iPass == 1 )
			{
				// Preserve _rt_defNormals.a (ShadingModel + Flags)!
				pShaderShadow->EnableAlphaWrites( false );
			}
			else
			{
				// Multiply _rt_defAlbedo.rgb *= src.rgb, preserve _rt_defAlbedo.a (Material AO)!
				pShaderShadow->EnableAlphaWrites( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_ZERO, SHADER_BLEND_SRC_COLOR );
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( weather_wet_gbuf_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( weather_wet_gbuf_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( weather_wet_gbuf_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( weather_wet_gbuf_ps30 );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );

			if ( iPass == 0 )
			{
				const weatherData_t &w = GetDeferredExt()->GetWeatherData();

				BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Normals() );
				BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Material() );

				if ( GetDeferredExt()->GetTexture_RainMap() )
					BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_RainMap() );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );

				if ( GetDeferredExt()->GetTexture_WeatherMap() )
					BindTexture( SHADER_SAMPLER4, GetDeferredExt()->GetTexture_WeatherMap() );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_GREY );

				CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );
				pShaderAPI->SetPixelShaderConstant( 1, w.vecRainParams.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 2, w.matRainMap.Base(), 3, true );

				float flRainMap[4] = { w.vecRainMapParams.x, w.vecRainMapParams.y, w.vecRainMapParams.z, w.bRainMapValid ? 1.0f : 0.0f };
				pShaderAPI->SetPixelShaderConstant( 5, flRainMap, 1, true );
			}
			else
			{
				BindTexture( SHADER_SAMPLER0, SCRATCHTEX );
			}
		}

		Draw();
	}
END_SHADER
