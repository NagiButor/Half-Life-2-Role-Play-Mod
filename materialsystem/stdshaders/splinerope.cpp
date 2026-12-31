//===== Copyright © 1996-2008, Valve Corporation, All rights reserved. ======//

#include "BaseVSShader.h"
#include "IDeferredExt.h"
#include "renderparm.h"
#include "convar.h"
#include "meridian_surface_air.h"

#include "SDK_splinerope_ps20.inc"
#include "SDK_splinerope_ps20b.inc"
#include "SDK_splinerope_vs20.inc"
#include "meridian_cable_vs30.inc"
#include "meridian_cable_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar rope_min_pixel_diameter( "rope_min_pixel_diameter", "2.0", FCVAR_CHEAT );

DEFINE_FALLBACK_SHADER( SDK_Cable, SDK_Cable_DX9 )

BEGIN_VS_SHADER( SDK_Cable_DX9, "Help for SplineRope" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SHADERSRGBREAD360, SHADER_PARAM_TYPE_BOOL, "0", "Simulate srgb read in shader code")
		SHADER_PARAM( SHADOWDEPTH, SHADER_PARAM_TYPE_INTEGER, "0", "writing to a shadow depth buffer" )
		SHADER_PARAM( BUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "cable/cablenormalmap", "normal map" )
		SHADER_PARAM( SURFACEAIR, SHADER_PARAM_TYPE_BOOL, "0", "SM3 colour pass snapshot" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky-view LUT" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Filtered outdoor column heights" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		// srgb read 360
		InitIntParam( SHADERSRGBREAD360, params, 0 );
		InitIntParam( SHADOWDEPTH, params, 0 );
		if ( !params[BUMPMAP]->IsDefined() )
		{
			params[BUMPMAP]->SetStringValue( "cable/cablenormalmap" );
		}
		SET_FLAGS2( MATERIAL_VAR2_IS_SPRITECARD );  // What's this for?
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_INIT
	{
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_VERTEX_LIT );
		LoadTexture( BASETEXTURE );
		LoadBumpMap( BUMPMAP );
		// Freeze the shader choice across shadow-state and dynamic-state calls.
		const bool air = !params[SHADOWDEPTH]->GetIntValue() && !IsX360()
			&& g_pHardwareConfig->SupportsShaderModel_3_0()
			&& GetDeferredExt() && GetDeferredExt()->IsDeferredLightingEnabled();
		params[SURFACEAIR]->SetIntValue( air ? 1 : 0 );
		if ( air )
		{
			params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
			params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
			LoadTexture( SKYVIEWLUT );
			LoadTexture( ROOFMAP );
		}
	}

	SHADER_DRAW
	{
		// Skip deferred G-buffer / decal / shadow passes so opaque ropes never stamp stencil 0x01 or HW Z with zero RT1 depth
		if ( ( pShaderShadow == NULL ) && ( pShaderAPI != NULL ) && GetDeferredExt() && GetDeferredExt()->IsDeferredLightingEnabled() )
		{
			const int iStage = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE );
			if ( iStage == DEFERRED_RENDER_STAGE_GBUFFER || iStage == DEFERRED_RENDER_STAGE_GBUFFER_DECALS || iStage == DEFERRED_RENDER_STAGE_SHADOWPASS )
			{
				Draw( false );
				return;
			}
		}
		bool bShaderSrgbRead = ( IsX360() && params[SHADERSRGBREAD360]->GetIntValue() );
		bool bShadowDepth = ( params[SHADOWDEPTH]->GetIntValue() != 0 );
		const bool air = params[SURFACEAIR]->GetIntValue() != 0;

#ifdef MAPBASE
		BlendType_t nBlendType = EvaluateBlendRequirements( BASETEXTURE, true );
		bool bFullyOpaque = (nBlendType != BT_BLENDADD) && (nBlendType != BT_BLEND) && !IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ); //dest alpha is free for special use
#else
		bool bFullyOpaque = true;
#endif

		SHADOW_STATE
		{
			// draw back-facing because of yaw spin
			pShaderShadow->EnableCulling( false );

			if ( bShadowDepth )
			{
				// don't write color and alpha since we only interested in depth for shadow maps.
				pShaderShadow->EnableColorWrites( false );
				pShaderShadow->EnableAlphaWrites( false );

				// polyoffset for shadow maps.
				pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_SHADOW_BIAS );
			}
			else
			{
#ifdef MAPBASE
				if (IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ))
				{
					pShaderShadow->EnableDepthWrites( false );
					pShaderShadow->EnableBlending( true );
					pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
				}

				pShaderShadow->EnableAlphaTest( IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) );
