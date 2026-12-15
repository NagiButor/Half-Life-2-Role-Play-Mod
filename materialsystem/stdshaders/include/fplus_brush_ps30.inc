// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// !$BLENDED && $BLENDMODULATE
// defined $HDRTYPE && defined $HDRENABLED && !$HDRTYPE && $HDRENABLED
// defined $PIXELFOGTYPE && defined $WRITEWATERFOGTODESTALPHA && ( $PIXELFOGTYPE != 1 ) && $WRITEWATERFOGTODESTALPHA
// defined $LIGHTING_PREVIEW && defined $HDRTYPE && $LIGHTING_PREVIEW && $HDRTYPE != 0
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPTINT && $LIGHTING_PREVIEW && $FASTPATHENVMAPTINT
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPCONTRAST && $LIGHTING_PREVIEW && $FASTPATHENVMAPCONTRAST
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH
// ($FLASHLIGHT || $FLASHLIGHTSHADOWS) && $LIGHTING_PREVIEW

#pragma once
#include "shaderlib/cshader.h"
class fplus_brush_ps30_Static_Index
{
	unsigned int m_nBUMPMAP : 2;
	unsigned int m_nBLENDED : 2;
	unsigned int m_nBLENDMODULATE : 2;
	unsigned int m_nALPHATEST : 2;
	unsigned int m_nNOCULL : 2;
	unsigned int m_nFLASHLIGHT : 2;
#ifdef _DEBUG
	bool m_bBUMPMAP : 1;
	bool m_bBLENDED : 1;
	bool m_bBLENDMODULATE : 1;
	bool m_bALPHATEST : 1;
	bool m_bNOCULL : 1;
	bool m_bFLASHLIGHT : 1;
#endif	// _DEBUG
public:
	void SetBUMPMAP( int i )
	{
		Assert( i >= 0 && i <= 2 );
		m_nBUMPMAP = i;
#ifdef _DEBUG
		m_bBUMPMAP = true;
#endif	// _DEBUG
	}

	void SetBLENDED( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nBLENDED = i;
#ifdef _DEBUG
		m_bBLENDED = true;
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

	void SetALPHATEST( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nALPHATEST = i;
#ifdef _DEBUG
		m_bALPHATEST = true;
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

	void SetFLASHLIGHT( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nFLASHLIGHT = i;
#ifdef _DEBUG
		m_bFLASHLIGHT = true;
#endif	// _DEBUG
	}

	fplus_brush_ps30_Static_Index(  )
	{
		m_nBUMPMAP = 0;
		m_nBLENDED = 0;
		m_nBLENDMODULATE = 0;
		m_nALPHATEST = 0;
		m_nNOCULL = 0;
		m_nFLASHLIGHT = 0;
#ifdef _DEBUG
		m_bBUMPMAP = false;
		m_bBLENDED = false;
		m_bBLENDMODULATE = false;
		m_bALPHATEST = false;
		m_bNOCULL = false;
		m_bFLASHLIGHT = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bBUMPMAP && m_bBLENDED && m_bBLENDMODULATE && m_bALPHATEST && m_bNOCULL && m_bFLASHLIGHT );
		AssertMsg( !( !m_nBLENDED && m_nBLENDMODULATE ), "Invalid combo combination ( !BLENDED && BLENDMODULATE )" );
		return ( 6 * m_nBUMPMAP ) + ( 18 * m_nBLENDED ) + ( 36 * m_nBLENDMODULATE ) + ( 72 * m_nALPHATEST ) + ( 144 * m_nNOCULL ) + ( 288 * m_nFLASHLIGHT ) + 0;
	}
};

#define shaderStaticTest_fplus_brush_ps30 psh_forgot_to_set_static_BUMPMAP + psh_forgot_to_set_static_BLENDED + psh_forgot_to_set_static_BLENDMODULATE + psh_forgot_to_set_static_ALPHATEST + psh_forgot_to_set_static_NOCULL + psh_forgot_to_set_static_FLASHLIGHT


class fplus_brush_ps30_Dynamic_Index
{
	unsigned int m_nSHADING_MODE : 2;
	unsigned int m_nPIXELFOGTYPE : 2;
#ifdef _DEBUG
	bool m_bSHADING_MODE : 1;
	bool m_bPIXELFOGTYPE : 1;
#endif	// _DEBUG
public:
	void SetSHADING_MODE( int i )
	{
		Assert( i >= 0 && i <= 2 );
		m_nSHADING_MODE = i;
#ifdef _DEBUG
		m_bSHADING_MODE = true;
#endif	// _DEBUG
	}

	void SetPIXELFOGTYPE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nPIXELFOGTYPE = i;
#ifdef _DEBUG
		m_bPIXELFOGTYPE = true;
#endif	// _DEBUG
	}

	fplus_brush_ps30_Dynamic_Index(  )
	{
		m_nSHADING_MODE = 0;
		m_nPIXELFOGTYPE = 0;
#ifdef _DEBUG
		m_bSHADING_MODE = false;
		m_bPIXELFOGTYPE = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bSHADING_MODE && m_bPIXELFOGTYPE );
		return ( 1 * m_nSHADING_MODE ) + ( 3 * m_nPIXELFOGTYPE ) + 0;
	}
};

#define shaderDynamicTest_fplus_brush_ps30 psh_forgot_to_set_dynamic_SHADING_MODE + psh_forgot_to_set_dynamic_PIXELFOGTYPE

