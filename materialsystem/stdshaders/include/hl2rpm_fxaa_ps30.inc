// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// !$FXAA && $HAS_PACKED_LUMA
// defined $HDRTYPE && defined $HDRENABLED && !$HDRTYPE && $HDRENABLED
// defined $PIXELFOGTYPE && defined $WRITEWATERFOGTODESTALPHA && ( $PIXELFOGTYPE != 1 ) && $WRITEWATERFOGTODESTALPHA
// defined $LIGHTING_PREVIEW && defined $HDRTYPE && $LIGHTING_PREVIEW && $HDRTYPE != 0
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPTINT && $LIGHTING_PREVIEW && $FASTPATHENVMAPTINT
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPCONTRAST && $LIGHTING_PREVIEW && $FASTPATHENVMAPCONTRAST
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH
// ($FLASHLIGHT || $FLASHLIGHTSHADOWS) && $LIGHTING_PREVIEW

#pragma once
#include "shaderlib/cshader.h"
class hl2rpm_fxaa_ps30_Static_Index
{
public:
	hl2rpm_fxaa_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderStaticTest_hl2rpm_fxaa_ps30 1


class hl2rpm_fxaa_ps30_Dynamic_Index
{
	unsigned int m_nFXAA : 2;
	unsigned int m_nHAS_PACKED_LUMA : 2;
#ifdef _DEBUG
	bool m_bFXAA : 1;
	bool m_bHAS_PACKED_LUMA : 1;
#endif	// _DEBUG
public:
	void SetFXAA( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nFXAA = i;
#ifdef _DEBUG
		m_bFXAA = true;
#endif	// _DEBUG
	}

	void SetHAS_PACKED_LUMA( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_PACKED_LUMA = i;
#ifdef _DEBUG
		m_bHAS_PACKED_LUMA = true;
#endif	// _DEBUG
	}

	hl2rpm_fxaa_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nFXAA = 0;
		m_nHAS_PACKED_LUMA = 0;
#ifdef _DEBUG
		m_bFXAA = false;
		m_bHAS_PACKED_LUMA = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bFXAA && m_bHAS_PACKED_LUMA );
		AssertMsg( !( !m_nFXAA && m_nHAS_PACKED_LUMA ), "Invalid combo combination ( !FXAA && HAS_PACKED_LUMA )" );
		return ( 1 * m_nFXAA ) + ( 2 * m_nHAS_PACKED_LUMA ) + 0;
	}
};

#define shaderDynamicTest_hl2rpm_fxaa_ps30 psh_forgot_to_set_dynamic_FXAA + psh_forgot_to_set_dynamic_HAS_PACKED_LUMA

