#ifndef VIEWRENDER_DEFERRED_H
#define VIEWRENDER_DEFERRED_H

#pragma once

#include "viewrender.h"
#include "deferred/deferred_shared_common.h"

struct DeferredPuddleRequest;

class CDeferredViewRender : public CViewRender
{
	DECLARE_CLASS( CDeferredViewRender, CViewRender );
public:
	CDeferredViewRender();
	virtual			~CDeferredViewRender( void ) {}

	virtual void	Shutdown( void );

	virtual void	RenderView( const CViewSetup &view, int nClearFlags, int whatToDraw );

	void			LevelInit( void );

	void			ResetCascadeDelay();

	bool			ViewDrawSceneDeferred( const CViewSetup &view, int nClearFlags, view_id_t viewID,
										   bool bDrawViewModel, bool temporal );

	void			ViewDrawGBuffer( const CViewSetup &view, bool &bDrew3dSkybox, SkyboxVisibility_t &nSkyboxVisible,
									 bool bDrawViewModel );
	void			ViewDrawComposite( const CViewSetup &view, bool &bDrew3dSkybox, SkyboxVisibility_t &nSkyboxVisible,
									   int nClearFlags, view_id_t viewID, bool bDrawViewModel );
	bool			ViewDrawForwardDeferred( const CViewSetup &view, bool bDrew3dSkybox, SkyboxVisibility_t nSkyboxVisible,
											 view_id_t viewID, bool bDrawViewModel, bool combinedIBL,
											 const DeferredPuddleRequest &puddle );

	void			Draw2DSkyboxDeferred( const CViewSetup &view, SkyboxVisibility_t nSkyboxVisible );
	void			DrawSkyboxComposite( const CViewSetup &view, const bool &bDrew3dSkybox );
	void			DrawWorldComposite( const CViewSetup &view, int nClearFlags, bool bDrawSkybox );

	void			DrawLightShadowView( const CViewSetup &view, int iDesiredShadowmap, def_light_t *l );
	bool			IsMainViewVisDirty() const { return m_bMainViewVisDirty; }
protected:
	void			DrawViewModels( const CViewSetup &view, bool drawViewmodel, bool bGBuffer );

private:

	void ProcessDeferredGlobals( const CViewSetup &view );

	void PerformLighting( const CViewSetup &view, bool bDrew3dSkybox, SkyboxVisibility_t nSkyboxVisible, const deferredLocalProbe_t &probe );

	void BeginRadiosity( const CViewSetup &view );
	void UpdateRadiosityPosition();
	void PerformRadiosityGlobal( int iRadiosityCascade, const CViewSetup &view );
	void EndRadiosity( const CViewSetup &view );
	void DebugRadiosity( const CViewSetup &view );

	void RenderCascadedShadows( const CViewSetup &view, bool bEnableRadiosity, bool bRainMapUpdated );
	bool RenderRainOcclusion( const CViewSetup &view );	// HL2RPM

	float m_flRenderDelay[SHADOW_NUM_CASCADES];

	IMesh *GetRadiosityScreenGrid( const int iCascade );
	IMesh *CreateRadiosityScreenGrid( const Vector2D &vecViewportBase, float flWorldStepSize );

	Vector m_vecRadiosityOrigin[2];
	IMesh *m_pMesh_RadiosityScreenGrid[2];
	CUtlVector< IMesh* > m_hRadiosityDebugMeshList[2];

	// HL2RPM: tracks whether a sub-view (3D skybox, rainmap, non-leaflist shadow) clobbered engine vis
	bool m_bMainViewVisDirty;
};


#endif // VIEWRENDER_DEFERRED_H