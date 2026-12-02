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

void InitPostFXRTs();		// from InitDeferredRTs
void DeferredPostFX_Shutdown();	// the client goes away: the procedural texture must not keep its regenerator

// new map: the eye starts adapted to the first frame
void DeferredPostFX_Reset();

// Flicker-free Linear FP16 HDR bokeh depth of field (runs before tonemapping)
void DeferredPostFX_DrawDoF( const CViewSetup &view, bool bHDRScene = false );

// true when Draw() will run (r_hl2rpm_post + materials ready)
bool DeferredPostFX_IsActive();

// true when CAS sharpening is enabled (post-tonemap FXAA/CAS pass runs even if FXAA is 0)
bool DeferredPostFX_WantsSharpen();

// HDR -> Display sRGB resolve (AgX/ACES/Neutral tonemap + Karis Bloom + Eye Adaptation),
// before post-tonemap FXAA+CAS and HUD.
// pSourceScene != NULL reads directly from _rt_hl2rpm_scene (0 copies).
void DeferredPostFX_Draw( const CViewSetup &view, ITexture *pSourceScene = NULL, int nSrcW = 0, int nSrcH = 0,
	bool bHDRInput = false, bool bPostPassHandlesGrain = false );

// Safely blit the active RGBA16F HDR scene RT into an 8-bit RGBA8888 target (refract / soft-particle depth)
// without illegal D3D9 cross-format StretchRect. Preserves linear->sRGB RGB and raw Alpha.
bool DeferredPostFX_BlitHDRToLDR( IMatRenderContext *pRenderContext, ITexture *pDestTex, const Rect_t *pSrcRect = NULL, const Rect_t *pDstRect = NULL );

// the engine's own HDR exposure / bloom (HDR maps) stay out of the way
bool DeferredPostFX_OwnsExposure();
bool DeferredPostFX_OwnsBloom();

#endif // DEFERRED_POSTFX_H
