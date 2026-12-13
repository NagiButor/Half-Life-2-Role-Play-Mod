// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// ( $SHADOW_MODE == 0 ) && $HAS_CONTACT
// ( $PASS == 1 || $PASS == 4 ) && ( $SHADOW_MODE != 0 || $HAS_CLOUD || $HAS_CONTACT || $DEBUG_MODE || $HAS_CLOUD_MASK )
// ( $PASS == 0 ) && ( $SHADOW_MODE != 1 || $HAS_CONTACT || $DEBUG_MODE || $HAS_CLOUD_MASK )
// ( $PASS == 2 ) && ( $SHADOW_MODE == 2 || $HAS_CLOUD_MASK )
// ( $PASS == 3 ) && !$HAS_CLOUD && $HAS_CLOUD_MASK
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
class lightingpass_global_ps30_Static_Index
{
	unsigned int m_nPASS : 3;
#ifdef _DEBUG
	bool m_bPASS : 1;
#endif	// _DEBUG
public:
	void SetPASS( int i )
	{
		Assert( i >= 0 && i <= 4 );
		m_nPASS = i;
#ifdef _DEBUG
		m_bPASS = true;
#endif	// _DEBUG
	}

	lightingpass_global_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nPASS = 0;
#ifdef _DEBUG
		m_bPASS = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bPASS );
		return ( 48 * m_nPASS ) + 0;
	}
};

#define shaderStaticTest_lightingpass_global_ps30 psh_forgot_to_set_static_PASS


class lightingpass_global_ps30_Dynamic_Index
{
	unsigned int m_nSHADOW_MODE : 2;
	unsigned int m_nHAS_CLOUD : 2;
	unsigned int m_nHAS_CONTACT : 2;
	unsigned int m_nDEBUG_MODE : 2;
	unsigned int m_nHAS_CLOUD_MASK : 2;
#ifdef _DEBUG
	bool m_bSHADOW_MODE : 1;
	bool m_bHAS_CLOUD : 1;
	bool m_bHAS_CONTACT : 1;
	bool m_bDEBUG_MODE : 1;
	bool m_bHAS_CLOUD_MASK : 1;
#endif	// _DEBUG
public:
	void SetSHADOW_MODE( int i )
	{
		Assert( i >= 0 && i <= 2 );
		m_nSHADOW_MODE = i;
#ifdef _DEBUG
		m_bSHADOW_MODE = true;
#endif	// _DEBUG
	}

	void SetHAS_CLOUD( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_CLOUD = i;
#ifdef _DEBUG
		m_bHAS_CLOUD = true;
#endif	// _DEBUG
	}

	void SetHAS_CONTACT( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_CONTACT = i;
#ifdef _DEBUG
		m_bHAS_CONTACT = true;
#endif	// _DEBUG
	}

	void SetDEBUG_MODE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDEBUG_MODE = i;
#ifdef _DEBUG
		m_bDEBUG_MODE = true;
#endif	// _DEBUG
	}

	void SetHAS_CLOUD_MASK( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_CLOUD_MASK = i;
#ifdef _DEBUG
		m_bHAS_CLOUD_MASK = true;
#endif	// _DEBUG
	}

	lightingpass_global_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nSHADOW_MODE = 0;
		m_nHAS_CLOUD = 0;
		m_nHAS_CONTACT = 0;
		m_nDEBUG_MODE = 0;
		m_nHAS_CLOUD_MASK = 0;
#ifdef _DEBUG
		m_bSHADOW_MODE = false;
		m_bHAS_CLOUD = false;
		m_bHAS_CONTACT = false;
		m_bDEBUG_MODE = false;
		m_bHAS_CLOUD_MASK = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bSHADOW_MODE && m_bHAS_CLOUD && m_bHAS_CONTACT && m_bDEBUG_MODE && m_bHAS_CLOUD_MASK );
		AssertMsg( !( ( m_nSHADOW_MODE == 0 ) && m_nHAS_CONTACT ), "Invalid combo combination ( ( SHADOW_MODE == 0 ) && HAS_CONTACT )" );
		return ( 1 * m_nSHADOW_MODE ) + ( 3 * m_nHAS_CLOUD ) + ( 6 * m_nHAS_CONTACT ) + ( 12 * m_nDEBUG_MODE ) + ( 24 * m_nHAS_CLOUD_MASK ) + 0;
	}
};

#define shaderDynamicTest_lightingpass_global_ps30 psh_forgot_to_set_dynamic_SHADOW_MODE + psh_forgot_to_set_dynamic_HAS_CLOUD + psh_forgot_to_set_dynamic_HAS_CONTACT + psh_forgot_to_set_dynamic_DEBUG_MODE + psh_forgot_to_set_dynamic_HAS_CLOUD_MASK

