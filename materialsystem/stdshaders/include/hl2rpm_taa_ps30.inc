// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// $REPROJECT && !$COMPACT
// $COMPACT && ($PASS || (!$DEPTH_ALPHA && !$REPROJECT))
// $PASS && $DEPTH_ALPHA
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
class hl2rpm_taa_ps30_Static_Index
{
	unsigned int m_nPASS : 2;
#ifdef _DEBUG
	bool m_bPASS : 1;
#endif	// _DEBUG
public:
	void SetPASS( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nPASS = i;
#ifdef _DEBUG
		m_bPASS = true;
#endif	// _DEBUG
	}

	hl2rpm_taa_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nPASS = 0;
#ifdef _DEBUG
		m_bPASS = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bPASS );
		return ( 12 * m_nPASS ) + 0;
	}
};

#define shaderStaticTest_hl2rpm_taa_ps30 psh_forgot_to_set_static_PASS


class hl2rpm_taa_ps30_Dynamic_Index
{
	unsigned int m_nDEPTH_ALPHA : 2;
	unsigned int m_nCOMPACT : 2;
	unsigned int m_nREPROJECT : 2;
#ifdef _DEBUG
	bool m_bDEPTH_ALPHA : 1;
	bool m_bCOMPACT : 1;
	bool m_bREPROJECT : 1;
#endif	// _DEBUG
public:
	void SetDEPTH_ALPHA( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDEPTH_ALPHA = i;
#ifdef _DEBUG
		m_bDEPTH_ALPHA = true;
#endif	// _DEBUG
	}

	void SetCOMPACT( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nCOMPACT = i;
#ifdef _DEBUG
		m_bCOMPACT = true;
#endif	// _DEBUG
	}

	void SetREPROJECT( int i )
	{
		Assert( i >= 0 && i <= 2 );
		m_nREPROJECT = i;
#ifdef _DEBUG
		m_bREPROJECT = true;
#endif	// _DEBUG
	}

	hl2rpm_taa_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nDEPTH_ALPHA = 0;
		m_nCOMPACT = 0;
		m_nREPROJECT = 0;
#ifdef _DEBUG
		m_bDEPTH_ALPHA = false;
		m_bCOMPACT = false;
		m_bREPROJECT = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bDEPTH_ALPHA && m_bCOMPACT && m_bREPROJECT );
		AssertMsg( !( m_nREPROJECT && !m_nCOMPACT ), "Invalid combo combination ( REPROJECT && !COMPACT )" );
		return ( 1 * m_nDEPTH_ALPHA ) + ( 2 * m_nCOMPACT ) + ( 4 * m_nREPROJECT ) + 0;
	}
};

#define shaderDynamicTest_hl2rpm_taa_ps30 psh_forgot_to_set_dynamic_DEPTH_ALPHA + psh_forgot_to_set_dynamic_COMPACT + psh_forgot_to_set_dynamic_REPROJECT

