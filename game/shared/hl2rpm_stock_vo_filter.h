//========= HL2RPM ============================================================//
//
// Shared filter suppressing all built-in Valve HL2 / Ep1 / Ep2 / Lost Coast
// stock NPC voiceovers, vocal pain/death reactions, and stock sentences.txt
// speech while preserving 100% of HL2RPM custom audio (dialogs/*, barks, music,
// footsteps, gear, weapons, creatures, ambient).
//
//=============================================================================//
#ifndef HL2RPM_STOCK_VO_FILTER_H
#define HL2RPM_STOCK_VO_FILTER_H
#pragma once

class ConVar;
extern ConVar rpm_mute_stock_vo;

bool RPM_IsBlockedStockVoiceWave( const char *pszWave );
bool RPM_IsBlockedStockSentence( const char *pszSentenceOrGroup );

#endif // HL2RPM_STOCK_VO_FILTER_H
