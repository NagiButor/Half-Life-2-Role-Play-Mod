// Wire order for the existing RPMPrompt user message. For confirmations,
// name describes the choice, and key holds an optional timetable line.
// PV_NPC_ACTION uses name for the resident and key for a short action.
#ifndef HL2RPM_PROMPT_H
#define HL2RPM_PROMPT_H
#pragma once

enum RPMPromptVerb_t
{
	PV_NONE, PV_TALK, PV_SEARCH, PV_OPEN, PV_OPEN_DOOR, PV_CLOSE_DOOR,
	PV_TAKE, PV_USE, PV_SIT, PV_LIE, PV_LEAN, PV_STAND, PV_REST,
	PV_CONFIRM, PV_BOARD, PV_READ, PV_NPC_ACTION
};

#endif
