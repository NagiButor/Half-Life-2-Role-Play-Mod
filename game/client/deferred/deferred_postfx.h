//========= HL2RPM ============================================================//
//
// Purpose: Linear FP16 HDR Post-processing of the final frame for the deferred
//          renderer: eye adaptation, Karis HDR bloom, AgX / ACES / Khronos PBR
//          Neutral filmic tonemapping, grading, lens effects, HDR bokeh DoF.
//
//=============================================================================//

#ifndef DEFERRED_POSTFX_H
#define DEFERRED_POSTFX_H
#pragma once

class CViewSetup;
class ITexture;
class IMatRenderContext;
struct Rect_t;
class IClientRenderable;
void DeferredMotion_Enable( bool enabled );
void DeferredMotion_BeginGBuffer();
void DeferredMotion_EndGBuffer();
bool DeferredMotion_PushObject( IClientRenderable *renderable );
void DeferredMotion_PopObject();


void InitPostFXRTs();		// from InitDeferredRTs
void DeferredPostFX_Shutdown();	// the client goes away: the procedural texture must not keep its regenerator

// new map: the eye starts adapted to the first frame
void DeferredPostFX_Reset();
void DeferredPostFX_SetSMAAInputs( ITexture *edges, ITexture *blend );
void DeferredPostFX_ResetTAA();
void DeferredPostFX_LightingCut();

// Linear FP16 HDR Temporal Anti-Aliasing (TAA):
//   - Call DeferredPostFX_ApplyTAAJitter() on worldView BEFORE SetupMain3DView / ProcessDeferredGlobals
//   - Call DeferredPostFX_SetTAAViewMatrices() inside ProcessDeferredGlobals with the UNJITTERED matWorldToScreenTex
//   - Call DeferredPostFX_DrawTAA() on finished Linear FP16 HDR pSceneRT BEFORE DoF & Tonemapping;
//     returns the resolved ping-pong history RT (pass directly to DeferredPostFX_Draw, 0 extra copies!) or NULL on fallback.
bool DeferredPostFX_CanDrawTAA( int w, int h, bool hdr );
int DeferredPostFX_ApplyTAAJitter( CViewSetup &worldView );
void DeferredPostFX_SetTAAViewMatrices( const Vector &origin, const Vector &fwd, float flFov, const VMatrix &matUnjitteredW2S );
ITexture *DeferredPostFX_DrawTAA( const CViewSetup &view, ITexture *pSourceScene, bool bHDRScene );

// Flicker-free Linear FP16 HDR bokeh depth of field (runs before tonemapping)
bool DeferredPostFX_DrawDoF( const CViewSetup &view, bool bHDRScene = false, ITexture *pResolved = NULL );

// true when DrawDoF() will actively blur this frame (read-only predicate for volumetric fusion gating)
bool DeferredPostFX_WillDrawDoF();

// true when Draw() will run (r_hl2rpm_post + materials ready)
bool DeferredPostFX_IsActive();

// true when HDR bloom pyramid will run for a scene of size (nSrcW x nSrcH)
bool DeferredPostFX_WantsBloom( int nSrcW, int nSrcH );

// true when CAS sharpening is enabled (post-tonemap FXAA/CAS pass runs even if FXAA is 0)
bool DeferredPostFX_WantsSharpen();

// HDR -> Display sRGB resolve (AgX/ACES/Neutral tonemap + Karis Bloom + Eye Adaptation),
// before post-tonemap FXAA+CAS and HUD.
// pSourceScene != NULL reads directly from _rt_hl2rpm_scene (0 copies).
// bFuseVol == true fuses quarter-res _rt_defVolumetrics0 into Lum0, BloomPre, and Final combine.
// pHalfScene != NULL supplies a post-IBL/effects S/2 bilinear copy for Lum0 and BloomPre.
enum DeferredResolve_t
{
	RESOLVE_DISPLAY,
	RESOLVE_DIRECTIONAL,
	RESOLVE_TEMPORAL
};

bool DeferredPostFX_Draw( const CViewSetup &view, ITexture *pSourceScene = NULL, int nSrcW = 0, int nSrcH = 0,
	bool bHDRInput = false, bool bPostPassHandlesGrain = false, bool bFuseVol = false, ITexture *pHalfScene = NULL, DeferredResolve_t resolve = RESOLVE_DISPLAY,
	bool bCombineColor = false );

// Safely blit the active RGBA16F HDR scene RT into an 8-bit RGBA8888 target (refract / soft-particle depth)
// without illegal D3D9 cross-format StretchRect. Preserves linear->sRGB RGB and raw Alpha.
bool DeferredPostFX_BlitHDRToLDR( IMatRenderContext *pRenderContext, ITexture *pDestTex, const Rect_t *pSrcRect = NULL, const Rect_t *pDstRect = NULL );
bool DeferredPostFX_BlitHDRToLDR( IMatRenderContext *pRenderContext, ITexture *pDestTex, const Rect_t *pSrcRect, const Rect_t *pDstRect, ITexture *pResolved );

// the engine's own HDR exposure / bloom (HDR maps) stay out of the way
bool DeferredPostFX_OwnsExposure();
bool DeferredPostFX_OwnsBloom();

#endif // DEFERRED_POSTFX_H
