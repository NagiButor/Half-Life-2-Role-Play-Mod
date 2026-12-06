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
class hl2rpm_sky_ibl_ps30_Static_Index
{
	unsigned int m_nLEVEL : 3;
	unsigned int m_nPROBE : 2;
#ifdef _DEBUG
	bool m_bLEVEL : 1;
	bool m_bPROBE : 1;
#endif	// _DEBUG
public:
	void SetLEVEL( int i )
	{
		Assert( i >= 0 && i <= 4 );
		m_nLEVEL = i;
#ifdef _DEBUG
		m_bLEVEL = true;
#endif	// _DEBUG
	}

	void SetPROBE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nPROBE = i;
#ifdef _DEBUG
		m_bPROBE = true;
#endif	// _DEBUG
	}

	hl2rpm_sky_ibl_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nLEVEL = 0;
		m_nPROBE = 0;
#ifdef _DEBUG
		m_bLEVEL = false;
		m_bPROBE = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bLEVEL && m_bPROBE );
		return ( 1 * m_nLEVEL ) + ( 5 * m_nPROBE ) + 0;
	}
};

#define shaderStaticTest_hl2rpm_sky_ibl_ps30 psh_forgot_to_set_static_LEVEL + psh_forgot_to_set_static_PROBE


class hl2rpm_sky_ibl_ps30_Dynamic_Index
{
public:
	hl2rpm_sky_ibl_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderDynamicTest_hl2rpm_sky_ibl_ps30 1

