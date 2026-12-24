// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// !$IS_HDR && $MAP_LOOKUPS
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
class hl2rpm_postfx_ps30_Static_Index
{
public:
	hl2rpm_postfx_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderStaticTest_hl2rpm_postfx_ps30 1


class hl2rpm_postfx_ps30_Dynamic_Index
{
	unsigned int m_nTONEMAP_MODE : 3;
	unsigned int m_nSKIN_SSS : 2;
	unsigned int m_nOPTICAL_FX : 2;
	unsigned int m_nIS_HDR : 2;
	unsigned int m_nHAS_VOL_BLEND : 2;
	unsigned int m_nMAP_LOOKUPS : 3;
#ifdef _DEBUG
	bool m_bTONEMAP_MODE : 1;
	bool m_bSKIN_SSS : 1;
	bool m_bOPTICAL_FX : 1;
	bool m_bIS_HDR : 1;
	bool m_bHAS_VOL_BLEND : 1;
	bool m_bMAP_LOOKUPS : 1;
#endif	// _DEBUG
public:
	void SetTONEMAP_MODE( int i )
	{
		Assert( i >= 0 && i <= 4 );
		m_nTONEMAP_MODE = i;
#ifdef _DEBUG
		m_bTONEMAP_MODE = true;
#endif	// _DEBUG
	}

	void SetSKIN_SSS( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nSKIN_SSS = i;
#ifdef _DEBUG
		m_bSKIN_SSS = true;
#endif	// _DEBUG
	}

	void SetOPTICAL_FX( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nOPTICAL_FX = i;
#ifdef _DEBUG
		m_bOPTICAL_FX = true;
#endif	// _DEBUG
	}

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
		Assert( i >= 0 && i <= 2 );
		m_nHAS_VOL_BLEND = i;
#ifdef _DEBUG
		m_bHAS_VOL_BLEND = true;
#endif	// _DEBUG
	}

	void SetMAP_LOOKUPS( int i )
	{
		Assert( i >= 0 && i <= 3 );
		m_nMAP_LOOKUPS = i;
#ifdef _DEBUG
		m_bMAP_LOOKUPS = true;
#endif	// _DEBUG
	}

	hl2rpm_postfx_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nTONEMAP_MODE = 0;
		m_nSKIN_SSS = 0;
		m_nOPTICAL_FX = 0;
		m_nIS_HDR = 0;
		m_nHAS_VOL_BLEND = 0;
		m_nMAP_LOOKUPS = 0;
#ifdef _DEBUG
		m_bTONEMAP_MODE = false;
		m_bSKIN_SSS = false;
		m_bOPTICAL_FX = false;
		m_bIS_HDR = false;
		m_bHAS_VOL_BLEND = false;
		m_bMAP_LOOKUPS = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bTONEMAP_MODE && m_bSKIN_SSS && m_bOPTICAL_FX && m_bIS_HDR && m_bHAS_VOL_BLEND && m_bMAP_LOOKUPS );
		AssertMsg( !( !m_nIS_HDR && m_nMAP_LOOKUPS ), "Invalid combo combination ( !IS_HDR && MAP_LOOKUPS )" );
		AssertMsg( !( !m_nIS_HDR && m_nHAS_VOL_BLEND ), "Invalid combo combination ( !IS_HDR && HAS_VOL_BLEND )" );
		return ( 1 * m_nTONEMAP_MODE ) + ( 5 * m_nSKIN_SSS ) + ( 10 * m_nOPTICAL_FX ) + ( 20 * m_nIS_HDR ) + ( 40 * m_nHAS_VOL_BLEND ) + ( 120 * m_nMAP_LOOKUPS ) + 0;
	}
};

#define shaderDynamicTest_hl2rpm_postfx_ps30 psh_forgot_to_set_dynamic_TONEMAP_MODE + psh_forgot_to_set_dynamic_SKIN_SSS + psh_forgot_to_set_dynamic_OPTICAL_FX + psh_forgot_to_set_dynamic_IS_HDR + psh_forgot_to_set_dynamic_HAS_VOL_BLEND + psh_forgot_to_set_dynamic_MAP_LOOKUPS

