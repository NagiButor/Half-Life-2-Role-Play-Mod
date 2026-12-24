// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// $MAP_FOG && ($DEBUGVIEW || $CAMERA_OUTDOOR || $HAS_TWILIGHT || $IS_HDR)
// $DEBUGVIEW && ($CAMERA_OUTDOOR || $HAS_TWILIGHT || $IS_HDR)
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
class weather_post_ps30_Static_Index
{
public:
	weather_post_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderStaticTest_weather_post_ps30 1


class weather_post_ps30_Dynamic_Index
{
	unsigned int m_nDEBUGVIEW : 2;
	unsigned int m_nCAMERA_OUTDOOR : 2;
	unsigned int m_nHAS_TWILIGHT : 2;
	unsigned int m_nIS_HDR : 2;
	unsigned int m_nMAP_FOG : 2;
#ifdef _DEBUG
	bool m_bDEBUGVIEW : 1;
	bool m_bCAMERA_OUTDOOR : 1;
	bool m_bHAS_TWILIGHT : 1;
	bool m_bIS_HDR : 1;
	bool m_bMAP_FOG : 1;
#endif	// _DEBUG
public:
	void SetDEBUGVIEW( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDEBUGVIEW = i;
#ifdef _DEBUG
		m_bDEBUGVIEW = true;
#endif	// _DEBUG
	}

	void SetCAMERA_OUTDOOR( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nCAMERA_OUTDOOR = i;
#ifdef _DEBUG
		m_bCAMERA_OUTDOOR = true;
#endif	// _DEBUG
	}

	void SetHAS_TWILIGHT( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_TWILIGHT = i;
#ifdef _DEBUG
		m_bHAS_TWILIGHT = true;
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

	void SetMAP_FOG( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nMAP_FOG = i;
#ifdef _DEBUG
		m_bMAP_FOG = true;
#endif	// _DEBUG
	}

	weather_post_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nDEBUGVIEW = 0;
		m_nCAMERA_OUTDOOR = 0;
		m_nHAS_TWILIGHT = 0;
		m_nIS_HDR = 0;
		m_nMAP_FOG = 0;
#ifdef _DEBUG
		m_bDEBUGVIEW = false;
		m_bCAMERA_OUTDOOR = false;
		m_bHAS_TWILIGHT = false;
		m_bIS_HDR = false;
		m_bMAP_FOG = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bDEBUGVIEW && m_bCAMERA_OUTDOOR && m_bHAS_TWILIGHT && m_bIS_HDR && m_bMAP_FOG );
		AssertMsg( !( m_nMAP_FOG && ( m_nDEBUGVIEW || ( m_nCAMERA_OUTDOOR || ( m_nHAS_TWILIGHT || m_nIS_HDR ) ) ) ), "Invalid combo combination ( MAP_FOG && ( DEBUGVIEW || ( CAMERA_OUTDOOR || ( HAS_TWILIGHT || IS_HDR ) ) ) )" );
		AssertMsg( !( m_nDEBUGVIEW && ( m_nCAMERA_OUTDOOR || ( m_nHAS_TWILIGHT || m_nIS_HDR ) ) ), "Invalid combo combination ( DEBUGVIEW && ( CAMERA_OUTDOOR || ( HAS_TWILIGHT || IS_HDR ) ) )" );
		return ( 1 * m_nDEBUGVIEW ) + ( 2 * m_nCAMERA_OUTDOOR ) + ( 4 * m_nHAS_TWILIGHT ) + ( 8 * m_nIS_HDR ) + ( 16 * m_nMAP_FOG ) + 0;
	}
};

#define shaderDynamicTest_weather_post_ps30 psh_forgot_to_set_dynamic_DEBUGVIEW + psh_forgot_to_set_dynamic_CAMERA_OUTDOOR + psh_forgot_to_set_dynamic_HAS_TWILIGHT + psh_forgot_to_set_dynamic_IS_HDR + psh_forgot_to_set_dynamic_MAP_FOG

