//========= HL2RPM (Phase 5) ==================================================//
//
// Purpose: Rewritten Physically-Based Point & Spot Volumetric Lighting Pass.
//          Kills the 1,500-combo VOLUME_SAMPLES/VOLUME_LOD explosion & deletes
//          _rt_VolumPrepass completely in favor of exact analytical ray-sphere
//          and ray-cone intersection + Beer-Lambert + Henyey-Greenstein Mie
//          scattering + IGN jitter + animated 3D dust/mist!
//
//=============================================================================//

#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "volumpass_point_ps30.inc"
#include "volumpass_spot_ps30.inc"

#include "tier0/memdbgon.h"

static ConVar r_deferred_volumetrics_samples( "r_deferred_volumetrics_samples", "20", FCVAR_ARCHIVE,
	"Raymarch step count for point & spot volumetric lights (10..48)", true, 10, true, 48 );
static ConVar r_deferred_volumetrics_intensity( "r_deferred_volumetrics_intensity", "1.0", FCVAR_ARCHIVE,
	"Master intensity scale for point & spot volumetric lights", true, 0.0f, true, 4.0f );
static ConVar r_deferred_volumetrics_mist( "r_deferred_volumetrics_mist", "1.0", FCVAR_ARCHIVE,
	"Animated 3D dust/mist density variation inside volumetric lamp beams (0..1.5)", true, 0.0f, true, 1.5f );

void InitParmsLightPassVolum( const lightPassParms &info, CBaseVSShader *pShader, IMaterialVar **params )
{
	if ( !PARM_DEFINED( info.iLightTypeVar ) )
		params[ info.iLightTypeVar ]->SetIntValue( DEFLIGHTTYPE_POINT );
}

void InitPassLightPassVolum( const lightPassParms &info, CBaseVSShader *pShader, IMaterialVar **params )
{
}

