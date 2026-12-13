#include "cbase.h"
#include "baseclientrendertargets.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "rendertexture.h"
#include "hl2rpm_itempreview.h"
#include "hl2rpm_forwardplus.h"
#include "deferred/deferred_shared_common.h"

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
		// InitItemPreviewRT is safe to call here too so 3D inventory previews work in Forward / Forward+.
		InitItemPreviewRT( pMaterialSystem );

		// Allocate Forward+ shadow RTs only when Deferred is NOT enabled (saves VRAM in Deferred mode).
		if ( !Deferred_ReadInitialEnabled() )
		{
			ForwardPlus_InitRenderTargets( pMaterialSystem );
		}

		NOTE_UNUSED( pHardwareConfig );
	}

	virtual void ShutdownClientRenderTargets( void )
	{
		for ( int i = 0; i < DEFERRED_GBUFFER_RT_COUNT; ++i )
		{
			m_DeferredGBufferTextures[i].Shutdown();
		}

		ShutdownLockpickRT();
		ShutdownItemPreviewRT();
		ForwardPlus_ShutdownRenderTargets();

		CBaseClientRenderTargets::ShutdownClientRenderTargets();
	}

private:
	CTextureReference m_DeferredGBufferTextures[DEFERRED_GBUFFER_RT_COUNT];
};

static CDeferredClientRenderTargets g_DeferredClientRenderTargets;

IClientRenderTargets *g_pClientRenderTargets = &g_DeferredClientRenderTargets;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CDeferredClientRenderTargets, IClientRenderTargets, CLIENTRENDERTARGETS_INTERFACE_VERSION, g_DeferredClientRenderTargets );
