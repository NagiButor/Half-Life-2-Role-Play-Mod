// ALL SKIP STATEMENTS THAT AFFECT THIS SHADER!!!
// defined $HDRTYPE && defined $HDRENABLED && !$HDRTYPE && $HDRENABLED
// defined $PIXELFOGTYPE && defined $WRITEWATERFOGTODESTALPHA && ( $PIXELFOGTYPE != 1 ) && $WRITEWATERFOGTODESTALPHA
// defined $LIGHTING_PREVIEW && defined $HDRTYPE && $LIGHTING_PREVIEW && $HDRTYPE != 0
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPTINT && $LIGHTING_PREVIEW && $FASTPATHENVMAPTINT
// defined $LIGHTING_PREVIEW && defined $FASTPATHENVMAPCONTRAST && $LIGHTING_PREVIEW && $FASTPATHENVMAPCONTRAST
// defined $LIGHTING_PREVIEW && defined $FASTPATH && $LIGHTING_PREVIEW && $FASTPATH
// ($FLASHLIGHT || $FLASHLIGHTSHADOWS) && $LIGHTING_PREVIEW

#pragma once
#include "shaderlib/cshader.h"
class hl2rpm_csm_ps30_Static_Index
{
	unsigned int m_nDEBUG_MODE : 2;
#ifdef _DEBUG
	bool m_bDEBUG_MODE : 1;
#endif	// _DEBUG
public:
	void SetDEBUG_MODE( int i )
	{
		Assert( i >= 0 && i <= 1 );
		m_nDEBUG_MODE = i;
#ifdef _DEBUG
		m_bDEBUG_MODE = true;
#endif	// _DEBUG
	}

	hl2rpm_csm_ps30_Static_Index( IShaderShadow* pShaderShadow, IMaterialVar** params )
	{
		m_nDEBUG_MODE = 0;
#ifdef _DEBUG
		m_bDEBUG_MODE = false;
#endif	// _DEBUG
	}

	int GetIndex() const
	{
		Assert( m_bDEBUG_MODE );
		return ( 1 * m_nDEBUG_MODE ) + 0;
	}
};

#define shaderStaticTest_hl2rpm_csm_ps30 psh_forgot_to_set_static_DEBUG_MODE


class hl2rpm_csm_ps30_Dynamic_Index
{
public:
	hl2rpm_csm_ps30_Dynamic_Index( IShaderDynamicAPI* pShaderAPI )
	{
	}

	int GetIndex() const
	{
		return 0;
	}
};

#define shaderDynamicTest_hl2rpm_csm_ps30 1

