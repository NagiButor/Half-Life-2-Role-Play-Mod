//========= HL2RPM ============================================================//
//
// Purpose: Client-side x64 Singleplayer Loopback NetConfig, Pre-Blur Save
//          Thumbnail Capture (.tga), Quicksave (F5/F6) & Quickload (F9)
//          helpers, HUD Save Toast, and Native Direct-Paint Save & Load
//          Browser Pages for CRPMMainMenu.
//
//=============================================================================//
#ifndef HL2RPM_SAVE_CLIENT_H
#define HL2RPM_SAVE_CLIENT_H
#pragma once

#include <vgui/VGUI.h>
#include <vgui/MouseCode.h>
#include "utlvector.h"
#include "utlstring.h"
#include "hl2rpm_save_format.h"

//-----------------------------------------------------------------------------
// Singleplayer x64 loopback networking & pause-thumbnail helpers
//-----------------------------------------------------------------------------

// Call in CHLClient::Init() (before any +map) and CHLClient::LevelInitPreEntity():
// forces cl_localnetworkbackdoor 0 (preventing engine.dll -1 SendProxy crash)
// and sets 67 Hz zero-throttle loopback rates when maxClients == 1.
void HL2RPMSaveClient_EnforceSingleplayerNetConfig( bool bEarlyInit = false );

// Call when CRPMMainMenu transitions into ST_PAUSE (before pause blur ramps up):
// captures a clean 512x288 3D world screenshot to SAVE/_pause_thumb.tga.
void HL2RPMSaveClient_OnEnterPauseMenu();
void HL2RPMSaveClient_CaptureFrame( int x, int y, int width, int height );

// Scan SAVE/*.rpmsav for CRPMMainMenu "Continue" button & footer hint.
// Returns true if at least one valid save exists.
bool HL2RPMSaveClient_FindNewestSave(
	char *pszOutSlot,
	int maxSlotLen,
	char *pszOutHint,
	int maxHintLen,
	bool bRussian );

//-----------------------------------------------------------------------------
// Self-contained Save & Load subpage controller + renderer for CRPMMainMenu
//-----------------------------------------------------------------------------
class CRPMMainMenuSaveLoadView
{
public:
	enum Mode_t
	{
		MODE_LOAD = 0,
		MODE_SAVE = 1,
	};

	CRPMMainMenuSaveLoadView();
	~CRPMMainMenuSaveLoadView();

	void Open( Mode_t mode, float flNow );
	void RefreshSlots();

	Mode_t GetMode() const { return m_eMode; }
	const char *GetFooterHint( bool bRussian ) const;

	void UpdateKeys( float flNow, bool &bOutWantsBack );
	void OnCursorMoved( int x, int y, int sw, int sh );
	void OnMousePressed( vgui::MouseCode code, int x, int y, int sw, int sh, bool &bOutWantsBack );
	void OnMouseWheeled( int delta );

	void Paint(
		int sw,
		int sh,
		float flNow,
		float flPageAlpha,
		vgui::HFont hFontHeader,
		vgui::HFont hFontItem,
		vgui::HFont hFontSmall );

private:
	struct SaveSlotEntry_t
	{
		bool				bIsNewSlotRow;
		CUtlString			slotName;
		RPMSaveFileHeader_t	header;
	};

	enum ActionBtn_t
	{
		BTN_NONE = -1,
		BTN_PRIMARY = 0,	// Load / Save
		BTN_DELETE = 1,		// Delete / Confirm Delete
		BTN_BACK = 2,		// Back to root menu
		BTN_COUNT = 3
	};

	void SelectIndex( int idx );
	void LoadPreviewThumbnailForSelection();
	void ExecutePrimaryAction( bool &bOutWantsBack );
	void ExecuteDeleteAction();
	void ComputeLayout( int sw, int sh, int &listX, int &listY, int &listW, int &rowH, int &cardX, int &cardY, int &cardW, int &cardH ) const;
	int  HitTestRow( int x, int y, int sw, int sh ) const;
	int  HitTestButton( int x, int y, int sw, int sh ) const;

	Mode_t						m_eMode;
	float						m_flOpenTime;
	CUtlVector<SaveSlotEntry_t>	m_Slots;
	int							m_iSelected;
	int							m_iHoverRow;
	int							m_iHoverBtn;
	int							m_iScrollOffset;
	bool						m_bConfirmDelete;

	int							m_iPreviewTexId;
	bool						m_bPreviewValid;
	int							m_iPreviewW;
	int							m_iPreviewH;
	CUtlString					m_LoadedThumbSlot;

	bool						m_bKeyDown[6];
	float						m_flKeyRepeat;
};

CRPMMainMenuSaveLoadView *HL2RPMSaveClient_GetMenuView();

#endif // HL2RPM_SAVE_CLIENT_H
