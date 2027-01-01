//========= HL2RPM ============================================================//
//
// Purpose: VOLUME_SUN - raymarched volumetric sun light shafts (volumpass_sun_ps30).
//
//=============================================================================//

#include "deferred_includes.h"
#include "materialsystem/deferred_coverage.h"
#include "meridian_surface_shaft.h"

#include "defconstruct_vs30.inc"
#include "volumpass_sun_ps30.inc"
#include "meridian_shaft_ps30.inc"

static ConVar r_weather_sunshafts_distance( "r_weather_sunshafts_distance", "3500", FCVAR_ARCHIVE, "How far the sun shafts are raymarched (units)" );
void MeridianShaftRadiance( float *colour, float fade )
{
	const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
	const float night = clamp( GetDeferredExt()->GetWeatherData().vecMoonDir.w, 0.0f, 1.0f );
	colour[0] = light.diff.x * fade * ( 1.0f - 0.22f * night );
	colour[1] = light.diff.y * fade * ( 1.0f - 0.10f * night );
	colour[2] = light.diff.z * fade * ( 1.0f + 0.20f * night );
	colour[3] = 1.0f / clamp( r_weather_sunshafts_distance.GetFloat(), 500.0f, 12000.0f );
}

// HL2RPM: dust in the air under roofs (the rain map knows them): the sun through a window draws a
// visible beam in a dark room; outdoors only the weather's haze
static ConVar r_weather_sunshafts_dust( "r_weather_sunshafts_dust", "0.00023", FCVAR_ARCHIVE,
	"Sun shafts: dust in the air indoors (extinction per unit) - beams through windows", true, 0.0f, true, 0.01f );

static ConVar r_weather_sunshafts_width( "r_weather_sunshafts_width", "0.22", 0,
	"Spatial filter radius across shafts, in multiples of the original blur", true, 0.1f, true, 1.5f );
static ConVar r_weather_sunshafts_axis( "r_weather_sunshafts_axis", "0.68", 0,
	"Filter radius along sun shafts. Zero selects the old horizontal and vertical axes.", true, 0, true, 2.0f );
static ConVar r_weather_sunshafts_temporal( "r_weather_sunshafts_temporal", "1", 0, "Stratify in-scattering along the ray when temporal AA is active" );
static ConVar r_weather_sunshafts_history( "r_weather_sunshafts_history", "0.85", 0,
	"Reproject illuminated air from the last main view, per depth interval (0 = spatial only)", true, 0, true, 0.93f );
static ConVar r_weather_sunshafts_samples( "r_weather_sunshafts_samples", "0", 0,
	"Override samples per shaft interval (0 = quality preset)", true, 0, true, 4 );

static ConVar r_weather_sunshafts_debug( "r_weather_sunshafts_debug", "0", FCVAR_CHEAT,
	"Sun shafts debug: 1 = constant red (the buffer reaches the screen), 2 = indoor dust coverage (green), 3 = lit part of the samples (blue)" );

// the rain occlusion map's depth range (units): its depth bias is 2 texels in depth units
static float GetRainMapDepthRangeSun( const weatherData_t &w )
{
	return ( w.vecRainMapParams.x > 1e-9f ) ? ( 2.0f * w.vecRainMapParams.z / w.vecRainMapParams.x ) : 14000.0f;
}

