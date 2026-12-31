// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH

#pragma once
#include "shaderlib/cshader.h"
class meridian_smokecard_vs30_Static_Index
{
	unsigned int m_nPAIR : 2;
#ifdef _DEBUG
	bool m_bPAIR : 1;
#endif	// _DEBUG
public:
	void SetPAIR( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nPAIR = i;
#ifdef _DEBUG
		m_bPAIR = true;
#endif	// _DEBUG
	}

	meridian_smokecard_vs30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nPAIR = 0;
#ifdef _DEBUG
		m_bPAIR = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bPAIR );
		return ( 3 * m_nPAIR ) + 0;
	}
};

#define shaderStaticTest_meridian_smokecard_vs30 vsh_forgot_to_set_static_PAIR


class meridian_smokecard_vs30_Dynamic_Index
{
	unsigned int m_nORIENTATION : 2;
#ifdef _DEBUG
	bool m_bORIENTATION : 1;
#endif	// _DEBUG
public:
	void SetORIENTATION( int i )
	{
		Assert( i >= 0 && i <= 2 );
		m_nORIENTATION = i;
#ifdef _DEBUG
		m_bORIENTATION = true;
#endif	// _DEBUG
	}

	meridian_smokecard_vs30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nORIENTATION = 0;
#ifdef _DEBUG
		m_bORIENTATION = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bORIENTATION );
		return ( 1 * m_nORIENTATION ) + 0;
	}
};

#define shaderDynamicTest_meridian_smokecard_vs30 vsh_forgot_to_set_dynamic_ORIENTATION
