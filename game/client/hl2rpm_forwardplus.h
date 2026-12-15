//========= HL2RPM ============================================================//
//
// Purpose: Forward+ renderer — mode state, ConVars, unified 4-cascade CSM
//          atlas (Black Mesa CSM 2.0 style), dynamic lamp shadow atlas,
//          rain occlusion map, dual Phong/PBR material routing with automatic
//          PCC room OBBs & PBR asset discovery, and quarter-res volumetrics.
//
//=============================================================================//

#ifndef HL2RPM_FORWARDPLUS_H
#define HL2RPM_FORWARDPLUS_H
#ifdef _WIN32
#pragma once
#endif

#include "convar.h"
#include "mathlib/vmatrix.h"

class CViewSetup;
class IMaterialSystem;
class IMaterial;
class ITexture;
class C_BaseEntity;

// Renderer mode: 0 = Classic Forward, 1 = Forward+
extern ConVar r_forwardplus;

// Forward+ core features & live controls
extern ConVar r_forwardplus_shading;            // 0 = Original Valve (Vanilla), 1 = Source Phong, 2 = Forward+ PBR (live switch!)
extern ConVar r_forwardplus_pbr_delit;          // 0/1: opt-in to pbr/*_delit.vtf ($hdtexture) albedo override in Mode 2 PBR
extern ConVar r_forwardplus_gi;                 // 0/1: use .fpgi Per-ToD baked indirect GI
extern ConVar r_forwardplus_pcc;                // 0/1: Parallax-Corrected Cubemaps (with Per-ToD crossfade)
extern ConVar r_forwardplus_shadows;            // 0/1: real-time dynamic shadows master toggle
extern ConVar r_forwardplus_csm;                // 0/1: 4-cascade real-time sun/moon CSM atlas
extern ConVar r_forwardplus_csm_style;          // 0 = Crisp 4-CSM, 1 = Soft HL2 VRAD-style dynamic 4-CSM
extern ConVar r_forwardplus_csm_static_cascade; // 0 = Off/all-dynamic on High+, 1 = Auto on Low/Med, 2 = Always on
extern ConVar r_forwardplus_csm_debug;          // 0/1: cascade tint debug overlay
extern ConVar r_forwardplus_player_shadow;      // 0/1: full-body local player real-time shadow
extern ConVar r_forwardplus_lamp_shadows;       // 0..3: dynamic lamp shadow atlas quality/count
extern ConVar r_forwardplus_volumetrics_sun;    // 0..3: 0=Off, 1=Low, 2=Med, 3=High
extern ConVar r_forwardplus_volumetrics_lights; // 0..3: 0=Off, 1=Low, 2=Med, 3=High
extern ConVar r_forwardplus_sky_preset;         // "auto" for dynamic ToD, or any stock HL2/EP1/EP2/LC or fplus_* skybox

// Feature queries
bool ForwardPlus_IsEnabled();
bool ForwardPlus_IsPCCEnabled();
bool ForwardPlus_IsDynamicShadowsEnabled();
bool ForwardPlus_IsPlayerShadowEnabled();
bool ForwardPlus_IsCSMActive();
bool ForwardPlus_HasActiveLocalLamps();
bool ForwardPlus_WantsVolumetrics();
bool ForwardPlus_WantsRainMap();

// Forces immediate rebuild of all CSM cascades (called by F1 Light Editor & r_forwardplus_csm_rebuild)
void ForwardPlus_ForceCSMRebuild();

// Render target lifecycle (called from CDeferredClientRenderTargets)
void ForwardPlus_InitRenderTargets( IMaterialSystem *pMaterialSystem );
void ForwardPlus_ShutdownRenderTargets();

// Render state flags for full-body local player shadow casting & shadow entity exclusion
bool ForwardPlus_IsRenderingCSM();
bool ForwardPlus_IsRenderingPlayerRTTShadow();
bool ForwardPlus_IsRenderingFullBodyPlayerShadow();
void ForwardPlus_SetRenderingCSM( bool bActive );
void ForwardPlus_SetRenderingPlayerRTTShadow( bool bActive );
int  ForwardPlus_GetShadowExcludeEntIndex();
void ForwardPlus_SetShadowExcludeEntIndex( int iEntIndex );

// Suppresses Valve's legacy planar RTT shadow decals when covered by Forward+ CSM / lamp shadows
bool ForwardPlus_ShouldSuppressRTTShadow( C_BaseEntity *pEntity );
bool ForwardPlus_ShouldReceiveWorldCSM( const Vector &vecSamplePos );

// Unified 4-cascade CSM atlas (4096x4096 2x2) + Dynamic Lamp shadow atlas (2048x2048) + Rain Occlusion (1024x1024)
static const int FORWARDPLUS_CSM_MAX_CASCADES = 4;
static const int FORWARDPLUS_MAX_SHADOW_LAMPS = 8;
static const int FORWARDPLUS_MAX_ACTIVE_LIGHTS = 16;

