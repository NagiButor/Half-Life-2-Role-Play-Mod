#pragma once
#include "shaderlib/cshader.h"
class meridian_window_ps30_Static_Index
{
	unsigned int m_nDEPTHPASS : 2;
#ifdef _DEBUG
	bool m_bDEPTHPASS : 1;
#endif	// _DEBUG
public:
	void SetDEPTHPASS( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDEPTHPASS = i;
#ifdef _DEBUG
		m_bDEPTHPASS = true;
#endif	// _DEBUG
	}

	meridian_window_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nDEPTHPASS = 0;
#ifdef _DEBUG
		m_bDEPTHPASS = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bDEPTHPASS );
		return ( 1 * m_nDEPTHPASS ) + 0;
	}
};

#define shaderStaticTest_meridian_window_ps30 psh_forgot_to_set_static_DEPTHPASS


class meridian_window_ps30_Dynamic_Index
{
public:
	meridian_window_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderDynamicTest_meridian_window_ps30 1
