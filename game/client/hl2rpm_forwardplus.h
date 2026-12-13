//========= HL2RPM ============================================================//
//
// Purpose: Forward+ renderer — mode state, ConVars, Parallax-Corrected
//          Cubemaps (PCC), and lifecycle hook points for Forward+ upgrades.
//
//=============================================================================//

#ifndef HL2RPM_FORWARDPLUS_H
#define HL2RPM_FORWARDPLUS_H
#ifdef _WIN32
#pragma once
#endif

#include "convar.h"

class CViewSetup;

// Renderer mode: 0 = Classic Forward, 1 = Forward+
extern ConVar r_forwardplus;

// Forward+ feature: Parallax-Corrected Cubemaps (0 = off, 1 = on)
extern ConVar r_forwardplus_pcc;

// Returns true when Forward+ mode is selected and allowed (not disabled via -noforwardplus).
bool ForwardPlus_IsEnabled();

// Returns true when Forward+ Parallax-Corrected Cubemaps should be active.
bool ForwardPlus_IsPCCEnabled();

// Render pipeline hook points.
void ForwardPlus_OnPreRender( const CViewSetup &view );
void ForwardPlus_OnPostOpaqueRender( const CViewSetup &view );
void ForwardPlus_OnPostProcess( int x, int y, int w, int h );

#endif // HL2RPM_FORWARDPLUS_H
