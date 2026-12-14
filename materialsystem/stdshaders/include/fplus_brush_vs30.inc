// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// !$BLENDED && $BLENDMODULATE
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH

#pragma once
#include "shaderlib/cshader.h"
class fplus_brush_vs30_Static_Index
{
	unsigned int m_nTANGENTSPACE : 2;
	unsigned int m_nBLENDED : 2;
	unsigned int m_nBLENDMODULATE : 2;
	unsigned int m_nDETAIL : 2;
#ifdef _DEBUG
	bool m_bTANGENTSPACE : 1;
	bool m_bBLENDED : 1;
	bool m_bBLENDMODULATE : 1;
	bool m_bDETAIL : 1;
#endif	// _DEBUG
public:
	void SetTANGENTSPACE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nTANGENTSPACE = i;
#ifdef _DEBUG
		m_bTANGENTSPACE = true;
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

	void SetDETAIL( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDETAIL = i;
#ifdef _DEBUG
		m_bDETAIL = true;
#endif	// _DEBUG
	}

	fplus_brush_vs30_Static_Index(  )
	{
		m_nTANGENTSPACE = 0;
		m_nBLENDED = 0;
		m_nBLENDMODULATE = 0;
		m_nDETAIL = 0;
#ifdef _DEBUG
		m_bTANGENTSPACE = false;
		m_bBLENDED = false;
		m_bBLENDMODULATE = false;
		m_bDETAIL = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bTANGENTSPACE && m_bBLENDED && m_bBLENDMODULATE && m_bDETAIL );
		AssertMsg( !( !m_nBLENDED && m_nBLENDMODULATE ), "Invalid combo combination ( !BLENDED && BLENDMODULATE )" );
		return ( 1 * m_nTANGENTSPACE ) + ( 2 * m_nBLENDED ) + ( 4 * m_nBLENDMODULATE ) + ( 8 * m_nDETAIL ) + 0;
	}
};

#define shaderStaticTest_fplus_brush_vs30 vsh_forgot_to_set_static_TANGENTSPACE + vsh_forgot_to_set_static_BLENDED + vsh_forgot_to_set_static_BLENDMODULATE + vsh_forgot_to_set_static_DETAIL


class fplus_brush_vs30_Dynamic_Index
{
public:
	fplus_brush_vs30_Dynamic_Index(  )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderDynamicTest_fplus_brush_vs30 1

