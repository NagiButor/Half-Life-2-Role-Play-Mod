
#include "deferred_includes.h"

#include "tier0/memdbgon.h"

ConVar r_deferred_radiosity_multiplier( "r_deferred_radiosity_multiplier", "0.4" );

ConVar r_deferred_shadow_dither_strength( "r_deferred_shadow_dither_strength", "0.25", FCVAR_ARCHIVE,
	"Shadow micro-dither strength in texels (0=off). Applied to CSM/spot/point shadow sampling." );

bool IsDeferredHWMorphDisabled()
{
	return GetDeferredExt() && GetDeferredExt()->IsDeferredLightingEnabled();
}

void GetTexcoordSettings( const bool bDecal, const bool bMultiBlend, int &iNumTexcoords, int **iTexcoordDim )
{
	static int iDimDefault[] = {
		2, 0, 3,
	};

	static int iDimMultiBlend[] = {
		2, 2, 0, 4,
		4, 4, 4, 4,
	};

	if ( bMultiBlend )
	{
		*iTexcoordDim = iDimMultiBlend;
		iNumTexcoords = 8;
	}
	else if ( bDecal )
	{
		*iTexcoordDim = iDimDefault;
		iNumTexcoords = 3;
	}
	else
	{
		*iTexcoordDim = iDimDefault;
		iNumTexcoords = 1;
	}
}
