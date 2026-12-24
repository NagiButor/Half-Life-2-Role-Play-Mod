// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// $DUALNORMAL && ( $BUMPMAP != 1 || $POM || $TWOTEXTURE || $MULTIBLEND || $ALPHATEST || $NOCULL || $DECAL )
// $POM && !$BUMPMAP
// $POM && $MULTIBLEND
// $POM && $ALPHATEST
// $POM && $NOCULL
// !$TWOTEXTURE && !$MULTIBLEND && $BLENDMODULATE
// $TWOTEXTURE && $MULTIBLEND
// $TWOTEXTURE && $ALPHATEST
// $TWOTEXTURE && $NOCULL
// $MULTIBLEND && $ALPHATEST
// $MULTIBLEND && $NOCULL
// $MULTIBLEND && $PHONGMAP
// $MULTIBLEND && $MRAO
// $MULTIBLEND && $DETAIL
// $MRAO && $PHONGMAP
// $DECAL && $MULTIBLEND
// $DECAL && $TWOTEXTURE
// $DECAL && $BLENDMODULATE
// $DECAL && $POM
// $DECAL && $NOCULL
// $DECAL && $PHONGMAP
// $DECAL && $DETAIL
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
class gbuffer_defshading_ps30_Static_Index
{
	unsigned int m_nALPHATEST : 2;
	unsigned int m_nBUMPMAP : 2;
	unsigned int m_nNOCULL : 2;
	unsigned int m_nPHONGMAP : 2;
	unsigned int m_nTWOTEXTURE : 2;
	unsigned int m_nBLENDMODULATE : 2;
	unsigned int m_nMULTIBLEND : 2;
	unsigned int m_nPOM : 2;
	unsigned int m_nDETAIL : 2;
	unsigned int m_nMRAO : 2;
	unsigned int m_nDECAL : 2;
	unsigned int m_nDUALNORMAL : 2;
#ifdef _DEBUG
	bool m_bALPHATEST : 1;
	bool m_bBUMPMAP : 1;
	bool m_bNOCULL : 1;
	bool m_bPHONGMAP : 1;
	bool m_bTWOTEXTURE : 1;
	bool m_bBLENDMODULATE : 1;
	bool m_bMULTIBLEND : 1;
	bool m_bPOM : 1;
	bool m_bDETAIL : 1;
	bool m_bMRAO : 1;
	bool m_bDECAL : 1;
	bool m_bDUALNORMAL : 1;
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

	void SetBUMPMAP( int i )
	{
		Assert( i >= 0 && i <= 2 );
		m_nBUMPMAP = i;
#ifdef _DEBUG
		m_bBUMPMAP = true;
#endif	// _DEBUG
	}

	void SetNOCULL( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nNOCULL = i;
#ifdef _DEBUG
		m_bNOCULL = true;
#endif	// _DEBUG
	}

	void SetPHONGMAP( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nPHONGMAP = i;
#ifdef _DEBUG
		m_bPHONGMAP = true;
#endif	// _DEBUG
	}

	void SetTWOTEXTURE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nTWOTEXTURE = i;
#ifdef _DEBUG
		m_bTWOTEXTURE = true;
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

	void SetPOM( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nPOM = i;
#ifdef _DEBUG
		m_bPOM = true;
#endif	// _DEBUG
	}

	void SetDETAIL( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDETAIL = i;
#ifdef _DEBUG
		m_bDETAIL = true;
#endif	// _DEBUG
	}

	void SetMRAO( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nMRAO = i;
#ifdef _DEBUG
		m_bMRAO = true;
#endif	// _DEBUG
	}

	void SetDECAL( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDECAL = i;
#ifdef _DEBUG
		m_bDECAL = true;
#endif	// _DEBUG
	}

	void SetDUALNORMAL( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDUALNORMAL = i;
#ifdef _DEBUG
		m_bDUALNORMAL = true;
#endif	// _DEBUG
	}

