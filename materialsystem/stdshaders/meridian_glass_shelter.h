#ifndef MERIDIAN_GLASS_SHELTER_H
#define MERIDIAN_GLASS_SHELTER_H

// Shared by the wet G-buffer, exposure debug view and mesh fallback.
// Bind through material vars so the render queue owns its copy of the
// projection. The weather simulation is not touched on the render thread.
#define MERIDIAN_GLASS_PARAMS \
	SHADER_PARAM( GLASSHEIGHT, SHADER_PARAM_TYPE_TEXTURE, "", "Precipitation-only shelter heights" ) \
	SHADER_PARAM( GLASSPROJECTION, SHADER_PARAM_TYPE_VEC4, "[0 0 0 0]", "Window height field projection" )

#define MERIDIAN_GLASS_SHADOW_STATE() \
	do { \
		pShaderShadow->EnableTexture( SHADER_SAMPLER7, true ); \
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false ); \
	} while ( 0 )

#define MERIDIAN_GLASS_BIND() \
	do { \
		float projection[4]; \
		params[GLASSPROJECTION]->GetVecValue( projection, 4 ); \
		if ( projection[3] > 0.5f && params[GLASSHEIGHT]->IsTexture() ) \
			BindTexture( SHADER_SAMPLER7, GLASSHEIGHT ); \
		else \
		{ \
			projection[3] = 0; \
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER7, TEXTURE_BLACK ); \
		} \
		pShaderAPI->SetPixelShaderConstant( 41, projection, 1 ); \
	} while ( 0 )

#endif
