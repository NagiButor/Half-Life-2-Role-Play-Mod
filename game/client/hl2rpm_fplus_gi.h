//========= HL2RPM ============================================================//
//
// Purpose: Forward+ Per-Time-of-Day Baked 3D SH Irradiance Volume (.fpgi)
//          and Per-Time-of-Day Parallax-Corrected Cubemaps (PCC).
//
//=============================================================================//

#ifndef HL2RPM_FPLUS_GI_H
#define HL2RPM_FPLUS_GI_H
#ifdef _WIN32
#pragma once
#endif

#include "mathlib/vector.h"

class CViewSetup;
class IMaterialSystem;
class ITexture;

// 8 Time-of-Day GI slots: 00:00, 05:30, 08:30, 12:00, 16:00, 18:15, 20:00, Overcast
static const int FPLUS_GI_TOD_SLOTS = 8;
static const int FPLUS_GI_SLOT_OVERCAST = 7;

// 5 Time-of-Day PCC cubemap slots: 00:00 Night, 05:30 Dawn, 12:00 Day, 18:15 Sunset, Overcast
static const int FPLUS_PCC_TOD_SLOTS = 5;
static const int FPLUS_PCC_SLOT_OVERCAST = 4;

void PickGIBracketSlots( float flHour, int &outSlotA, int &outSlotB, float &outTimeAlpha );

struct ForwardPlus_GIGridInfo_t
{
	bool   bValid;              // true when baked .fpgi atlas is loaded/baked and active
	Vector vecGridOrigin;       // world-space AABB min of probe grid
	Vector vecGridInvExtent;    // 1.0 / (max - min) per axis
	int    nDims[3];            // probe dimensions (nx, ny, nz), up to 48x48x16
	int    nAtlasWidth;         // RGBA16F tiled slice atlas width in texels
	int    nAtlasHeight;        // RGBA16F tiled slice atlas height in texels
	int    nSlicesPerRow;       // Z slices packed per atlas row
	float  flSkyVisRainScale;   // sky-visibility scale factor for ambient/rain masking
};

struct ForwardPlus_PCCProbe_t
{
	int    ix, iy, iz;
	Vector vecOrigin;
	Vector vecBoxMin;
	Vector vecBoxMax;
	float  obb1[4];
	float  obb2[4];
	float  obb3[4];
	bool   bOutdoor;
	bool   bHasToDCubemaps;     // true if per-ToD VTFs exist on disk for this probe
};

// Render target lifecycle (called from ForwardPlus_InitRenderTargets / ShutdownRenderTargets)
void ForwardPlusGI_InitRenderTargets( IMaterialSystem *pMaterialSystem );
void ForwardPlusGI_ShutdownRenderTargets();
void ForwardPlusGI_OnRTContentLost();

// Level lifecycle & per-frame GI ToD/weather blend update
void ForwardPlusGI_LevelInit();
void ForwardPlusGI_LevelShutdown();
void ForwardPlusGI_Update(
	float flHour,
	float flOvercast,
	const Vector &vecSunDir,
	const Vector &vecSunColor,
	const Vector &vecSkyZenith,
	const Vector &vecSkyHorizon,
	bool bInteriorMap );

// Runtime GPU atlas & grid queries (for committing to IDeferredExtension / FPLUS_BRUSH / FPLUS_MODEL)
ITexture *ForwardPlusGI_GetActiveAtlas();
const ForwardPlus_GIGridInfo_t &ForwardPlusGI_GetGridInfo();
bool ForwardPlusGI_IsBakedAndActive();

// Programmatic bake API (F1 UI button + console commands fplus_bake_gi / fplus_bake_pcc / fplus_bake_all)
void ForwardPlus_StartBakeGI();
void ForwardPlus_StartBakePCC();
void ForwardPlus_StartBakeAll();
void ForwardPlus_CancelBake();
bool ForwardPlus_IsBaking();

// Returns true while any GI or PCC bake is active; fills pflFraction in [0..1] and status string.
bool ForwardPlus_GetBakeProgress( float *pflFraction, char *pszStatusOut, int nStatusBufSize );

// Per-Time-of-Day Parallax-Corrected Cubemaps (PCC)
void ForwardPlus_SyncPCCProbesFromMap();
int  ForwardPlus_GetPCCProbeCount();
const ForwardPlus_PCCProbe_t *ForwardPlus_GetPCCProbe( int iProbeIdx );
// A material can outlive the level that patched its $envmap.
bool ForwardPlus_ParseMapCubemap( const char *texture, int &x, int &y, int &z );
int  ForwardPlus_FindPCCProbeByCoords( int ix, int iy, int iz );
int  ForwardPlus_FindNearestPCCProbe( const Vector &vecPos );

void ForwardPlus_GetToDCubemapName( int index, int slot, char *name, int size );

// Queries bracketing ToD cubemap textures & blend factor [0..1] for probe iProbeIdx.
// Returns false if probe has no baked ToD cubemaps (caller falls back to stock $envmap).
bool ForwardPlus_GetToDCubemaps(
	int iProbeIdx,
	float flHour,
	float flOvercast,
	ITexture **ppTexA,
	ITexture **ppTexB,
	float *pflBlend );

// Convenience query by world position (finds nearest PCC probe, useful for FPLUS_MODEL dynamic entities).
bool ForwardPlus_GetToDCubemapsForPos(
	const Vector &vecPos,
	float flHour,
	float flOvercast,
	ITexture **ppTexA,
	ITexture **ppTexB,
	float *pflBlend,
	int *pOutProbeIdx = NULL );

// True ONLY inside the active face-capture draw call (disables envmap reflections to prevent feedback).
bool ForwardPlus_IsCapturingCubemaps();

// True while a multi-frame stepped ToD PCC cubemap bake is in progress.
bool ForwardPlus_IsCubemapCapturePending();

// Executes one non-blocking stepped cubemap face/probe capture from viewrender.cpp.
void ForwardPlus_RenderCubemapCaptureStep( const CViewSetup &mainView );

#endif // HL2RPM_FPLUS_GI_H