	gbuffer_defshading_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nALPHATEST = 0;
		m_nBUMPMAP = 0;
		m_nNOCULL = 0;
		m_nPHONGMAP = 0;
		m_nTWOTEXTURE = 0;
		m_nBLENDMODULATE = 0;
		m_nMULTIBLEND = 0;
		m_nPOM = 0;
		m_nDETAIL = 0;
		m_nMRAO = 0;
		m_nDECAL = 0;
		m_nDUALNORMAL = 0;
#ifdef _DEBUG
		m_bALPHATEST = false;
		m_bBUMPMAP = false;
		m_bNOCULL = false;
		m_bPHONGMAP = false;
		m_bTWOTEXTURE = false;
		m_bBLENDMODULATE = false;
		m_bMULTIBLEND = false;
		m_bPOM = false;
		m_bDETAIL = false;
		m_bMRAO = false;
		m_bDECAL = false;
		m_bDUALNORMAL = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bALPHATEST && m_bBUMPMAP && m_bNOCULL && m_bPHONGMAP && m_bTWOTEXTURE && m_bBLENDMODULATE && m_bMULTIBLEND && m_bPOM && m_bDETAIL && m_bMRAO && m_bDECAL && m_bDUALNORMAL );
		AssertMsg( !( m_nDUALNORMAL && ( ( m_nBUMPMAP != 1 ) || ( m_nPOM || ( m_nTWOTEXTURE || ( m_nMULTIBLEND || ( m_nALPHATEST || ( m_nNOCULL || m_nDECAL ) ) ) ) ) ) ), "Invalid combo combination ( DUALNORMAL && ( ( BUMPMAP != 1 ) || ( POM || ( TWOTEXTURE || ( MULTIBLEND || ( ALPHATEST || ( NOCULL || DECAL ) ) ) ) ) ) )" );
		AssertMsg( !( m_nPOM && !m_nBUMPMAP ), "Invalid combo combination ( POM && !BUMPMAP )" );
		AssertMsg( !( m_nPOM && m_nMULTIBLEND ), "Invalid combo combination ( POM && MULTIBLEND )" );
		AssertMsg( !( m_nPOM && m_nALPHATEST ), "Invalid combo combination ( POM && ALPHATEST )" );
		AssertMsg( !( m_nPOM && m_nNOCULL ), "Invalid combo combination ( POM && NOCULL )" );
		AssertMsg( !( !m_nTWOTEXTURE && ( !m_nMULTIBLEND && m_nBLENDMODULATE ) ), "Invalid combo combination ( !TWOTEXTURE && ( !MULTIBLEND && BLENDMODULATE ) )" );
		AssertMsg( !( m_nTWOTEXTURE && m_nMULTIBLEND ), "Invalid combo combination ( TWOTEXTURE && MULTIBLEND )" );
		AssertMsg( !( m_nTWOTEXTURE && m_nALPHATEST ), "Invalid combo combination ( TWOTEXTURE && ALPHATEST )" );
		AssertMsg( !( m_nTWOTEXTURE && m_nNOCULL ), "Invalid combo combination ( TWOTEXTURE && NOCULL )" );
		AssertMsg( !( m_nMULTIBLEND && m_nALPHATEST ), "Invalid combo combination ( MULTIBLEND && ALPHATEST )" );
		AssertMsg( !( m_nMULTIBLEND && m_nNOCULL ), "Invalid combo combination ( MULTIBLEND && NOCULL )" );
		AssertMsg( !( m_nMULTIBLEND && m_nPHONGMAP ), "Invalid combo combination ( MULTIBLEND && PHONGMAP )" );
		AssertMsg( !( m_nMULTIBLEND && m_nMRAO ), "Invalid combo combination ( MULTIBLEND && MRAO )" );
		AssertMsg( !( m_nMULTIBLEND && m_nDETAIL ), "Invalid combo combination ( MULTIBLEND && DETAIL )" );
		AssertMsg( !( m_nMRAO && m_nPHONGMAP ), "Invalid combo combination ( MRAO && PHONGMAP )" );
		AssertMsg( !( m_nDECAL && m_nMULTIBLEND ), "Invalid combo combination ( DECAL && MULTIBLEND )" );
		AssertMsg( !( m_nDECAL && m_nTWOTEXTURE ), "Invalid combo combination ( DECAL && TWOTEXTURE )" );
		AssertMsg( !( m_nDECAL && m_nBLENDMODULATE ), "Invalid combo combination ( DECAL && BLENDMODULATE )" );
		AssertMsg( !( m_nDECAL && m_nPOM ), "Invalid combo combination ( DECAL && POM )" );
		AssertMsg( !( m_nDECAL && m_nNOCULL ), "Invalid combo combination ( DECAL && NOCULL )" );
		AssertMsg( !( m_nDECAL && m_nPHONGMAP ), "Invalid combo combination ( DECAL && PHONGMAP )" );
		AssertMsg( !( m_nDECAL && m_nDETAIL ), "Invalid combo combination ( DECAL && DETAIL )" );
		return ( 1 * m_nALPHATEST ) + ( 2 * m_nBUMPMAP ) + ( 6 * m_nNOCULL ) + ( 12 * m_nPHONGMAP ) + ( 24 * m_nTWOTEXTURE ) + ( 48 * m_nBLENDMODULATE ) + ( 96 * m_nMULTIBLEND ) + ( 192 * m_nPOM ) + ( 384 * m_nDETAIL ) + ( 768 * m_nMRAO ) + ( 1536 * m_nDECAL ) + ( 3072 * m_nDUALNORMAL ) + 0;
	}
};

#define shaderStaticTest_gbuffer_defshading_ps30 psh_forgot_to_set_static_ALPHATEST + psh_forgot_to_set_static_BUMPMAP + psh_forgot_to_set_static_NOCULL + psh_forgot_to_set_static_PHONGMAP + psh_forgot_to_set_static_TWOTEXTURE + psh_forgot_to_set_static_BLENDMODULATE + psh_forgot_to_set_static_MULTIBLEND + psh_forgot_to_set_static_POM + psh_forgot_to_set_static_DETAIL + psh_forgot_to_set_static_MRAO + psh_forgot_to_set_static_DECAL + psh_forgot_to_set_static_DUALNORMAL


class gbuffer_defshading_ps30_Dynamic_Index
{
public:
	gbuffer_defshading_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderDynamicTest_gbuffer_defshading_ps30 1

