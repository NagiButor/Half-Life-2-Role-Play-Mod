//========= HL2RPM ============================================================//
//
// Purpose: WEATHER_RAIN - GPU-animated rain streaks (weather_rain_vs30/ps30).
//
//=============================================================================//

#include "deferred_includes.h"

#include "meridian_surface_air.h"
#include "meridian_particle_history.h"
#include "meridian_precip_light.h"
#include "hl2rpm_unlitfx_vs30.inc"
#include "meridian_raindrop_ps30.inc"
#include "weather_rain_vs30.inc"
#include "weather_rain_ps30.inc"
#include "meridian_glass_shelter.h"

static ConVar r_weather_rain_box( "r_weather_rain_box", "1100", 0, "Width of the rain volume around the camera (units)" );
static ConVar r_weather_rain_alpha( "r_weather_rain_alpha", "0.40", 0, "Rain streak opacity" );

BEGIN_VS_SHADER( WEATHER_RAIN, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( RESOLVED, SHADER_PARAM_TYPE_INTEGER, "0", "Draw rain onto the resolved view" )
		MERIDIAN_GLASS_PARAMS
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
		SET_FLAGS( MATERIAL_VAR_NOFOG );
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
		const bool bResolved = params[RESOLVED]->GetIntValue() != 0;
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( !bResolved );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableCulling( false );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			MERIDIAN_GLASS_SHADOW_STATE();
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER0 );
			if ( bResolved )
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );

			int nTexCoordDims[2] = { 2, 4 };
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 2, nTexCoordDims, 0 );

			DECLARE_STATIC_VERTEX_SHADER( weather_rain_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( RESOLVED, bResolved );
			SET_STATIC_VERTEX_SHADER( weather_rain_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( weather_rain_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( RESOLVED, bResolved );
			SET_STATIC_PIXEL_SHADER( weather_rain_ps30 );

			pShaderShadow->EnableSRGBWrite( true );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();

			DECLARE_DYNAMIC_VERTEX_SHADER( weather_rain_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( weather_rain_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( weather_rain_ps30 );
			MERIDIAN_GLASS_BIND();
			SET_DYNAMIC_PIXEL_SHADER( weather_rain_ps30 );

			if ( GetDeferredExt()->GetTexture_RainMap() )
				BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_RainMap() );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			// vertex constants
			const float flBox = clamp( r_weather_rain_box.GetFloat(), 400.0f, 4000.0f );
			const float flFallSpeed = 360.0f;
			// Integrate wind+fall displacement incrementally so gusting wind never causes vel * curtime whipping/teleporting!
			// Match the wrapping period to the volume and the discrete per-drop
			// speeds. A fixed 16384-unit reset teleported the whole shower.
			const float period = 32.0f * flBox;
			static float s_flLastRainTime = -1.0f;
			static float s_flRainDispX = 0.0f;
			static float s_flRainDispY = 0.0f;
			static float s_flRainDispZ = 0.0f;
			const float flNow = w.vecRainParams.w;
			if ( s_flLastRainTime < 0.0f || flNow < s_flLastRainTime || ( flNow - s_flLastRainTime ) > 1.0f )
			{
				s_flLastRainTime = flNow;
			}
			else
			{
				const float dt = flNow - s_flLastRainTime;
				s_flLastRainTime = flNow;
				s_flRainDispX = fmodf( s_flRainDispX + w.vecWind.z * flFallSpeed * dt, period );
				s_flRainDispY = fmodf( s_flRainDispY + w.vecWind.w * flFallSpeed * dt, period );
				s_flRainDispZ = fmodf( s_flRainDispZ - flFallSpeed * dt, 0.75f * period );
			}

			float vCamera[4] = { w.vecCameraParams.x, w.vecCameraParams.y, w.vecCameraParams.z, flNow };
			// vecRainMapParams.w = fraction of the drops to draw (rain intensity x density setting)
			float vRain[4] = { clamp( w.vecRainMapParams.w, 0.0f, 1.0f ), flBox, flBox * 0.75f, flFallSpeed };
			float vWind[4] = { w.vecWind.z, w.vecWind.w, 0.016f, 0.46f };
			float vDisp[4] = { s_flRainDispX, s_flRainDispY, s_flRainDispZ, 0.0f };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vCamera, 1, true );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, vRain, 1, true );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, vWind, 1, true );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, vDisp, 1, true );

			if ( bResolved )
			{
				const taaData_t &taa = GetDeferredExt()->GetTAAData();
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_4, taa.matCurW2S.Base(), 4, true );
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_8, taa.vecParams1.Base(), 1, true );
				BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );
			}

			// pixel constants
			pShaderAPI->SetPixelShaderConstant( 0, w.matRainMap.Base(), 3, true );
			float flRainMap[4] = { w.vecRainMapParams.x, w.vecRainMapParams.y, w.vecRainMapParams.z, w.bRainMapValid ? 1.0f : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 3, flRainMap, 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, w.vecSkyHorizon.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 5, w.vecSkyZenith.Base(), 1, true );
			float flLight[4] = { light.diff.x, light.diff.y, light.diff.z, w.vecLightning.w };
			pShaderAPI->SetPixelShaderConstant( 6, flLight, 1, true );
			float flAlpha[4] = { clamp( r_weather_rain_alpha.GetFloat(), 0.0f, 1.0f ), 0, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 7, flAlpha, 1, true );
		}

		Draw();
	}
