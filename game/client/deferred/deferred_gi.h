//========= HL2RPM (Phase 4) ==================================================//
//
// Purpose: Real-Time Half-Res Temporal Multi-Bounce SSGI + Camera Sky Visibility.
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

// Updates camera sky visibility (1 trace/frame) and commits vecParams2.x for volumetrics/motes.
void DeferredGI_UpdateCameraSky( const Vector &origin );
float DeferredGI_GetCameraSky();

// Records current main-view camera state & world->screen matrix for temporal reprojection.
void DeferredGI_SetMainViewMatrix( const Vector &origin, const Vector &fwd, const VMatrix &matWorldToScreenTex );

// Executes Half-Res Temporal Multi-Bounce SSGI (Passes 0..4) and adds energy-conserving
// diffuse bounce directly onto _rt_hl2rpm_scene (ONE, ONE).
void DeferredGI_Render( const CViewSetup &view );

#endif // DEFERRED_GI_H
