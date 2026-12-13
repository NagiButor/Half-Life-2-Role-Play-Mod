//========= HL2RPM ============================================================//
//
// Purpose: Ambient occlusion (SSAO + sky visibility) for the deferred global light.
//
//=============================================================================//

#ifndef DEFERRED_SSAO_H
#define DEFERRED_SSAO_H
#pragma once

class CViewSetup;
class ITexture;

void InitSSAORTs();			// from InitDeferredRTs
void ShutdownSSAO();

// half-res RGBA8888 scratch RT (_rt_hl2rpm_ssao_blur), idle after DeferredSSAO_Render finishes BlurV
ITexture *GetDefRT_SSAOBlur();

// before the lighting passes, after the G-buffer
void DeferredSSAO_Render( const CViewSetup &view );

// the sky visibility needs the weather's top-down occlusion map
bool DeferredSSAO_WantsSkyVisibility();

// resolution of the sky visibility map (weather_render snaps the rainmap to its texel grid)
int DeferredSSAO_GetSkyVisResolution();

// right after the top-down occlusion map was rendered: filters it for the sky visibility
void DeferredSSAO_UpdateSkyVisibility();

#endif // DEFERRED_SSAO_H