END_SHADER

// PCF geometry and velocity are supplied by the particle library, including
// smooth transitions between its weak and heavy systems. This material only
// replaces the sampling of _rt_FullFrameFB by the original refract shader.
static ConVar r_weather_particle_refraction( "r_weather_particle_refraction", "1", 0,
	"Refract the current HDR scene in nearby particle rain" );

static ConVar r_weather_precip_lamps( "r_weather_precip_lamps", "1", 0,
	"Sample the map lamp field at the location of falling rain, spray and snow" );

BEGIN_VS_SHADER( DEFERRED_PCFRAIN, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( NORMALMAP, SHADER_PARAM_TYPE_TEXTURE, "", "PCF rain drop" )
		SHADER_PARAM( REFRACTAMOUNT, SHADER_PARAM_TYPE_FLOAT, "0.15", "Near drop refraction" )
		SHADER_PARAM( FIELDSCENE, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_scene_half", "Fogged HDR" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky view" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Filtered outdoor column heights" )
		SHADER_PARAM( PARTICLEGRID, SHADER_PARAM_TYPE_TEXTURE, MERIDIAN_AIR_TEXTURE, "Current-view air" )
	END_SHADER_PARAMS
	SHADER_INIT_PARAMS()
	{
		SET_FLAGS( MATERIAL_VAR_VERTEXCOLOR );
		SET_FLAGS( MATERIAL_VAR_VERTEXALPHA );
		SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
		SET_FLAGS( MATERIAL_VAR_NOCULL );
		SET_FLAGS( MATERIAL_VAR_NO_DEBUG_OVERRIDE );
		CLEAR_FLAGS( MATERIAL_VAR_ADDITIVE );
	}
	SHADER_FALLBACK
	{
		if ( !GetDeferredExt()->IsDeferredLightingEnabled() )
			return "SDK_Refract_DX90";
		return 0;
	}
	SHADER_INIT
	{
		LoadTexture( NORMALMAP );
		params[FIELDSCENE]->SetStringValue( "_rt_hl2rpm_scene_half" );
		params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		params[PARTICLEGRID]->SetStringValue( MERIDIAN_AIR_TEXTURE );
		LoadTexture( FIELDSCENE );
		LoadTexture( SKYVIEWLUT );
		LoadTexture( ROOFMAP );
		LoadTexture( PARTICLEGRID );
	}
	HL2RPM_EXTENDED_DRAW
	{
		const int stage = pShaderAPI ? pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE ) :
			DEFERRED_RENDER_STAGE_INVALID;
		if ( !pShaderShadow && ( stage != DEFERRED_RENDER_STAGE_FORWARD_ONLY || GetDeferredExt()->IsReflectionView() ||
			GetDeferredExt()->GetZScale() > 1.5f || pShaderAPI->GetPixelFogCombo() != 0 ) )
		{
			Draw( false );
			return;
		}
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableCulling( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			MarkParticleHistory( pShaderShadow, false );
			for ( int i = SHADER_SAMPLER0; i <= SHADER_SAMPLER3; ++i )
			{
				pShaderShadow->EnableTexture( (Sampler_t)i, true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)i, false );
			}
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER3 );
			EnableMeridianSurfaceAir( pShaderShadow );
			EnableMeridianPrecipLight( pShaderShadow );
			pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
			pShaderShadow->EnableSRGBWrite( true );
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_COLOR, 1, 0, 0 );
			DECLARE_STATIC_VERTEX_SHADER( hl2rpm_unlitfx_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, 1 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXALPHA, 1 );
			SET_STATIC_VERTEX_SHADER( hl2rpm_unlitfx_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_raindrop_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_raindrop_ps30 );
			DisableFog();
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( hl2rpm_unlitfx_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, 0 );
			SET_DYNAMIC_VERTEX_SHADER( hl2rpm_unlitfx_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_raindrop_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_raindrop_ps30 );
			BindTexture( SHADER_SAMPLER0, NORMALMAP );
			SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, BASETEXTURETRANSFORM );
			ITexture *depth = GetDeferredExt()->GetTexture_Depth();
			const bool useDepth = depth && !depth->IsError();
			if ( useDepth )
				BindTexture( SHADER_SAMPLER1, depth );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
			const bool refract = r_weather_particle_refraction.GetBool() && useDepth &&
				pShaderAPI->GetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_FIELD_RANGE ) > 0 &&
				params[FIELDSCENE]->IsTexture() && !params[FIELDSCENE]->GetTextureValue()->IsError();
			if ( refract )
				BindTexture( SHADER_SAMPLER2, FIELDSCENE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );
			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
			ITexture *map = GetDeferredExt()->GetTexture_RainMap();
			const bool cover = useDepth && w.bRainMapValid && map && !map->IsError();
			if ( cover )
				BindTexture( SHADER_SAMPLER3, map );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );
			BindMeridianSurfaceAir( this, pShaderAPI, true, false,
				params[SKYVIEWLUT]->GetTextureValue(), params[ROOFMAP]->GetTextureValue(), SHADER_SAMPLER12 );
			BindMeridianParticleGrid( this, pShaderAPI, params[PARTICLEGRID]->GetTextureValue() );
			BindMeridianPrecipLight( this, pShaderAPI, useDepth );
			pShaderAPI->SetPixelShaderConstant( 166, GetDeferredExt()->GetOriginBase(), 1, false );
			pShaderAPI->SetPixelShaderConstant( 167, GetDeferredExt()->GetFrustumDeltaBase(), 3, false );
			const float screen[4] = { useDepth ? 1.0f / depth->GetActualWidth() : 0.0f,
				useDepth ? 1.0f / depth->GetActualHeight() : 0.0f,
				refract ? clamp( params[REFRACTAMOUNT]->GetFloatValue() * 8.0f, 0.0f, 2.0f ) : 0.0f,
				clamp( r_weather_rain_alpha.GetFloat(), 0.0f, 1.0f ) };
			const float sky[4] = { w.vecSkyHorizon.x * 0.65f + w.vecSkyZenith.x * 0.35f,
				w.vecSkyHorizon.y * 0.65f + w.vecSkyZenith.y * 0.35f, w.vecSkyHorizon.z * 0.65f + w.vecSkyZenith.z * 0.35f, 0 };
			const float sun[4] = { light.diff.x, light.diff.y, light.diff.z, w.vecLightning.w };
			const float roof[4] = { w.vecRainMapParams.x, cover ? 1.0f : 0.0f, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 0, screen, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, sky, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, sun, 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, w.matRainMap.Base(), 3, true );
			pShaderAPI->SetPixelShaderConstant( 6, roof, 1, true );
		}
		Draw();
	}
END_SHADER
