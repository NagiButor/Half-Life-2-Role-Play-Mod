// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// ($PASS != 2) && ($HAS_LOCAL_CUBEMAP || $HAS_SSR || $HAS_PUDDLE || $HAS_SSGI || $HAS_FOG || $PACKED_DEPTH)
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
		return ( 64 * m_nPASS ) + 0;
	}
};

#define shaderStaticTest_hl2rpm_mirror_ps30 psh_forgot_to_set_static_PASS


class hl2rpm_mirror_ps30_Dynamic_Index
{
	unsigned int m_nHAS_LOCAL_CUBEMAP : 2;
	unsigned int m_nHAS_SSR : 2;
	unsigned int m_nHAS_PUDDLE : 2;
	unsigned int m_nHAS_SSGI : 2;
	unsigned int m_nHAS_FOG : 2;
	unsigned int m_nPACKED_DEPTH : 2;
#ifdef _DEBUG
	bool m_bHAS_LOCAL_CUBEMAP : 1;
	bool m_bHAS_SSR : 1;
	bool m_bHAS_PUDDLE : 1;
	bool m_bHAS_SSGI : 1;
	bool m_bHAS_FOG : 1;
	bool m_bPACKED_DEPTH : 1;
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

	void SetHAS_SSR( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_SSR = i;
#ifdef _DEBUG
		m_bHAS_SSR = true;
#endif	// _DEBUG
	}

	void SetHAS_PUDDLE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_PUDDLE = i;
#ifdef _DEBUG
		m_bHAS_PUDDLE = true;
#endif	// _DEBUG
	}

	void SetHAS_SSGI( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_SSGI = i;
#ifdef _DEBUG
		m_bHAS_SSGI = true;
#endif	// _DEBUG
	}

	void SetHAS_FOG( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_FOG = i;
#ifdef _DEBUG
		m_bHAS_FOG = true;
#endif	// _DEBUG
	}

	void SetPACKED_DEPTH( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nPACKED_DEPTH = i;
#ifdef _DEBUG
		m_bPACKED_DEPTH = true;
#endif	// _DEBUG
	}

	hl2rpm_mirror_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nHAS_LOCAL_CUBEMAP = 0;
		m_nHAS_SSR = 0;
		m_nHAS_PUDDLE = 0;
		m_nHAS_SSGI = 0;
		m_nHAS_FOG = 0;
		m_nPACKED_DEPTH = 0;
#ifdef _DEBUG
		m_bHAS_LOCAL_CUBEMAP = false;
		m_bHAS_SSR = false;
		m_bHAS_PUDDLE = false;
		m_bHAS_SSGI = false;
		m_bHAS_FOG = false;
		m_bPACKED_DEPTH = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bHAS_LOCAL_CUBEMAP && m_bHAS_SSR && m_bHAS_PUDDLE && m_bHAS_SSGI && m_bHAS_FOG && m_bPACKED_DEPTH );
		return ( 1 * m_nHAS_LOCAL_CUBEMAP ) + ( 2 * m_nHAS_SSR ) + ( 4 * m_nHAS_PUDDLE ) + ( 8 * m_nHAS_SSGI ) + ( 16 * m_nHAS_FOG ) + ( 32 * m_nPACKED_DEPTH ) + 0;
	}
};

#define shaderDynamicTest_hl2rpm_mirror_ps30 psh_forgot_to_set_dynamic_HAS_LOCAL_CUBEMAP + psh_forgot_to_set_dynamic_HAS_SSR + psh_forgot_to_set_dynamic_HAS_PUDDLE + psh_forgot_to_set_dynamic_HAS_SSGI + psh_forgot_to_set_dynamic_HAS_FOG + psh_forgot_to_set_dynamic_PACKED_DEPTH

