
#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "volumpass_point_ps30.inc"

BEGIN_VS_SHADER( LIGHTING_VOLUME, "" )
	BEGIN_SHADER_PARAMS

		SHADER_PARAM( LIGHTTYPE, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( WORLDPROJECTION, SHADER_PARAM_TYPE_BOOL, "0", "" )

	END_SHADER_PARAMS

	void SetupParmsLightPass( lightPassParms &p )
	{
		p.iLightTypeVar = LIGHTTYPE;
		p.iWorldProjection = WORLDPROJECTION;
	}

	SHADER_INIT_PARAMS()
	{
		lightPassParms parms;
		SetupParmsLightPass( parms );
		InitParmsLightPassVolum( parms, this, params );
	}

	SHADER_INIT
	{
		lightPassParms parms;
		SetupParmsLightPass( parms );
		InitPassLightPassVolum( parms, this, params );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		lightPassParms parms;
		SetupParmsLightPass( parms );
		DrawPassLightPassVolum( parms, this, params, pShaderShadow, pShaderAPI, vertexCompression );
	}

END_SHADER
