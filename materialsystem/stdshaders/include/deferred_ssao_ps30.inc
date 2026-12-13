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
class deferred_ssao_ps30_Static_Index
{
public:
	deferred_ssao_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderStaticTest_deferred_ssao_ps30 1


class deferred_ssao_ps30_Dynamic_Index
{
	unsigned int m_nHAS_SKYVIS : 2;
#ifdef _DEBUG
	bool m_bHAS_SKYVIS : 1;
#endif	// _DEBUG
public:
	void SetHAS_SKYVIS( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nHAS_SKYVIS = i;
#ifdef _DEBUG
		m_bHAS_SKYVIS = true;
#endif	// _DEBUG
	}

	deferred_ssao_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
		m_nHAS_SKYVIS = 0;
#ifdef _DEBUG
		m_bHAS_SKYVIS = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bHAS_SKYVIS );
		return ( 1 * m_nHAS_SKYVIS ) + 0;
	}
};

#define shaderDynamicTest_deferred_ssao_ps30 psh_forgot_to_set_dynamic_HAS_SKYVIS