void DrawPassLightPassVolum( const lightPassParms &info, CBaseVSShader *pShader, IMaterialVar **params,
	IShaderShadow* pShaderShadow, IShaderDynamicAPI* pShaderAPI,
	VertexCompressionType_t vertexCompression )
{
	const bool bWorldProjection = PARM_SET( info.iWorldProjection );
	const int iLightType = PARM_INT( info.iLightTypeVar );
	const bool bPoint = ( iLightType == DEFLIGHTTYPE_POINT );

	SHADOW_STATE
	{
		pShaderShadow->SetDefaultState();
		pShaderShadow->EnableDepthTest( false );
		pShaderShadow->EnableDepthWrites( false );
		pShaderShadow->EnableAlphaWrites( false );
		pShaderShadow->EnableCulling( true );
		pShaderShadow->EnableSRGBWrite( false ); // Writes Linear FP16 into _rt_VolumAccum_0!

		pShader->EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );

		pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_hl2rpm_depth_mip (Quarter-Res Mip 2!)
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
		pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defProjDepth (fallback)
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );

		for ( int i = 0; i < FREE_LIGHT_SAMPLERS; i++ )
		{
			pShaderShadow->EnableTexture( (Sampler_t)( FIRST_LIGHT_SAMPLER + i ), true );
			pShaderShadow->EnableSRGBRead( (Sampler_t)( FIRST_LIGHT_SAMPLER + i ), false );
		}
		// FIRST_LIGHT_SAMPLER (s4) is always the NV_DST16 shadow depth map for single-light volumetric passes
		pShaderShadow->SetShadowDepthFiltering( (Sampler_t)FIRST_LIGHT_SAMPLER );

		pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

		DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
		SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, bWorldProjection ? 1 : 0 );
		SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, bWorldProjection ? 1 : 0 );
		SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

		switch ( iLightType )
		{
		case DEFLIGHTTYPE_POINT:
			{
				DECLARE_STATIC_PIXEL_SHADER( volumpass_point_ps30 );
				SET_STATIC_PIXEL_SHADER_COMBO( USEWORLDTRANSFORM, bWorldProjection ? 1 : 0 );
				SET_STATIC_PIXEL_SHADER( volumpass_point_ps30 );
			}
			break;
		case DEFLIGHTTYPE_SPOT:
			{
				DECLARE_STATIC_PIXEL_SHADER( volumpass_spot_ps30 );
				SET_STATIC_PIXEL_SHADER_COMBO( USEWORLDTRANSFORM, bWorldProjection ? 1 : 0 );
				SET_STATIC_PIXEL_SHADER( volumpass_spot_ps30 );
			}
			break;
		}
	}
	DYNAMIC_STATE
	{
		pShaderAPI->SetDefaultState();

		CDeferredExtension *pExt = GetDeferredExt();
		const volumeData_t &vData = pExt->GetVolumeData();

		Assert( pExt->GetActiveLightData() != NULL );
		Assert( pExt->GetActiveLights_NumRows() != NULL );

		const int iNumShadowedCookied = ( vData.bHasShadow && vData.bHasCookie ) ? 1 : 0;
		const int iNumShadowed = ( vData.bHasShadow && !vData.bHasCookie ) ? 1 : 0;

		DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
		SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

		switch ( iLightType )
		{
		case DEFLIGHTTYPE_POINT:
			{
				DECLARE_DYNAMIC_PIXEL_SHADER( volumpass_point_ps30 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( NUM_SHADOWED_COOKIE, iNumShadowedCookied );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( NUM_SHADOWED, iNumShadowed );
				SET_DYNAMIC_PIXEL_SHADER( volumpass_point_ps30 );
			}
			break;
		case DEFLIGHTTYPE_SPOT:
			{
				DECLARE_DYNAMIC_PIXEL_SHADER( volumpass_spot_ps30 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( NUM_SHADOWED_COOKIE, iNumShadowedCookied );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( NUM_SHADOWED, iNumShadowed );
				SET_DYNAMIC_PIXEL_SHADER( volumpass_spot_ps30 );
			}
			break;
		}

		ITexture *pDepthMip = pExt->GetTexture_DepthMip();
		const bool bHaveDepthMip = ( pDepthMip && !pDepthMip->IsError() );
		if ( bHaveDepthMip )
			pShader->BindTexture( SHADER_SAMPLER0, pDepthMip );
		else
			pShader->BindTexture( SHADER_SAMPLER0, pExt->GetTexture_Depth() );
		pShader->BindTexture( SHADER_SAMPLER1, pExt->GetTexture_Depth() );

		int iSampler = 0;
		int iShadow = vData.iSamplerOffset;
		int iCookie = vData.iSamplerOffset;

		for ( ; iSampler < ( iNumShadowedCookied * 2 ); )
		{
			ITexture *pDepth = bPoint ? pExt->GetTexture_ShadowDepth_DP( iShadow )
				: pExt->GetTexture_ShadowDepth_Proj( iShadow );

			pShader->BindTexture( (Sampler_t)( FIRST_LIGHT_SAMPLER + iSampler ), pDepth );
			pShader->BindTexture( (Sampler_t)( FIRST_LIGHT_SAMPLER + iSampler + 1 ), pExt->GetTexture_Cookie( iCookie ) );

			iSampler += 2;
			iShadow++;
			iCookie++;
		}

		for ( ; iSampler < ( iNumShadowedCookied * 2 + iNumShadowed ); )
		{
			ITexture *pDepth = bPoint ? pExt->GetTexture_ShadowDepth_DP( iShadow )
				: pExt->GetTexture_ShadowDepth_Proj( iShadow );

			pShader->BindTexture( (Sampler_t)( FIRST_LIGHT_SAMPLER + iSampler ), pDepth );

			iSampler++;
			iShadow++;
		}

		const int frustumReg = bWorldProjection ? 3 : VERTEX_SHADER_SHADER_SPECIFIC_CONST_0;
		CommitBaseDeferredConstants_Frustum( pShaderAPI, frustumReg, !bWorldProjection );
		CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );

		// c1: Depth Pyramid Atlas info (wHalf, hHalf, atlasW, atlasH) - zeroed on fallback so shader reads full-res sDepth!
		if ( bHaveDepthMip )
		{
			pShaderAPI->SetPixelShaderConstant( 1, pExt->GetDepthMipAtlasInfo().Base(), 1, true );
		}
		else
		{
			float flZeroMip[4] = { 0, 0, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 1, flZeroMip, 1, true );
		}

		// c2: Volumetric physical parameters:
		//   x = step count (12..48), y = time (animated 3D mist), z = weather-coupled scattering intensity, w = mist strength
		const weatherData_t &w = pExt->GetWeatherData();
		const float flFogBoost = w.bEnabled ? ( 1.0f + clamp( w.vecFogParams.x * 1.4f + w.vecRainParams.x * 0.6f, 0.0f, 1.5f ) ) : 1.0f;
		const float flSteps = (float)clamp( ( vData.iSamples > 0 ) ? Min( vData.iSamples, r_deferred_volumetrics_samples.GetInt() ) : r_deferred_volumetrics_samples.GetInt(), 12, 48 );
		const float flVolParams[4] = {
			flSteps,
			(float)pShaderAPI->CurrentTime(),
			r_deferred_volumetrics_intensity.GetFloat() * flFogBoost,
			r_deferred_volumetrics_mist.GetFloat()
		};
		pShaderAPI->SetPixelShaderConstant( 2, flVolParams, 1, true );

		pShaderAPI->SetPixelShaderConstant( FIRST_SHARED_LIGHTDATA_CONSTANT,
			pExt->GetActiveLightData() + vData.iDataOffset,
			vData.iNumRows );

		if ( bWorldProjection )
		{
			CommitHalfScreenTexel( pShaderAPI, 6 );
		}

		// c7..c8: Shadow atlas texel size for D3D9 half-texel alignment & cube 2-texel cross-tile guard clamp
		if ( bPoint )
			CommitShadowProjectionConstants_DPSM( pShaderAPI, 7 );
		else
			CommitShadowProjectionConstants_Proj( pShaderAPI, 7 );
	}

	pShader->Draw();
}
