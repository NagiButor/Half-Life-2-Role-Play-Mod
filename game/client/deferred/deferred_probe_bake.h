// A development capture uses the actual main Deferred view, including VRAD,
// the clock, cascades and the sky. Only armed views can incur a readback.
#ifndef MERIDIAN_DEFERRED_PROBE_BAKE_H
#define MERIDIAN_DEFERRED_PROBE_BAKE_H
#ifdef _WIN32
#pragma once
#endif

class C_BaseAnimating;
class CViewSetup;
class ITexture;

// The offline tour must hold its camera and weather for all six faces.
bool DeferredProbe_Pending();
bool DeferredProbe_IsFixedProp( C_BaseAnimating *prop );
bool DeferredProbe_BeginFace( CViewSetup &view, bool hdr );
void DeferredProbe_ReadFace( ITexture *pScene );

#endif
