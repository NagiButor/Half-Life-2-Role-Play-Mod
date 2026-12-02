// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// $ALPHATEST && $TRANSLUCENT
// !$BASETEXTURE2 && !$MULTIBLEND && $BLENDMODULATE
// $BASETEXTURE2 && $MULTIBLEND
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
class composite_ps30_Static_Index
{
	unsigned int m_nALPHATEST : 2;
	unsigned int m_nTRANSLUCENT : 2;
	unsigned int m_nBASETEXTURE2 : 2;
	unsigned int m_nBLENDMODULATE : 2;
	unsigned int m_nMULTIBLEND : 2;
	unsigned int m_nSELFILLUM : 2;
#ifdef _DEBUG
	bool m_bALPHATEST : 1;
	bool m_bTRANSLUCENT : 1;
	bool m_bBASETEXTURE2 : 1;
	bool m_bBLENDMODULATE : 1;
	bool m_bMULTIBLEND : 1;
	bool m_bSELFILLUM : 1;
#endif	// _DEBUG
public:
	void SetALPHATEST( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nALPHATEST = i;
#ifdef _DEBUG
		m_bALPHATEST = true;
#endif	// _DEBUG
	}

	void SetTRANSLUCENT( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nTRANSLUCENT = i;
#ifdef _DEBUG
		m_bTRANSLUCENT = true;
#endif	// _DEBUG
	}

	void SetBASETEXTURE2( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nBASETEXTURE2 = i;
#ifdef _DEBUG
		m_bBASETEXTURE2 = true;
#endif	// _DEBUG
	}

	void SetBLENDMODULATE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nBLENDMODULATE = i;
#ifdef _DEBUG
		m_bBLENDMODULATE = true;
#endif	// _DEBUG
	}

	void SetMULTIBLEND( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nMULTIBLEND = i;
#ifdef _DEBUG
		m_bMULTIBLEND = true;
#endif	// _DEBUG
	}

	void SetSELFILLUM( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nSELFILLUM = i;
#ifdef _DEBUG
		m_bSELFILLUM = true;
#endif	// _DEBUG
	}

	composite_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nALPHATEST = 0;
		m_nTRANSLUCENT = 0;
		m_nBASETEXTURE2 = 0;
		m_nBLENDMODULATE = 0;
		m_nMULTIBLEND = 0;
		m_nSELFILLUM = 0;
#ifdef _DEBUG
		m_bALPHATEST = false;
		m_bTRANSLUCENT = false;
		m_bBASETEXTURE2 = false;
		m_bBLENDMODULATE = false;
		m_bMULTIBLEND = false;
		m_bSELFILLUM = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bALPHATEST && m_bTRANSLUCENT && m_bBASETEXTURE2 && m_bBLENDMODULATE && m_bMULTIBLEND && m_bSELFILLUM );
		AssertMsg( !( m_nALPHATEST && m_nTRANSLUCENT ), "Invalid combo combination ( ALPHATEST && TRANSLUCENT )" );
		AssertMsg( !( !m_nBASETEXTURE2 && ( !m_nMULTIBLEND && m_nBLENDMODULATE ) ), "Invalid combo combination ( !BASETEXTURE2 && ( !MULTIBLEND && BLENDMODULATE ) )" );
		AssertMsg( !( m_nBASETEXTURE2 && m_nMULTIBLEND ), "Invalid combo combination ( BASETEXTURE2 && MULTIBLEND )" );
		return ( 4 * m_nALPHATEST ) + ( 8 * m_nTRANSLUCENT ) + ( 16 * m_nBASETEXTURE2 ) + ( 32 * m_nBLENDMODULATE ) + ( 64 * m_nMULTIBLEND ) + ( 128 * m_nSELFILLUM ) + 0;
	}
};

#define shaderStaticTest_composite_ps30 psh_forgot_to_set_static_ALPHATEST + psh_forgot_to_set_static_TRANSLUCENT + psh_forgot_to_set_static_BASETEXTURE2 + psh_forgot_to_set_static_BLENDMODULATE + psh_forgot_to_set_static_MULTIBLEND + psh_forgot_to_set_static_SELFILLUM


class composite_ps30_Dynamic_Index
{
	unsigned int m_nPIXELFOGTYPE : 2;
	unsigned int m_nREFLECTVIEW : 2;
#ifdef _DEBUG
	bool m_bPIXELFOGTYPE : 1;
	bool m_bREFLECTVIEW : 1;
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

	void SetREFLECTVIEW( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nREFLECTVIEW = i;
#ifdef _DEBUG
		m_bREFLECTVIEW = true;
#endif	// _DEBUG
	}

	composite_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nPIXELFOGTYPE = 0;
		m_nREFLECTVIEW = 0;
#ifdef _DEBUG
		m_bPIXELFOGTYPE = false;
		m_bREFLECTVIEW = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bPIXELFOGTYPE && m_bREFLECTVIEW );
		return ( 1 * m_nPIXELFOGTYPE ) + ( 2 * m_nREFLECTVIEW ) + 0;
	}
};

#define shaderDynamicTest_composite_ps30 psh_forgot_to_set_dynamic_PIXELFOGTYPE + psh_forgot_to_set_dynamic_REFLECTVIEW