BEGIN_VS_SHADER( VOLUME_SUN, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( LAYERED, SHADER_PARAM_TYPE_INTEGER, "0", "Accumulate a column of illuminated air" )
		SHADER_PARAM( SKYVISMAPWIDE, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis_wide", "Open sky around covered air" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		params[SKYVISMAPWIDE]->SetStringValue( "_rt_hl2rpm_skyvis_wide" );
	}

	SHADER_INIT
	{
		LoadTexture( SKYVISMAPWIDE );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		const bool layered = params[LAYERED]->GetIntValue() != 0;
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( layered );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // CSM shadow depth
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER1 );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // weather map
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // rain map depth (indoor dust)
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER3 );
			pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
			pShaderShadow->EnableSRGBWrite( false ); // Linear FP16 into _rt_VolumAccum_0

			// adds to whatever point/spot volumetrics are already in the buffer
			if ( !layered )
				EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( volumpass_sun_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( SLICED, layered ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER( volumpass_sun_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
			ITexture *pRainDepth = GetDeferredExt()->GetTexture_RainMap();
			const bool bRainMap = w.bRainMapValid && pRainDepth != NULL;
			const bool bHasDust = bRainMap && ( r_weather_sunshafts_dust.GetFloat() > 0.0f );

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( volumpass_sun_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_DUST, bHasDust ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( volumpass_sun_ps30 );

			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepthMip = ( pDepthMip && !pDepthMip->IsError() );
			// Stop the visible portion of a slab at the centre ray's own hit.
			// A min pyramid would let a wire or leaf stop the whole 4x4 tile.
			BindTexture( SHADER_SAMPLER0, ( bHaveDepthMip && !layered ) ? pDepthMip : GetDeferredExt()->GetTexture_Depth() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_ShadowDepth_Ortho( 0 ) );
			if ( GetDeferredExt()->GetTexture_WeatherMap() )
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_WeatherMap() );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_GREY );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );
			CommitGlobalLightForward( pShaderAPI, 1 );
			CommitShadowProjectionConstants_Ortho_Composite( pShaderAPI, SHADOW_NUM_CASCADES, 2 );

			pShaderAPI->SetPixelShaderConstant( 58, light.diff.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 59, w.vecFogParams.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 60, w.vecCloudParams0.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 61, w.vecCloudParams1.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 62, w.vecWind.Base(), 1, true );

			static const float s_flSteps[4] = { 0.0f, 8.0f, 11.0f, 14.0f };
			static ConVarRef r_weather_sunshafts( "r_weather_sunshafts" );
			const int iQuality = r_weather_sunshafts.IsValid() ? clamp( r_weather_sunshafts.GetInt(), 0, 3 ) : 2;
			const int overrideSteps = r_weather_sunshafts_samples.GetInt();
			const int stratified = overrideSteps > 0 ? overrideSteps : clamp( iQuality + 1, 2, 4 );
			const int phase = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_COVERAGE ) & 31;
			// Eight slots spread shadow tests between frames. Keep the
			// spatial pattern fixed in non-temporal/reflection views.
			const float shift = layered && phase && r_weather_sunshafts_temporal.GetBool() ?
				( ( ( phase - 1 ) * 5 ) & 7 ) * ( 1.0f / 8.0f ) : 0;
			float flParams[4] = { layered ? 8.0f * stratified : s_flSteps[iQuality], clamp( r_weather_sunshafts_distance.GetFloat(), 500.0f, 12000.0f ),
				shift, w.vecMoonDir.w };
			pShaderAPI->SetPixelShaderConstant( 63, flParams, 1, true );
			float flCloudSpace[4] = { w.vecCloudParams3.z, 0.0f, 0.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 64, flCloudSpace, 1, true );
			if ( bHaveDepthMip )
			{
				pShaderAPI->SetPixelShaderConstant( 69, GetDeferredExt()->GetDepthMipAtlasInfo().Base(), 1, true );
			}
			else
			{
				float flZeroMip[4] = { 0, 0, 0, 0 };
				pShaderAPI->SetPixelShaderConstant( 69, flZeroMip, 1, true );
			}

			// HL2RPM: gentle indoor dust under roofs (rain map depth) — active smoothly even when standing
			// in a doorway or looking into an archway/window from outside, while deeper rooms get a subtle boost.
			if ( bRainMap )
				BindTexture( SHADER_SAMPLER3, pRainDepth );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );
			pShaderAPI->SetPixelShaderConstant( 65, w.matRainMap.Base(), 3, true );
			const float flCameraSky = GetDeferredExt()->GetGIData().vecParams2.x;
			const float flIndoors = clamp( ( 0.65f - flCameraSky ) / 0.55f, 0.0f, 1.0f );
			const float flDustScale = 0.18f + 0.42f * flIndoors;
			// (covered = something more than 24 units above the point, in the map's depth units)
			float flDust[4] = { 24.0f / GetRainMapDepthRangeSun( w ) + w.vecRainMapParams.x, r_weather_sunshafts_dust.GetFloat() * flDustScale,
				bRainMap ? 1.0f : 0.0f, (float)r_weather_sunshafts_debug.GetInt() };
			// Only the published disk is complete during a staggered sky
			// update. Match its old projection, just as in deferred_ssao.
			const ssaoData_t &ao = GetDeferredExt()->GetSSAOData();
			const bool wide = bHasDust && ao.bEnabled && ao.vecApply.x > 0.5f &&
				params[SKYVISMAPWIDE]->IsTexture() && !params[SKYVISMAPWIDE]->GetTextureValue()->IsError();
			float disk[4] = {};
			if ( wide )
			{
				BindTexture( SHADER_SAMPLER4, SKYVISMAPWIDE );
				disk[0] = ao.vecSkyOffset.x;
				disk[1] = ao.vecSkyOffset.y;
				disk[2] = ao.vecSkyOffset.z;
				disk[3] = GetRainMapDepthRangeSun( w );
			}
			else
			{
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_BLACK );
				// If SkyVis is off, use the existing smoothed hemisphere
				// estimate. A rain map alone counts every porch as a room.
				flDust[1] *= 1.0f - 0.94f * SimpleSplineRemapValClamped( flCameraSky, 0.10f, 0.56f, 0.0f, 1.0f );
			}
			pShaderAPI->SetPixelShaderConstant( 68, flDust, 1, true );
			pShaderAPI->SetPixelShaderConstant( 70, disk, 1, true );
		}

		Draw();
	}
