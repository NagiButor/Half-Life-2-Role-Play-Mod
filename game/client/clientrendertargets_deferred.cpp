#include "cbase.h"
#include "tier0/icommandline.h"
#include "baseclientrendertargets.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "rendertexture.h"
#include "hl2rpm_itempreview.h"
#include "hl2rpm_forwardplus.h"
#include "deferred/deferred_shared_common.h"

extern void ShutdownLockpickRT();

// A separate D24S8 on the 1024-square reflection costs 4 MiB. Keeping
// it off the main HW depth surface avoids clearing and reconstructing the
// entire scene's Z and sky stencil after every view of water.
static ITexture *s_privateWaterReflection = NULL;
bool DeferredReflectionHasPrivateDepth()
{
	return s_privateWaterReflection && s_privateWaterReflection == GetWaterReflectionTexture();
}

class CDeferredClientRenderTargets : public CBaseClientRenderTargets
{
	DECLARE_CLASS_GAMEROOT( CDeferredClientRenderTargets, CBaseClientRenderTargets );
public:
	virtual void InitClientRenderTargets( IMaterialSystem *pMaterialSystem, IMaterialSystemHardwareConfig *pHardwareConfig )
	{
		s_privateWaterReflection = NULL;
		if ( Deferred_ReadInitialEnabled() )
		{
			ITexture *rt = pMaterialSystem->CreateNamedRenderTargetTextureEx2(
				"_rt_WaterReflection", 1024, 1024, RT_SIZE_PICMIP, pMaterialSystem->GetBackBufferFormat(),
				MATERIAL_RT_DEPTH_SEPARATE, TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_HDR );
			if ( rt && !rt->IsError() )
			{
				s_privateWaterReflection = rt;
				m_WaterReflectionTexture.Init( rt );
				m_WaterRefractionTexture.Init( CreateWaterRefractionTexture( pMaterialSystem ) );
				m_CameraTexture.Init( CreateCameraTexture( pMaterialSystem ) );
			}
		}
		if ( !s_privateWaterReflection )
			CBaseClientRenderTargets::InitClientRenderTargets( pMaterialSystem, pHardwareConfig );

		// Legacy _rt_GBuffer0..3 (4x full-frame RGBA16F = 63.28 MiB @ 1080p) are unused by CDeferredViewRender
		// (which owns _rt_defAlbedo/_rt_defProjDepth/_rt_defNormals/_rt_defMaterial in deferred_rt.cpp).
		// InitItemPreviewRT is safe to call here too so 3D inventory previews work in Forward / Forward+.
		InitItemPreviewRT( pMaterialSystem );

		// Classic can normally switch to Forward+ live. A launch with the
		// existing -noforwardplus flag cannot, so do not reserve two 4K
		// shadow atlases and lamp, rain, GI and volumetric buffers there.
		if ( !Deferred_ReadInitialEnabled() && !CommandLine()->FindParm( "-noforwardplus" ) )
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

		s_privateWaterReflection = NULL;
		CBaseClientRenderTargets::ShutdownClientRenderTargets();
	}

private:
	CTextureReference m_DeferredGBufferTextures[DEFERRED_GBUFFER_RT_COUNT];
};

static CDeferredClientRenderTargets g_DeferredClientRenderTargets;

IClientRenderTargets *g_pClientRenderTargets = &g_DeferredClientRenderTargets;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CDeferredClientRenderTargets, IClientRenderTargets, CLIENTRENDERTARGETS_INTERFACE_VERSION, g_DeferredClientRenderTargets );