struct ForwardPlus_CSMCascadeView_t
{
	int    iCascade;
	int    iViewportX;
	int    iViewportY;
	int    iResolution;
	Vector vecOrigin;
	QAngle angSun;
	float  flHalfExtent;
	float  flZNear;
	float  flZFar;
	float  flSlopeBias;
	float  flConstBias;
	bool   bShouldDraw;
	bool   bStaticOnly; // true when Static Cascade mode renders static world + static props only
};

struct ForwardPlus_LampShadowView_t
{
	int    iSlot;
	int    iViewportX;
	int    iViewportY;
	int    iResolution;
	Vector vecOrigin;
	QAngle angLamp;
	float  flFovDeg;
	float  flZNear;
	float  flZFar;
	float  flSlopeBias;
	float  flConstBias;
	int    iExcludeEntIndex;
	bool   bShouldDraw;
};

struct ForwardPlus_RainMapView_t
{
	Vector vecCenter;
	Vector vecOrigin;
	QAngle angDown;
	float  flSize;
	float  flZNear;
	float  flZFar;
	int    iResolution;
	bool   bShouldDraw;
};

struct ForwardPlus_OrigSunView_t
{
	Vector vecOrigin;
	QAngle angSun;
	float  flHalfExtent;
	float  flZNear;
	float  flZFar;
	float  flSlopeBias;
	float  flConstBias;
	int    iResolution;
	bool   bShouldDraw;
};

// Frame setup & F1 Light Editor / CLightingManager hooks (called in CViewRender::RenderView)
void ForwardPlus_ApplyEditorView( CViewSetup &view, bool bBuildingCubemaps );
bool ForwardPlus_BeginViewFrame( const CViewSetup &mainView );
void ForwardPlus_EndViewFrame();

// Shadow atlas preparation & matrix recording (called in CViewRender::RenderForwardPlusCSM)
int  ForwardPlus_PrepareCSMFrame( const CViewSetup &mainView, ForwardPlus_CSMCascadeView_t outCascades[FORWARDPLUS_CSM_MAX_CASCADES] );
void ForwardPlus_RecordCSMMatrix( int iCascade, const ForwardPlus_CSMCascadeView_t &cv, const VMatrix &matWorldToProj );

int  ForwardPlus_PrepareLampShadows( const CViewSetup &mainView, ForwardPlus_LampShadowView_t outLamps[FORWARDPLUS_MAX_SHADOW_LAMPS] );
void ForwardPlus_RecordLampShadowMatrix( int iSlot, const ForwardPlus_LampShadowView_t &lv, const VMatrix &matWorldToProj );

bool ForwardPlus_PrepareRainMap( const CViewSetup &mainView, ForwardPlus_RainMapView_t &outRain );
void ForwardPlus_RecordRainMapMatrix( const ForwardPlus_RainMapView_t &rv, const VMatrix &matWorldToProj );

// One-time static original-sun depth map (rendered once per map load for authentic Valve lightmap/prop_static indirect stripping)
bool ForwardPlus_PrepareOrigSunDepth( const CViewSetup &mainView, ForwardPlus_OrigSunView_t &outOrig );
void ForwardPlus_RecordOrigSunMatrix( const ForwardPlus_OrigSunView_t &ov, const VMatrix &matWorldToProj );

// Commits all CSM, GI, dynamic lights, lamp atlas, rain map, PCC & shading state to IDeferredExtension
void ForwardPlus_CommitFrameToShaders( const CViewSetup &mainView );
// Commits 1/16-scale 3D skybox view (skyView.origin, live ToD sun/ambient, no main-world CSM/GI/lights/fog)
void ForwardPlus_Commit3DSkyboxView( const CViewSetup &skyView );
// Commits mirrored water reflection view camera basis/origin (and restores main view after DrawExecute)
void ForwardPlus_CommitReflectionView( const CViewSetup &reflView );
void ForwardPlus_RestoreMainViewFrame();

// Stage 6 Quarter-Res Volumetrics (Sun + Dynamic Lights); no-op when both ConVars == 0
void ForwardPlus_RenderVolumetrics( const CViewSetup &mainView );

// Render target accessors
ITexture *ForwardPlus_GetCSMAtlasTexture();
ITexture *ForwardPlus_GetCSMNullTexture();
ITexture *ForwardPlus_GetLampAtlasTexture();
ITexture *ForwardPlus_GetLampNullTexture();
ITexture *ForwardPlus_GetRainMapTexture();
ITexture *ForwardPlus_GetRainMapNullTexture();
ITexture *ForwardPlus_GetOrigSunDepthTexture();
ITexture *ForwardPlus_GetOrigSunNullTexture();
ITexture *ForwardPlus_GetSceneDepthTexture();
ITexture *ForwardPlus_GetDepthQuarterTexture();
ITexture *ForwardPlus_GetVolumTexture( int iIdx );

// Render pipeline hook points
void ForwardPlus_OnPreRender( const CViewSetup &view );
void ForwardPlus_OnPostOpaqueRender( const CViewSetup &view );
void ForwardPlus_OnPostProcess( int x, int y, int w, int h );

#endif // HL2RPM_FORWARDPLUS_H
