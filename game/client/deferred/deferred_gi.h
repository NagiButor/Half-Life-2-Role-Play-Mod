//========= HL2RPM (Phase 4) ==================================================//
//
// Purpose: Real-Time Quarter-Res Temporal Multi-Bounce SSGI + Camera Sky Visibility.
//
//=============================================================================//

#ifndef DEFERRED_GI_H
#define DEFERRED_GI_H
#pragma once

class Vector;
class VMatrix;
class CViewSetup;

void InitGIRTs();
void ShutdownGI();

void DeferredGI_Reset();
void DeferredGI_OnRTContentLost();

// Notify the temporal filter when a named light changes registration.
void DeferredGI_LightSwitched( const Vector &origin, float radius );

// Updates camera sky visibility (1 trace/frame) and commits vecParams2.x for volumetrics.
void DeferredGI_UpdateCameraSky( const Vector &origin );
float DeferredGI_GetCameraSky();

// Records current main-view camera state & world->screen matrix for temporal reprojection.
void DeferredGI_SetMainViewMatrix( const Vector &origin, const Vector &fwd, const VMatrix &matWorldToScreenTex );

// Estimate indirect light at quarter resolution. The mirror pass normally
// applies it at scene resolution. Pass 4 is used for diagnostics.
void DeferredGI_Render( const CViewSetup &view );

#endif // DEFERRED_GI_H
