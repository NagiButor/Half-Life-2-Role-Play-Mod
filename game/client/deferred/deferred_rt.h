#ifndef DEFERRED_RT_H
#define DEFERRED_RT_H

class ITexture;

float GetDepthMapDepthResolution( float zDelta );
float GetProjShadowDepthStep();
void DefRTsOnModeChanged();
void InitDeferredRTs( bool bInitial = false );
void RequestDeferredRTRefresh( bool bFrameSetting = false );
void ServiceDeferredRTRefresh();
void DeferredRTContentsInvalidated();
int DeferredAA_GetLastMode( int &historyWidth, int &historyHeight );

// HL2RPM: render scale & Linear FP16 HDR scene target (_rt_hl2rpm_scene / _rt_hl2rpm_scenecopy).
// When HDR scene is active (default), the 3D view renders in linear RGBA16F both at 1.0x native
// and at <1.0x render scale, then resolves to the backbuffer via AgX/ACES tonemapping.
bool DeferredRenderScale_IsActive();
bool DeferredHDRScene_IsActive();
bool DeferredObjectMotion_IsActive();
void DeferredRenderScale_GetFrameSize( int &w, int &h );	// the 3D frame (the back buffer when not scaled)
float DeferredRenderScale_GetScale();						// frame width / back buffer width (1 when not scaled)
ITexture *GetDefRT_Scene();									// the 3D scene RT (RGBA16F HDR, scaled or temporal LDR), else NULL
ITexture *GetDefRT_SceneCopy();								// matching copy of it for DoF, SSR, Glass, SSGI, refract blit
ITexture *GetDefRT_SceneHalf();								// half-res (S/2) bilinear scene copy for SSGI, SSR, REFLECTVIEW, bloom_pre
ITexture *GetDefRT_PostLDR();								// 32-bit RGBA8888 post-tonemap intermediate for FXAA/SMAA (alpha carries packed luma)
ITexture *GetDefRT_SMAAEdges();								// 32-bit RGBA8888 SMAA 1x pass-0 edge buffer (shares main depth-stencil)
ITexture *GetDefRT_SMAABlend();								// 32-bit RGBA8888 SMAA 1x pass-1 blending weight buffer (shares main depth-stencil)
ITexture *GetDefRT_TAAHist( int index );					// Native or scaled TAA histories (0 / 1), FP16 for HDR
ITexture *GetDefRT_TAADepthPrev();							// Frame-sized R32F previous-frame linear depth for TAA disocclusion rejection
// a render target the size of the 3D frame / iDivisor (1 or 4) - what the deferred passes draw
ITexture *CreateFrameSizedRT( const char *pszName, int iDivisor, int iFormat, int iDepth, unsigned int nFlags );

ITexture *GetDefRT_Normals();
ITexture *GetDefRT_Depth();
ITexture *GetDefRT_Albedo();
ITexture *GetDefRT_Specular();
ITexture *GetDefRT_Material();
ITexture *GetDefRT_LightCtrl();
ITexture *GetDefRT_Lightaccum();

ITexture *GetDefRT_VolumePrepass();
ITexture *GetDefRT_VolumetricsBuffer( int index );
ITexture *GetDefRT_ShaftLayer( int index );

ITexture *GetDefRT_SkyAtmoLUT();
ITexture *GetDefRT_SkyAtmoTransmittanceLUT();
ITexture *GetDefRT_SkyAtmoMultiScatteringLUT();
ITexture *GetDefRT_SkyAtmoSkyViewLUT();

// HL2RPM (Phase 3): Depth Pyramid, Dynamic Prefiltered Sky IBL, Unified 2-Tier SSR
ITexture *GetDefRT_DepthMip();
ITexture *GetDefRT_DepthQuarter();
ITexture *GetDefRT_SkyIBLSrc();
ITexture *GetDefRT_SkyIBL();
ITexture *GetDefRT_SSR();
ITexture *GetDefRT_ProbeMix();
ITexture *GetDefRT_ReflectTable();
ITexture *GetDefRT_SSRBlur();
ITexture *GetDefRT_PuddleRefl();
ITexture *GetDefRT_EnvFace();
ITexture *GetDefRT_EnvFaces();
ITexture *GetDefRT_EnvIBLSrc();
ITexture *GetDefRT_EnvIBL();
void GetDefRT_DepthMipLayout( int &wHalf, int &hHalf, int &atlasW, int &atlasH );

ITexture *GetDefRT_RadiosityBuffer( int index );
ITexture *GetDefRT_RadiosityNormal( int index );

int GetShadowResolution_Spot();
int GetShadowResolution_Point();

#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
int GetShadowResolution_Spot_LOD1();
int GetShadowResolution_Spot_LOD2();


int GetShadowResolution_Point_LOD1();
int GetShadowResolution_Point_LOD2();
#endif

ITexture *GetShadowColorRT_Ortho( int index );
ITexture *GetShadowDepthRT_Ortho( int index );
ITexture *GetShadowNullRT_Ortho();

ITexture *GetShadowColorRT_Proj( int index );
ITexture *GetShadowDepthRT_Proj( int index );
// HL2RPM: what the light pass reads from a spot shadow slot unless a lamp's own map is put there
ITexture *GetShadowSampleRT_Proj( int index );

// HL2RPM: the pool of spot shadow maps kept between frames (deferred_shadowcache.cpp)
#define MAX_SHADOW_CACHE_PROJ	24
int GetNumShadowCacheRT_Proj();
ITexture *GetShadowCacheRT_Proj( int index );

ITexture *GetShadowColorRT_DP( int index );
ITexture *GetShadowDepthRT_DP( int index );
// HL2RPM: what the light pass reads from a point shadow slot unless a lamp's own cached atlas is bound
ITexture *GetShadowSampleRT_DP( int index );

// HL2RPM: the pool of point-light cube shadow atlases kept between frames (deferred_shadowcache.cpp)
#define MAX_SHADOW_CACHE_DP		12
int GetNumShadowCacheRT_DP();
ITexture *GetShadowCacheRT_DP( int index );

ITexture *GetProjectableVguiRT( int index );

ITexture *GetRadiosityAlbedoRT_Ortho( int index );
ITexture *GetRadiosityNormalRT_Ortho( int index );

// HL2RPM
bool AreRadiosityRTsAvailable();

#endif
