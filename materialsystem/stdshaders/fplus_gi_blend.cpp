//========= HL2RPM ============================================================//
//
// Purpose: FPLUS_GI_BLEND - 1-Pass GPU .fpgi Time-of-Day Slot Blend Shader
//          Blends bracketing .fpgi RGBA16F slot atlases (+ Overcast + static
//          map lamps) into _rt_FPlusGIActive while preserving probe metadata.
//
//=============================================================================//

#include "deferred_includes.h"

#include "screenspace_vs30.inc"
#include "fplus_gi_blend_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( FPLUS_GI_BLEND, "HL2RPM Forward+ .fpgi Time-of-Day Slot Blend" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SLOT_A, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override for ToD slot A atlas" )
		SHADER_PARAM( SLOT_B, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override for ToD slot B atlas" )
		SHADER_PARAM( SLOT_OVERCAST, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override for Overcast slot atlas" )
		SHADER_PARAM( SLOT_LAMPS, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override for static map lamp SH atlas" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[ SLOT_A ]->IsDefined() ) LoadTexture( SLOT_A );
		if ( params[ SLOT_B ]->IsDefined() ) LoadTexture( SLOT_B );
		if ( params[ SLOT_OVERCAST ]->IsDefined() ) LoadTexture( SLOT_OVERCAST );
		if ( params[ SLOT_LAMPS ]->IsDefined() ) LoadTexture( SLOT_LAMPS );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableSRGBWrite( false ); // Linear RGBA16F output!
			pShaderShadow->EnableCulling( false );

			for ( int s = 0; s < 4; ++s )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + s ), true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + s ), false );
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( fplus_gi_blend_ps30 );
			SET_STATIC_PIXEL_SHADER( fplus_gi_blend_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( fplus_gi_blend_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( fplus_gi_blend_ps30 );

			CDeferredExtension *pExt = GetDeferredExt();
			const forwardPlusGIBlendData_t &bd = pExt->GetForwardPlusGIBlendData();

			// Prefer material param textures if set, else fall back to CommitForwardPlusGIBlendTextures()
			ITexture *pA = params[ SLOT_A ]->IsTexture() ? params[ SLOT_A ]->GetTextureValue() : pExt->GetTexture_FPlusGISlotA();
			ITexture *pB = params[ SLOT_B ]->IsTexture() ? params[ SLOT_B ]->GetTextureValue() : pExt->GetTexture_FPlusGISlotB();
			ITexture *pOv = params[ SLOT_OVERCAST ]->IsTexture() ? params[ SLOT_OVERCAST ]->GetTextureValue() : pExt->GetTexture_FPlusGIOvercast();
			ITexture *pLamps = params[ SLOT_LAMPS ]->IsTexture() ? params[ SLOT_LAMPS ]->GetTextureValue() : pExt->GetTexture_FPlusGIStaticLamps();

			if ( pA && !pA->IsError() ) BindTexture( SHADER_SAMPLER0, pA );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

			if ( pB && !pB->IsError() ) BindTexture( SHADER_SAMPLER1, pB );
			else if ( pA && !pA->IsError() ) BindTexture( SHADER_SAMPLER1, pA );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );

			if ( pOv && !pOv->IsError() ) BindTexture( SHADER_SAMPLER2, pOv );
			else if ( pA && !pA->IsError() ) BindTexture( SHADER_SAMPLER2, pA );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );

			const bool bHasLamps = ( pLamps && !pLamps->IsError() );
			if ( bHasLamps ) BindTexture( SHADER_SAMPLER3, pLamps );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );

			const float c0[4] = { bd.flTimeAlpha, bd.flOvercastAlpha, bd.flStaticLampScale, bd.flGIScale };
			const float c1[4] = { bd.vecSkyTint.x, bd.vecSkyTint.y, bd.vecSkyTint.z, ( bHasLamps && bd.vecSkyTint.w > 0.5f ) ? 1.0f : 0.0f };
			float w = bd.vecAtlasDims.x;
			float h = bd.vecAtlasDims.y;
			if ( w <= 1.0f && pA && !pA->IsError() )
			{
				w = (float)Max( pA->GetActualWidth(), 1 );
				h = (float)Max( pA->GetActualHeight(), 1 );
			}
			const float c2[4] = { w, h, 1.0f / Max( w, 1.0f ), 1.0f / Max( h, 1.0f ) };

			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );
		}

		Draw();
	}
END_SHADER
