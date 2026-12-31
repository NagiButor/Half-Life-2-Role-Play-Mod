// PCF billboard subset used by smoke. The particle manager still owns
// the sheet, simulation, clipping bounds, and the four/eight UV streams.
#include "deferred_includes.h"
#include "meridian_surface_air.h"
#include "meridian_particle_history.h"
#include "meridian_precip_light.h"
#include "cpp_shader_constant_register_map.h"
#include "meridian_smokecard_vs30.inc"
#include "meridian_smokecard_ps30.inc"
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( DEFERRED_SPRITECARD, "Meridian smoke sheets" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( DUALSEQUENCE, SHADER_PARAM_TYPE_INTEGER, "0", "Second sheet sequence" )
		SHADER_PARAM( SEQUENCE_BLEND_MODE, SHADER_PARAM_TYPE_INTEGER, "0", "0 average, 1 mask, 2 over" )
		SHADER_PARAM( ZOOMANIMATESEQ2, SHADER_PARAM_TYPE_FLOAT, "1", "Magnification of the second sequence" )
		SHADER_PARAM( MAXLUMFRAMEBLEND1, SHADER_PARAM_TYPE_INTEGER, "0", "Brighter first frame" )
		SHADER_PARAM( MAXLUMFRAMEBLEND2, SHADER_PARAM_TYPE_INTEGER, "0", "Brighter second frame" )
		SHADER_PARAM( BLENDFRAMES, SHADER_PARAM_TYPE_INTEGER, "1", "Interpolate sheet frames" )
		SHADER_PARAM( DEPTHBLEND, SHADER_PARAM_TYPE_INTEGER, "0", "Authored depth fade" )
		SHADER_PARAM( DEPTHBLENDSCALE, SHADER_PARAM_TYPE_FLOAT, "50", "Depth fade in HU" )
		SHADER_PARAM( MINSIZE, SHADER_PARAM_TYPE_FLOAT, "0", "Smallest radius to distance ratio" )
		SHADER_PARAM( MAXSIZE, SHADER_PARAM_TYPE_FLOAT, "20", "Largest radius to distance ratio" )
		SHADER_PARAM( STARTFADESIZE, SHADER_PARAM_TYPE_FLOAT, "10", "Begin near fade" )
		SHADER_PARAM( ENDFADESIZE, SHADER_PARAM_TYPE_FLOAT, "20", "End near fade" )
		SHADER_PARAM( MAXDISTANCE, SHADER_PARAM_TYPE_FLOAT, "100000", "Far cull in HU" )
		SHADER_PARAM( FARFADEINTERVAL, SHADER_PARAM_TYPE_FLOAT, "400", "Width of the far fade" )
		SHADER_PARAM( OVERBRIGHTFACTOR, SHADER_PARAM_TYPE_FLOAT, "1", "Linear light multiplier" )
		SHADER_PARAM( WEATHERFLAKE, SHADER_PARAM_TYPE_INTEGER, "0", "Diffuse ice on a weather sheet" )
		SHADER_PARAM( ADDSELF, SHADER_PARAM_TYPE_FLOAT, "0", "Strength of spray highlights" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky-view LUT" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Outdoor column heights" )
		SHADER_PARAM( PARTICLEGRID, SHADER_PARAM_TYPE_TEXTURE, MERIDIAN_AIR_TEXTURE, "Current-view air for dense smoke" )
	END_SHADER_PARAMS

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_IS_SPRITECARD );
		if ( !params[WEATHERFLAKE]->IsDefined() ) params[WEATHERFLAKE]->SetIntValue( 0 );
		if ( !params[ADDSELF]->IsDefined() ) params[ADDSELF]->SetFloatValue( 0.0f );
		SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
		if ( !params[DUALSEQUENCE]->IsDefined() ) params[DUALSEQUENCE]->SetIntValue( 0 );
		if ( !params[SEQUENCE_BLEND_MODE]->IsDefined() ) params[SEQUENCE_BLEND_MODE]->SetIntValue( 0 );
		if ( !params[ZOOMANIMATESEQ2]->IsDefined() ) params[ZOOMANIMATESEQ2]->SetFloatValue( 1.0f );
		if ( !params[MAXLUMFRAMEBLEND1]->IsDefined() ) params[MAXLUMFRAMEBLEND1]->SetIntValue( 0 );
		if ( !params[MAXLUMFRAMEBLEND2]->IsDefined() ) params[MAXLUMFRAMEBLEND2]->SetIntValue( 0 );
		if ( !params[BLENDFRAMES]->IsDefined() ) params[BLENDFRAMES]->SetIntValue( 1 );
		if ( !params[DEPTHBLEND]->IsDefined() ) params[DEPTHBLEND]->SetIntValue( 0 );
		if ( !params[DEPTHBLENDSCALE]->IsDefined() ) params[DEPTHBLENDSCALE]->SetFloatValue( 50.0f );
		if ( !params[MINSIZE]->IsDefined() ) params[MINSIZE]->SetFloatValue( 0.0f );
		if ( !params[MAXSIZE]->IsDefined() ) params[MAXSIZE]->SetFloatValue( 20.0f );
		if ( !params[STARTFADESIZE]->IsDefined() ) params[STARTFADESIZE]->SetFloatValue( 10.0f );
		if ( !params[ENDFADESIZE]->IsDefined() ) params[ENDFADESIZE]->SetFloatValue( 20.0f );
		if ( !params[MAXDISTANCE]->IsDefined() ) params[MAXDISTANCE]->SetFloatValue( 100000.0f );
		if ( !params[FARFADEINTERVAL]->IsDefined() ) params[FARFADEINTERVAL]->SetFloatValue( 400.0f );
		if ( !params[OVERBRIGHTFACTOR]->IsDefined() ) params[OVERBRIGHTFACTOR]->SetFloatValue( 1.0f );
	}

	SHADER_INIT
	{
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_VERTEX_LIT );
		LoadTexture( BASETEXTURE, TEXTUREFLAGS_SRGB );
		params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		LoadTexture( SKYVIEWLUT );
		LoadTexture( ROOFMAP );
		params[PARTICLEGRID]->SetStringValue( MERIDIAN_AIR_TEXTURE );
		LoadTexture( PARTICLEGRID );
	}

	HL2RPM_EXTENDED_DRAW
	{
		if ( pShaderAPI && !pShaderShadow )
		{
			const int pass = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE );
			if ( pass == DEFERRED_RENDER_STAGE_GBUFFER || pass == DEFERRED_RENDER_STAGE_SHADOWPASS )
			{
				Draw( false );
				return;
			}
		}
		const bool pair = params[DUALSEQUENCE]->GetIntValue() != 0;
		SHADOW_STATE
		{
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableCulling( false );
			pShaderShadow->EnableBlending( true );
			const bool additive = IS_FLAG_SET( MATERIAL_VAR_ADDITIVE );
			pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, additive ? SHADER_BLEND_ONE : SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			MarkParticleHistory( pShaderShadow, additive );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			pShaderShadow->EnableSRGBWrite( true );
			EnableMeridianSurfaceAir( pShaderShadow );
			EnableMeridianPrecipLight( pShaderShadow );
			pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
			int coords[8] = { 4, 4, 4, 2, 4, 4, 4, 4 };
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_COLOR, pair ? 8 : 4, coords, 0 );
			DECLARE_STATIC_VERTEX_SHADER( meridian_smokecard_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( PAIR, pair ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER( meridian_smokecard_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_smokecard_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PAIR, pair ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER( meridian_smokecard_ps30 );
		}
		DYNAMIC_STATE
		{
			DECLARE_DYNAMIC_VERTEX_SHADER( meridian_smokecard_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( ORIENTATION, 0 );
			SET_DYNAMIC_VERTEX_SHADER( meridian_smokecard_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_smokecard_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_smokecard_ps30 );
			BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			LoadModelViewMatrixIntoVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			LoadProjectionMatrixIntoVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3 );
			if ( pair )
			{
				const float scale = 1.0f / Max( 1.0f, params[ZOOMANIMATESEQ2]->GetFloatValue() );
				const float zoom[] = { 0.5f * ( 1.0f + scale ), scale, 0, 0 };
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_7, zoom, 1 );
			}
			const float end = params[MAXDISTANCE]->GetFloatValue();
			const float start = Max( 1.0f, end - params[FARFADEINTERVAL]->GetFloatValue() );
			const float sizes[8] = { params[MINSIZE]->GetFloatValue(), params[MAXSIZE]->GetFloatValue(),
				params[STARTFADESIZE]->GetFloatValue(), params[ENDFADESIZE]->GetFloatValue(),
				start, 1.0f / Max( end - start, 0.01f ), 0, 0 };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_8, sizes, 2 );
			LoadViewportTransformScaledIntoVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_10 );

			const bool main = GetDeferredExt() && !GetDeferredExt()->IsReflectionView() &&
				pShaderAPI->GetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SKY_SCALE ) <= 0.0f;
			ITexture *depth = main ? GetDeferredExt()->GetTexture_Depth() : NULL;
			const bool valid = depth && !depth->IsError();
			if ( valid )
				BindTexture( SHADER_SAMPLER1, depth );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
			static ConVarRef soft( "r_deferred_soft_particles" );
			static ConVarRef width( "r_deferred_soft_particles_scale" );
			const bool authored = params[DEPTHBLEND]->GetIntValue() != 0;
			const bool fade = authored || ( soft.IsValid() && soft.GetBool() );
			const float span = authored || !width.IsValid() ? params[DEPTHBLENDSCALE]->GetFloatValue() : width.GetFloat();

			ShaderViewport_t vp = {};
			pShaderAPI->GetViewports( &vp, 1 );
			const float pixel[12] = { params[OVERBRIGHTFACTOR]->GetFloatValue(), fade ? 1.0f / Max( span, 0.01f ) : 0,
				params[BLENDFRAMES]->GetIntValue() ? 1.0f : 0.0f, valid ? 1.0f : 0.0f,
				1.0f / Max( vp.m_nWidth, 1 ), 1.0f / Max( vp.m_nHeight, 1 ), 0, 0,
				params[MAXLUMFRAMEBLEND1]->GetFloatValue(), params[MAXLUMFRAMEBLEND2]->GetFloatValue(),
				params[SEQUENCE_BLEND_MODE]->GetFloatValue(), params[ADDSELF]->GetFloatValue() };
			pShaderAPI->SetPixelShaderConstant( 0, pixel, 3 );
			float ice[4] = {};
			const bool flake = params[WEATHERFLAKE]->GetIntValue() != 0;
			if ( ( flake || params[ADDSELF]->GetFloatValue() > 0.0f ) && GetDeferredExt() )
			{
				// A flake is suspended in the open, lit from both sides by
				// the overcast sky. A sample on the street under it can be
				// in deep shade. Keep nearby lamp light from the PCF tint.
				const weatherData_t &w = GetDeferredExt()->GetWeatherData();
				// Keep the glints visible in indirect light. Compress the
				// darker end of the sky response once per draw, keeping
				// black at zero and retaining the colour of a night sky.
				if ( w.bEnabled )
				{
					for ( int k = 0; k < 3; ++k )
					{
						const float sky = Max( 0.0f, 0.6f * w.vecSkyHorizon[k] + 0.4f * w.vecSkyZenith[k] );
						ice[k] = Max( sky, 0.85f * sqrtf( sky ) ) + w.vecLightning.w;
					}
				}
				ice[3] = flake ? 1.0f : 0.0f;
			}
			pShaderAPI->SetPixelShaderConstant( 3, ice, 1 );
			BindMeridianPrecipLight( this, pShaderAPI, !pair && ( flake || params[ADDSELF]->GetFloatValue() > 0.0f ) );
			BindMeridianSurfaceAir( this, pShaderAPI, true, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
				params[SKYVIEWLUT]->IsTexture() ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
				params[ROOFMAP]->IsTexture() ? params[ROOFMAP]->GetTextureValue() : NULL, SHADER_SAMPLER12, IS_FLAG_SET( MATERIAL_VAR_ADDITIVE ), true );
			BindMeridianParticleGrid( this, pShaderAPI, params[PARTICLEGRID]->IsTexture() ? params[PARTICLEGRID]->GetTextureValue() : NULL );
		}
		Draw();
	}
END_SHADER
