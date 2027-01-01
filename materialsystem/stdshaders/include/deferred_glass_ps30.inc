// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// $BROKEN_PANE && $VERTEXALPHA
// ($BROKEN_PANE == 2) && ($PIXELFOGTYPE || $HAS_LOCAL_CUBEMAP || $HAS_SSR)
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
class deferred_glass_ps30_Static_Index
{
	unsigned int m_nVERTEXALPHA : 2;
	unsigned int m_nBROKEN_PANE : 2;
#ifdef _DEBUG
	bool m_bVERTEXALPHA : 1;
	bool m_bBROKEN_PANE : 1;
#endif	// _DEBUG
public:
	void SetVERTEXALPHA( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nVERTEXALPHA = i;
#ifdef _DEBUG
		m_bVERTEXALPHA = true;
#endif	// _DEBUG
	}

	void SetBROKEN_PANE( int i )
	{
		Assert( i >= 0 && i <= 2 );
		m_nBROKEN_PANE = i;
#ifdef _DEBUG
		m_bBROKEN_PANE = true;
#endif	// _DEBUG
	}

	deferred_glass_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nVERTEXALPHA = 0;
		m_nBROKEN_PANE = 0;
#ifdef _DEBUG
		m_bVERTEXALPHA = false;
		m_bBROKEN_PANE = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bVERTEXALPHA && m_bBROKEN_PANE );
		AssertMsg( !( m_nBROKEN_PANE && m_nVERTEXALPHA ), "Invalid combo combination ( BROKEN_PANE && VERTEXALPHA )" );
		return ( 8 * m_nVERTEXALPHA ) + ( 16 * m_nBROKEN_PANE ) + 0;
	}
};

#define shaderStaticTest_deferred_glass_ps30 psh_forgot_to_set_static_VERTEXALPHA + psh_forgot_to_set_static_BROKEN_PANE


class deferred_glass_ps30_Dynamic_Index
{
	unsigned int m_nPIXELFOGTYPE : 2;
	unsigned int m_nHAS_LOCAL_CUBEMAP : 2;
	unsigned int m_nHAS_SSR : 2;
#ifdef _DEBUG
	bool m_bPIXELFOGTYPE : 1;
	bool m_bHAS_LOCAL_CUBEMAP : 1;
	bool m_bHAS_SSR : 1;
#endif	// _DEBUG
public:
	void SetPIXELFOGTYPE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nPIXELFOGTYPE = i;
#ifdef _DEBUG
		m_bPIXELFOGTYPE = true;
#endif	// _DEBUG
	}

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

	deferred_glass_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nPIXELFOGTYPE = 0;
		m_nHAS_LOCAL_CUBEMAP = 0;
		m_nHAS_SSR = 0;
#ifdef _DEBUG
		m_bPIXELFOGTYPE = false;
		m_bHAS_LOCAL_CUBEMAP = false;
		m_bHAS_SSR = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bPIXELFOGTYPE && m_bHAS_LOCAL_CUBEMAP && m_bHAS_SSR );
		return ( 1 * m_nPIXELFOGTYPE ) + ( 2 * m_nHAS_LOCAL_CUBEMAP ) + ( 4 * m_nHAS_SSR ) + 0;
	}
};

#define shaderDynamicTest_deferred_glass_ps30 psh_forgot_to_set_dynamic_PIXELFOGTYPE + psh_forgot_to_set_dynamic_HAS_LOCAL_CUBEMAP + psh_forgot_to_set_dynamic_HAS_SSR

