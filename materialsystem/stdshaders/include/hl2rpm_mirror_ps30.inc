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
class hl2rpm_mirror_ps30_Static_Index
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

	hl2rpm_mirror_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nPASS = 0;
#ifdef _DEBUG
		m_bPASS = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bPASS );
		return ( 2 * m_nPASS ) + 0;
	}
};

#define shaderStaticTest_hl2rpm_mirror_ps30 psh_forgot_to_set_static_PASS


class hl2rpm_mirror_ps30_Dynamic_Index
{
	unsigned int m_nHAS_LOCAL_CUBEMAP : 2;
#ifdef _DEBUG
	bool m_bHAS_LOCAL_CUBEMAP : 1;
#endif	// _DEBUG
public:
	void SetHAS_LOCAL_CUBEMAP( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_LOCAL_CUBEMAP = i;
#ifdef _DEBUG
		m_bHAS_LOCAL_CUBEMAP = true;
#endif	// _DEBUG
	}

	hl2rpm_mirror_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nHAS_LOCAL_CUBEMAP = 0;
#ifdef _DEBUG
		m_bHAS_LOCAL_CUBEMAP = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bHAS_LOCAL_CUBEMAP );
		return ( 1 * m_nHAS_LOCAL_CUBEMAP ) + 0;
	}
};

#define shaderDynamicTest_hl2rpm_mirror_ps30 psh_forgot_to_set_dynamic_HAS_LOCAL_CUBEMAP

