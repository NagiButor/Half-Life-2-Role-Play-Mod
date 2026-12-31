// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// defined $HDRTYPE && defined $HDRENABLED && !$HDRTYPE && $HDRENABLED
// defined $PIXELFOGTYPE && defined $WRITEWATERFOGTODESTALPHA && ( $PIXELFOGTYPE != 1 ) && $WRITEWATERFOGTODESTALPHA
// defined $LIGHTING_PREVIEW && defined $HDRTYPE && $LIGHTING_PREVIEW && $HDRTYPE != 0
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPTINT && $LIGHTING_PREVIEW && $FASTPATHENVMAPTINT
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPCONTRAST && $LIGHTING_PREVIEW && $FASTPATHENVMAPCONTRAST
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH
// ($FLASHLIGHT || $FLASHLIGHTSHADOWS) && $LIGHTING_PREVIEW

#pragma once
#include "shaderlib/cshader.h"
class meridian_smokecard_ps30_Static_Index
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

	meridian_smokecard_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nPAIR = 0;
#ifdef _DEBUG
		m_bPAIR = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bPAIR );
		return ( 1 * m_nPAIR ) + 0;
	}
};

#define shaderStaticTest_meridian_smokecard_ps30 psh_forgot_to_set_static_PAIR


class meridian_smokecard_ps30_Dynamic_Index
{
public:
	meridian_smokecard_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderDynamicTest_meridian_smokecard_ps30 1
