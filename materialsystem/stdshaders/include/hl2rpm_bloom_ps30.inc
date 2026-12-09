// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// ($PASS != 0) && ($IS_HDR || $HAS_VOL_BLEND)
// !$IS_HDR && $HAS_VOL_BLEND
// defined $HDRTYPE && defined $HDRENABLED && !$HDRTYPE && $HDRENABLED
// defined $PIXELFOGTYPE && defined $WRITEWATERFOGTODESTALPHA && ( $PIXELFOGTYPE != 1 ) && $WRITEWATERFOGTODESTALPHA
// defined $LIGHTING_PREVIEW && defined $HDRTYPE && $LIGHTING_PREVIEW && $HDRTYPE != 0
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPTINT && $LIGHTING_PREVIEW && $FASTPATHENVMAPTINT
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPCONTRAST && $LIGHTING_PREVIEW && $FASTPATHENVMAPCONTRAST
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH
// ($FLASHLIGHT || $FLASHLIGHTSHADOWS) && $LIGHTING_PREVIEW

#pragma once
#include "shaderlib/cshader.h"
class hl2rpm_bloom_ps30_Static_Index
{
	unsigned int m_nPASS : 2;
#ifdef _DEBUG
	bool m_bPASS : 1;
#endif	// _DEBUG
public:
	void SetPASS( int i )
	{
		Assert( i >= 0 && i <= 2 );
		m_nPASS = i;
#ifdef _DEBUG
		m_bPASS = true;
#endif	// _DEBUG
	}

	hl2rpm_bloom_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nPASS = 0;
#ifdef _DEBUG
		m_bPASS = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bPASS );
		return ( 4 * m_nPASS ) + 0;
	}
};

#define shaderStaticTest_hl2rpm_bloom_ps30 psh_forgot_to_set_static_PASS


class hl2rpm_bloom_ps30_Dynamic_Index
{
	unsigned int m_nIS_HDR : 2;
	unsigned int m_nHAS_VOL_BLEND : 2;
#ifdef _DEBUG
	bool m_bIS_HDR : 1;
	bool m_bHAS_VOL_BLEND : 1;
#endif	// _DEBUG
public:
	void SetIS_HDR( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nIS_HDR = i;
#ifdef _DEBUG
		m_bIS_HDR = true;
#endif	// _DEBUG
	}

	void SetHAS_VOL_BLEND( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_VOL_BLEND = i;
#ifdef _DEBUG
		m_bHAS_VOL_BLEND = true;
#endif	// _DEBUG
	}

	hl2rpm_bloom_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nIS_HDR = 0;
		m_nHAS_VOL_BLEND = 0;
#ifdef _DEBUG
		m_bIS_HDR = false;
		m_bHAS_VOL_BLEND = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bIS_HDR && m_bHAS_VOL_BLEND );
		AssertMsg( !( !m_nIS_HDR && m_nHAS_VOL_BLEND ), "Invalid combo combination ( !IS_HDR && HAS_VOL_BLEND )" );
		return ( 1 * m_nIS_HDR ) + ( 2 * m_nHAS_VOL_BLEND ) + 0;
	}
};

#define shaderDynamicTest_hl2rpm_bloom_ps30 psh_forgot_to_set_dynamic_IS_HDR + psh_forgot_to_set_dynamic_HAS_VOL_BLEND