END_SHADER


// Passes 0/1 filter the depth intervals horizontally/vertically. Pass 2
// adds only the illuminated air between the camera and each scene pixel.
BEGIN_VS_SHADER( MERIDIAN_SHAFT, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SHAFTPASS, SHADER_PARAM_TYPE_INTEGER, "0", "0 = horizontal, 1 = vertical, 2 = resolve" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS() {}
	SHADER_INIT {}
	SHADER_FALLBACK { return 0; }

	HL2RPM_EXTENDED_DRAW
	{
		const int pass = params[SHAFTPASS]->GetIntValue();
		const bool resolve = pass == 2;
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( !resolve );
			pShaderShadow->EnableSRGBWrite( resolve );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, !resolve );
			if ( resolve )
				EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );
			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_shaft_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( RESOLVE, resolve ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER( meridian_shaft_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_shaft_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_shaft_ps30 );
			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			const Vector4D &frame = GetDeferredExt()->GetShaftFrame();
			const int target = frame.x > 1.0f ? 4 : 0;
			const int source = pass == 1 ? 2 : target;
			ITexture *nearField = GetDeferredExt()->GetTexture_ShaftLayer( source );
			BindTexture( SHADER_SAMPLER0, nearField );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_ShaftLayer( source + 1 ) );
			float scale[4] = {};
			if ( resolve )
			{
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Depth() );
				float colour[4];
				MeridianShaftRadiance( colour, 1.0f );
				scale[0] = colour[3];
				pShaderAPI->SetPixelShaderConstant( 1, colour, 1, true );
			}
			else
			{
				// In texture space rays intersect at the homogeneous projection
				// of the sun. Avoid dividing by w (sun at the side of the view).
				const Vector4D &dir = GetDeferredExt()->GetLightData_Global().vecLight;
				const float *mat = GetDeferredExt()->GetMainViewToScreenTexBase();
				auto project = [&]( int row )
				{
					const float *m = mat + row * 4;
					return dir.x * m[0] + dir.y * m[1] + dir.z * m[2];
				};
				const float x = (float)Max( 1, nearField->GetActualWidth() );
				const float y = (float)Max( 1, nearField->GetActualHeight() );
				const float axis = r_weather_sunshafts_axis.GetFloat();
				const float width = r_weather_sunshafts_width.GetFloat();
				const float radius = ( !pass && axis > 0 ) ? axis : width;
				scale[0] = radius / x;
				scale[1] = radius / y;
				scale[2] = (float)pass;
				const float direction[4] = { x * project( 0 ), y * project( 1 ), x * project( 3 ), y * project( 3 ) };
				const float fallback[4] = { 1, 0, 0, 0 };
				pShaderAPI->SetPixelShaderConstant( 2, axis > 0 ? direction : fallback, 1, true );

				// Read the previous pair only during the last spatial filter.
				// Neither history sampler aliases the active MRTs.
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_ShaftLayer( 4 - target ) );
				BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_ShaftLayer( 5 - target ) );
				scale[3] = pass == 1 ? r_weather_sunshafts_history.GetFloat() * frame.y : 0.0f;
				if ( scale[3] > 0.0f )
				{
					const VMatrix &prev = GetDeferredExt()->GetPreviousShaftMatrix();
					float rows[3][4];
					for ( int row = 0; row < 3; ++row )
					{
						const float *p = prev[row == 2 ? 3 : row];
						const float bias = row < 2 ? frame[row + 2] : 0.0f;
						for ( int k = 0; k < 4; ++k )
							rows[row][k] = p[k] + prev[3][k] * bias;
					}
					pShaderAPI->SetPixelShaderConstant( 3, rows[0], 3, true );
					const float history[4] = { x, y, clamp( r_weather_sunshafts_distance.GetFloat(), 500.0f, 12000.0f ),
						fabsf( rows[0][3] ) + fabsf( rows[1][3] ) + fabsf( rows[2][3] ) < 0.0001f ? 1.0f : 0.0f };
					pShaderAPI->SetPixelShaderConstant( 6, history, 1, true );
				}
			}
			pShaderAPI->SetPixelShaderConstant( 0, scale, 1, true );
		}
		Draw();
	}
END_SHADER
