// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// defined $HDRTYPE && defined $HDRENABLED && !$HDRTYPE && $HDRENABLED
// defined $PIXELFOGTYPE && defined $WRITEWATERFOGTODESTALPHA && ( $PIXELFOGTYPE != 1 ) && $WRITEWATERFOGTODESTALPHA
// defined $LIGHTING_PREVIEW && defined $HDRTYPE && $LIGHTING_PREVIEW && $HDRTYPE != 0
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPTINT && $LIGHTING_PREVIEW && $FASTPATHENVMAPTINT
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPCONTRAST && $LIGHTING_PREVIEW && $FASTPATHENVMAPCONTRAST
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH
// ($FLASHLIGHT || $FLASHLIGHTSHADOWS) && $LIGHTING_PREVIEW
// !$MODEL && $MORPHING_VTEX
// !$MODEL && $COMPRESSED_VERTS
// !$MODEL && $SKINNING
// !$MODEL && $MORPHING_VTEX

#pragma once
#include "shaderlib/cshader.h"
class volumpass_sun_ps30_Static_Index
{
	unsigned int m_nSLICED : 2;
#ifdef _DEBUG
	bool m_bSLICED : 1;
#endif	// _DEBUG
public:
	void SetSLICED( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nSLICED = i;
#ifdef _DEBUG
		m_bSLICED = true;
#endif	// _DEBUG
	}

	volumpass_sun_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nSLICED = 0;
#ifdef _DEBUG
		m_bSLICED = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bSLICED );
		return ( 2 * m_nSLICED ) + 0;
	}
};

#define shaderStaticTest_volumpass_sun_ps30 psh_forgot_to_set_static_SLICED


class volumpass_sun_ps30_Dynamic_Index
{
	unsigned int m_nHAS_DUST : 2;
#ifdef _DEBUG
	bool m_bHAS_DUST : 1;
#endif	// _DEBUG
public:
	void SetHAS_DUST( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_DUST = i;
#ifdef _DEBUG
		m_bHAS_DUST = true;
#endif	// _DEBUG
	}

	volumpass_sun_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nHAS_DUST = 0;
#ifdef _DEBUG
		m_bHAS_DUST = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bHAS_DUST );
		return ( 1 * m_nHAS_DUST ) + 0;
	}
};

#define shaderDynamicTest_volumpass_sun_ps30 psh_forgot_to_set_dynamic_HAS_DUST

