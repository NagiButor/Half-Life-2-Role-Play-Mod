#include "cbase.h"
#include "baseclientrendertargets.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "hl2rpm_itempreview.h"

extern void ShutdownLockpickRT();

class CHL2RPMClientRenderTargets : public CBaseClientRenderTargets
{
	DECLARE_CLASS_GAMEROOT( CHL2RPMClientRenderTargets, CBaseClientRenderTargets );
public:
	virtual void InitClientRenderTargets( IMaterialSystem *pMaterialSystem, IMaterialSystemHardwareConfig *pHardwareConfig )
	{
		CBaseClientRenderTargets::InitClientRenderTargets( pMaterialSystem, pHardwareConfig );
		InitItemPreviewRT( pMaterialSystem );
		NOTE_UNUSED( pHardwareConfig );
	}

	virtual void ShutdownClientRenderTargets( void )
	{
		ShutdownItemPreviewRT();
		ShutdownLockpickRT();
		CBaseClientRenderTargets::ShutdownClientRenderTargets();
	}
};

static CHL2RPMClientRenderTargets g_HL2RPMClientRenderTargets;

IClientRenderTargets *g_pClientRenderTargets = &g_HL2RPMClientRenderTargets;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CHL2RPMClientRenderTargets, IClientRenderTargets, CLIENTRENDERTARGETS_INTERFACE_VERSION, g_HL2RPMClientRenderTargets );
