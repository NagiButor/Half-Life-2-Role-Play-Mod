#ifndef DIALOG_DEFINITIONS_H
#define DIALOG_DEFINITIONS_H

#include "cbase.h"

class CBasePlayer;

namespace DialogDefinitions
{
    struct DSDialogOption
    {
        char text[256];
        int nextId;
        int flags;
        char serverSequenceName[128];
        bool spoils;
        bool trade;                 // HL2RPM: the dialog closes and the NPC's trade window opens
        // HL2RPM (Creation Kit): conditions (unmet: hidden, or shown greyed with show_unmet), a skill /
        // attribute check ("[Speech 50]": passed -> next + actions, failed -> fail_next + fail_actions,
        // check_once: tried once, then hidden), actions; blocks owned by RPMLogic::POOL_DIALOGS
        KeyValues *pConds;
        KeyValues *pCheck;
        KeyValues *pActions;
        KeyValues *pFailActions;
        int failNextId;
        bool checkOnce;
        bool showUnmet;
        char grantQuestId[64];
        char completeQuestId[64];
        char failQuestId[64];
        char setQuestStageId[64];
        int setQuestStage;
        int requireReputation;
        char requireQuestId[64];
        int requireQuestStage;
        char requireQuestStateId[64];
        int requireQuestState;
        char afterLine[256];
        char afterChoreography[256];
        char afterSoundName[256];
        char afterSequenceName[256];
        int afterNextId;
    };

    struct DSDialogNode
    {
        int id;
        CUtlString speakerLine;
        CUtlString choreography;
        CUtlString soundName;
        CUtlString sequenceName;
        float optionDelaySeconds;
        bool optionDelayAuto;
        CUtlVector<DSDialogOption> options;
        int autoNextId;
        bool autoClose;
        CUtlString serverSequenceName;
        bool spoils;
        KeyValues *pGreeting;       // optional entry conditions, owned by POOL_DIALOGS
        KeyValues *pActions;        // HL2RPM: run when the line is shown (RPMLogic::POOL_DIALOGS)
    };

    struct DSDialog
    {
        CUtlString entityName;
        CUtlString displayName;     // HL2RPM: name in the dialog and loot windows (localized); empty = Hammer loot_displayname
        int startNodeId;
        CUtlVector<DSDialogNode*> nodes;
        CUtlString returningLine;
        CUtlString returningChoreography;
        CUtlString returningSound;
        int returningAutoNextId;
        int returningAutoClose;
        bool returningNoOptions;
        bool autoFaceNPC;
    };

    void ReloadDialogs();
    void UpdateDialogOptions(CBasePlayer *pPlayer);
    void SendDialogToPlayer(CBasePlayer *pPlayer, const DSDialog *dialog, int entIndex = -1);
    // Send a specific node (by id) from the dialog to the player
    // entIndex: optional server entity index for the NPC (client-side lookup)
    void SendDialogNodeToPlayer(CBasePlayer *pPlayer, const DSDialog *dialog, int nodeId, int entIndex = -1, const char *overrideLine = NULL);
    void SendDialogNodeToPlayer(CBasePlayer *pPlayer, const DSDialog *dialog, int nodeId, int entIndex, const char *overrideLine, const char *overrideChoreo, const char *overrideSound, const char *overrideSequence);
    void SendDialogNodeToPlayerEx(CBasePlayer *pPlayer, const DSDialog *dialog, int nodeId, int entIndex, const char *overrideLine, bool forceNoOptions, bool forcePendingSpoil, int forcedAutoNextId, int forcedAutoClose);
    void SendDialogNodeToPlayerEx(CBasePlayer *pPlayer, const DSDialog *dialog, int nodeId, int entIndex, const char *overrideLine, const char *overrideChoreo, const char *overrideSound, const char *overrideSequence, bool forceNoOptions, bool forcePendingSpoil, int forcedAutoNextId, int forcedAutoClose);
    const DSDialog *FindDialogForEntity(const char *entityName);
    // HL2RPM: the transition the last screen sent to the player was told to make when its line ends
    // (forced by the caller: returning visit, after a quest turn-in...). The client used to send them back
    // only when the line ended by itself - a click to skip the line lost them and the window hung.
    bool GetLastScreenTransition(const char *entityName, int nodeId, int &autoNextId, int &autoClose);
    bool IsOfferedReply(const char *entityName, int nodeId, int index);
    void RetireScreen();
    // HL2RPM: display name of a dialog NPC in the current dialog language, NULL if its file has none
    const char *GetDisplayNameForEntity(const char *entityName);
    // HL2RPM: language the dialogs are loaded in (dialog_language, else cl_language / Steam, else english)
    const char *GetDialogLanguage();

    // Mark an entity as having its dialog "spoiled" (unopenable) and query that state
    void MarkEntitySpoiled(const char *entityName);
    void ClearEntitySpoiled(const char *entityName);
    bool IsEntitySpoiled(const char *entityName);
    // Track whether the player has already completed a first conversation with this entity
    void MarkEntitySpoken(const char *entityName);
    void ClearEntitySpoken(const char *entityName);
    bool IsEntitySpoken(const char *entityName);
    // HL2RPM: a new game forgets spoiled/spoken dialogs of the previous game
    void ClearDialogProgress();

    extern DSDialog Example_TestNpc_Dialog;
}

#if defined( GAME_DLL )
#include "isaverestore.h"
// Save/restore helper for dialog spoiled list
ISaveRestoreBlockHandler *GetDialogSaveRestoreBlockHandler();
#endif

#endif // DIALOG_DEFINITIONS_H