#endif

				// Screen coverage is source alpha. Keep the scene alpha intact.
				if ( air )
				{
					// A chain has a cutout texture. Its filtered alpha and
					// the analytic line coverage multiply in the shader.
					// A second threshold would discard thin links entirely.
					pShaderShadow->EnableAlphaTest( false );
					pShaderShadow->EnableBlending( true );
					pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
				}
				pShaderShadow->EnableAlphaWrites( bFullyOpaque && !air );

				// base texture
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, !bShaderSrgbRead );

				// normal map
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );

				pShaderShadow->EnableSRGBWrite( true );

				FogToFogColor();
			}

			static int s_TexCoordSize[]={	4,			// (worldspace xyz) (radius (diameter?) of spline at this point) for first control point
											4,			// (worldspace xyz) (radius of spline at this point) for second control point
											4,			// (worldspace xyz) (radius of spline at this point) for third control point
											4,			// (worldspace xyz) (radius of spline at this point) for fourth control point
			};

			unsigned int flags = VERTEX_POSITION | VERTEX_COLOR;

			int numTexCoords = 4;
			pShaderShadow->VertexShaderVertexFormat( flags, numTexCoords, s_TexCoordSize, 0 );

			if ( air )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER11, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER11, false );
				DECLARE_STATIC_VERTEX_SHADER( meridian_cable_vs30 );
				SET_STATIC_VERTEX_SHADER( meridian_cable_vs30 );
				DECLARE_STATIC_PIXEL_SHADER( meridian_cable_ps30 );
				SET_STATIC_PIXEL_SHADER( meridian_cable_ps30 );
			}
			else
			{
				DECLARE_STATIC_VERTEX_SHADER( sdk_splinerope_vs20 );
				SET_STATIC_VERTEX_SHADER( sdk_splinerope_vs20 );

				if( g_pHardwareConfig->SupportsPixelShaders_2_b() )
				{
					DECLARE_STATIC_PIXEL_SHADER( sdk_splinerope_ps20b );
					SET_STATIC_PIXEL_SHADER_COMBO( SHADER_SRGB_READ, bShaderSrgbRead );
					SET_STATIC_PIXEL_SHADER_COMBO( SHADOWDEPTH, bShadowDepth );
					SET_STATIC_PIXEL_SHADER( sdk_splinerope_ps20b );
				}
				else
				{
					DECLARE_STATIC_PIXEL_SHADER( sdk_splinerope_ps20 );
					SET_STATIC_PIXEL_SHADER_COMBO( SHADER_SRGB_READ, bShaderSrgbRead );
					SET_STATIC_PIXEL_SHADER_COMBO( SHADOWDEPTH, bShadowDepth );
					SET_STATIC_PIXEL_SHADER( sdk_splinerope_ps20 );
				}
			}
		}
		DYNAMIC_STATE
		{
			// We need these only when screen-orienting, which we are always in this shader.
			LoadModelViewMatrixIntoVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			LoadProjectionMatrixIntoVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3 );

			// Get viewport and render target dimensions and set shader constant to do a 2D mad
			ShaderViewport_t viewport;
			pShaderAPI->GetViewports( &viewport, 1 );

			float c7[4]={ 0.0f, 0.0f, 0.0f, 0.0f };
			if ( air )
			{
				c7[1] = 2.0f / ( float )Max( viewport.m_nWidth, 1 );
				c7[0] = c7[1] * Max( rope_min_pixel_diameter.GetFloat(), 1.0f );
			}
			else if ( !g_pHardwareConfig->IsAAEnabled() )
			{
				float flMinPixelDiameter = 2.0f * rope_min_pixel_diameter.GetFloat() / ( float )Max( viewport.m_nWidth, 1 );
				c7[0]= c7[1] = c7[2] = c7[3] = flMinPixelDiameter;
			}
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_7, c7, 1 );

			// bind base texture
			BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );

			// normal map
			BindTexture( SHADER_SAMPLER1, BUMPMAP );

			if ( !bShadowDepth )
			{
				pShaderAPI->SetPixelShaderFogParams( 0 );

				float vEyePos[4];
				pShaderAPI->GetWorldSpaceCameraPosition( vEyePos );
				vEyePos[3] = 0.0f;
				pShaderAPI->SetPixelShaderConstant( 1, vEyePos, 1 );
			}

			if ( air )
			{
				const float controls[4] = { (float)pShaderAPI->GetPixelFogCombo(),
					( IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) || IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) )
						? 1.0f : 0.0f, 0, 0 };
				pShaderAPI->SetPixelShaderConstant( 2, controls, 1, false );
				BindMeridianSurfaceAir( this, pShaderAPI, true, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
					params[SKYVIEWLUT]->IsTexture() ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
					params[ROOFMAP]->IsTexture() ? params[ROOFMAP]->GetTextureValue() : NULL );
				DECLARE_DYNAMIC_VERTEX_SHADER( meridian_cable_vs30 );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, pShaderAPI->GetPixelFogCombo() );
				SET_DYNAMIC_VERTEX_SHADER( meridian_cable_vs30 );
				DECLARE_DYNAMIC_PIXEL_SHADER( meridian_cable_ps30 );
				SET_DYNAMIC_PIXEL_SHADER( meridian_cable_ps30 );
			}
			else
			{
				DECLARE_DYNAMIC_VERTEX_SHADER( sdk_splinerope_vs20 );
				SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, pShaderAPI->GetSceneFogMode() == MATERIAL_FOG_LINEAR_BELOW_FOG_Z );
				SET_DYNAMIC_VERTEX_SHADER( sdk_splinerope_vs20 );

				if ( g_pHardwareConfig->SupportsPixelShaders_2_b() )
				{
					DECLARE_DYNAMIC_PIXEL_SHADER( sdk_splinerope_ps20b );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( WRITE_DEPTH_TO_DESTALPHA, bFullyOpaque && pShaderAPI->ShouldWriteDepthToDestAlpha() );
					//SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetSceneFogMode() == MATERIAL_FOG_LINEAR_BELOW_FOG_Z );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
					SET_DYNAMIC_PIXEL_SHADER( sdk_splinerope_ps20b );
				}
				else
				{
					DECLARE_DYNAMIC_PIXEL_SHADER( sdk_splinerope_ps20 );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( WRITE_DEPTH_TO_DESTALPHA, 0 );
					//SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetSceneFogMode() == MATERIAL_FOG_LINEAR_BELOW_FOG_Z );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
					SET_DYNAMIC_PIXEL_SHADER( sdk_splinerope_ps20 );
				}
			}
		}
		Draw( );
	}
END_SHADER
