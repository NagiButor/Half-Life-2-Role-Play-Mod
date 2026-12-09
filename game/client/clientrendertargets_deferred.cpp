#include "cbase.h"
#include "baseclientrendertargets.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "rendertexture.h"

extern void ShutdownLockpickRT();

class CDeferredClientRenderTargets : public CBaseClientRenderTargets
{
	DECLARE_CLASS_GAMEROOT( CDeferredClientRenderTargets, CBaseClientRenderTargets );
public:
	virtual void InitClientRenderTargets( IMaterialSystem *pMaterialSystem, IMaterialSystemHardwareConfig *pHardwareConfig )
	{
		CBaseClientRenderTargets::InitClientRenderTargets( pMaterialSystem, pHardwareConfig );

		// Legacy _rt_GBuffer0..3 (4x full-frame RGBA16F = 63.28 MiB @ 1080p) are unused by CDeferredViewRender
		// (which owns _rt_defAlbedo/_rt_defProjDepth/_rt_defNormals/_rt_defMaterial in deferred_rt.cpp).
		// InitLockpickRT is also called by deferred_rt.cpp:InitDeferredRTs; keep single allocation there.
		NOTE_UNUSED( pHardwareConfig );
	}

	virtual void ShutdownClientRenderTargets( void )
	{
		for ( int i = 0; i < DEFERRED_GBUFFER_RT_COUNT; ++i )
		{
			m_DeferredGBufferTextures[i].Shutdown();
		}

		ShutdownLockpickRT();

		CBaseClientRenderTargets::ShutdownClientRenderTargets();
	}

private:
	CTextureReference m_DeferredGBufferTextures[DEFERRED_GBUFFER_RT_COUNT];
};

static CDeferredClientRenderTargets g_DeferredClientRenderTargets;

IClientRenderTargets *g_pClientRenderTargets = &g_DeferredClientRenderTargets;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CDeferredClientRenderTargets, IClientRenderTargets, CLIENTRENDERTARGETS_INTERFACE_VERSION, g_DeferredClientRenderTargets );
