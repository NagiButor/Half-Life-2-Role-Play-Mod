// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH

#pragma once
#include "shaderlib/cshader.h"
class weather_rain_vs30_Static_Index
{
	unsigned int m_nRESOLVED : 2;
#ifdef _DEBUG
	bool m_bRESOLVED : 1;
#endif	// _DEBUG
public:
	void SetRESOLVED( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nRESOLVED = i;
#ifdef _DEBUG
		m_bRESOLVED = true;
#endif	// _DEBUG
	}

	weather_rain_vs30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nRESOLVED = 0;
#ifdef _DEBUG
		m_bRESOLVED = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bRESOLVED );
		return ( 1 * m_nRESOLVED ) + 0;
	}
};

#define shaderStaticTest_weather_rain_vs30 vsh_forgot_to_set_static_RESOLVED


class weather_rain_vs30_Dynamic_Index
{
public:
	weather_rain_vs30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderDynamicTest_weather_rain_vs30 1

