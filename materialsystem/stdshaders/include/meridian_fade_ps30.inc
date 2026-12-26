#pragma once
#include "shaderlib/cshader.h"
class meridian_fade_ps30_Static_Index
{
public:
	meridian_fade_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderStaticTest_meridian_fade_ps30 1


class meridian_fade_ps30_Dynamic_Index
{
public:
	meridian_fade_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderDynamicTest_meridian_fade_ps30 1
