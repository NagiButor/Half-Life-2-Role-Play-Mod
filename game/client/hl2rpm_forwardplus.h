//========= HL2RPM ============================================================//
//
// Purpose: Forward+ renderer — mode state, ConVars, Parallax-Corrected
//          Cubemaps (PCC), Dynamic Local-Light RTT + Full-Body Player Shadows,
//          and 2-Cascade Real-Time Sun Shadow Maps (CSM).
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

// Forward+ features
extern ConVar r_forwardplus_pcc;
extern ConVar r_forwardplus_shadows;
extern ConVar r_forwardplus_csm;
extern ConVar r_forwardplus_player_shadow;

// Feature queries
bool ForwardPlus_IsEnabled();
bool ForwardPlus_IsPCCEnabled();
bool ForwardPlus_IsDynamicShadowsEnabled();
bool ForwardPlus_IsPlayerShadowEnabled();
bool ForwardPlus_IsCSMActive();
bool ForwardPlus_HasActiveLocalLamps();

// Render target lifecycle (called from CHL2RPMClientRenderTargets)
void ForwardPlus_InitRenderTargets( IMaterialSystem *pMaterialSystem );
void ForwardPlus_ShutdownRenderTargets();

// Render state flags for full-body local player shadow casting
bool ForwardPlus_IsRenderingCSM();
bool ForwardPlus_IsRenderingPlayerRTTShadow();
bool ForwardPlus_IsRenderingFullBodyPlayerShadow();
void ForwardPlus_SetRenderingCSM( bool bActive );
void ForwardPlus_SetRenderingPlayerRTTShadow( bool bActive );

// Returns true when an outdoor entity is covered by CSM sun shadows so duplicate RTT decals can be suppressed
bool ForwardPlus_ShouldSuppressRTTShadow( C_BaseEntity *pEntity );

// Returns true when a dynamic model or viewmodel is lit by sunlight and should receive static-world CSM shadows
bool ForwardPlus_ShouldReceiveWorldCSM( const Vector &vecSamplePos );

// CSM cascade setup & execution hooks (called from viewrender.cpp)
static const int FORWARDPLUS_CSM_CASCADES = 2;
static const int FORWARDPLUS_MAX_LAMPS = 3;

struct ForwardPlus_CSMCascade_t
{
	Vector vecOrigin;
	Vector vecWorldOrigin;
	QAngle angSun;
	float  flHalfExtent;
	float  flWorldHalfExtent;
	float  flZNear;
	float  flZFar;
	float  flWorldZNear;
	float  flWorldZFar;
	int    nResolution;
	bool   bUpdateWorld;
};

struct ForwardPlus_LampView_t
{
	Vector vecOrigin;
	QAngle angLamp;
	float  flFovDeg;
	float  flZNear;
	float  flZFar;
	int    nResolution;
	bool   bUpdateWorld;
	bool   bActive;
};

bool ForwardPlus_BeginCSMFrame( const CViewSetup &mainView, ForwardPlus_CSMCascade_t outCascades[FORWARDPLUS_CSM_CASCADES] );
void ForwardPlus_RecordCSMMatrix( int iCascade, bool bWorld, const VMatrix &matView, const VMatrix &matProj );
void ForwardPlus_ApplyCSMFullscreen( const CViewSetup &mainView );
IMaterial *ForwardPlus_PrepareCSMModelMaterial( const CViewSetup &mainView, bool bIsViewModel );

int  ForwardPlus_BeginLampFrame( const CViewSetup &mainView, ForwardPlus_LampView_t outLamps[FORWARDPLUS_MAX_LAMPS] );
void ForwardPlus_RecordLampMatrix( int iLamp, bool bWorld, const VMatrix &matView, const VMatrix &matProj );
void ForwardPlus_ApplyLampsFullscreen( const CViewSetup &mainView );
IMaterial *ForwardPlus_PrepareLampModelMaterial( int iSlot, bool bIsViewModel, Vector &outLampPos, float &outLampRadius );

ITexture *ForwardPlus_GetSceneDepthTexture();
ITexture *ForwardPlus_GetCSMDummyTexture( int iCascade = 0 );
ITexture *ForwardPlus_GetCSMDepthTexture( int iCascade, bool bWorld );
ITexture *ForwardPlus_GetLampDummyTexture();
ITexture *ForwardPlus_GetLampDepthTexture( int iLamp, bool bWorld );

// Render pipeline hook points
void ForwardPlus_OnPreRender( const CViewSetup &view );
void ForwardPlus_OnPostOpaqueRender( const CViewSetup &view );
void ForwardPlus_OnPostProcess( int x, int y, int w, int h );

#endif // HL2RPM_FORWARDPLUS_H
