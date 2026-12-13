#ifndef C_LIGHT_EDITOR_H
#define C_LIGHT_EDITOR_H

#include "deferred/def_light_t.h"

struct def_light_t;

#define LIGHT_BOX_SIZE 8.0f
#define LIGHT_BOX_VEC Vector( LIGHT_BOX_SIZE, LIGHT_BOX_SIZE, LIGHT_BOX_SIZE )

#define HELPER_COLOR_MAX 0.85f
#define HELPER_COLOR_MIN 0.12f
#define HELPER_COLOR_LOW 0.42f
#define SELECTED_AXIS_COLOR Vector( 1.0f, 0.92f, 0.18f )

#define SELECTION_PICKER_SIZE 2.0f
#define SELECTION_PICKER_VEC Vector( SELECTION_PICKER_SIZE, SELECTION_PICKER_SIZE, SELECTION_PICKER_SIZE )

#define DEFLIGHT_EDITOR_MAX_UNDO 64

class def_light_editor_t : public def_light_t
{
public:
	def_light_editor_t();
	int iEditorId;
	def_light_t *pWorldLight;
	def_light_t *pSourceLight;
	bool bSourceWasWorldLight;
	bool bOwnsWorldLight;
	bool bHasValidCookie;
	Vector vecOriginalPos;
	bool bHasOriginalPos;
};

class CLightingEditor : public CAutoGameSystemPerFrame
{
	typedef CAutoGameSystemPerFrame BaseClass;
public:

	CLightingEditor();
	~CLightingEditor();

	bool Init();
	void Shutdown();

	void LevelInitPostEntity();
	void LevelShutdownPreEntity();

	void Update( float ft );

	void OnRender();

	void SetEditorActive( bool bActive, bool bView = true, bool bLights = true );
	bool IsEditorActive();
	bool IsEditorLightingActive();

	bool IsLightingEditorAllowed();

	// Called when an external entity light (e.g. CDeferredLight) is destroyed so we never hold a dangling pointer.
	void OnExternalLightDestroyed( const def_light_t *pLight );

	void GetEditorView( Vector *origin, QAngle *angles );
	void SetEditorView( const Vector *origin, const QAngle *angles );

	Vector &GetMoveDirForModify();
	void SetMoveInput( float flForward, float flRight, float flUp, bool bBoost );
	void AbortEditorMovement( bool bStompVelocity );
	float GetFlySpeedScale() const { return m_flFlySpeedScale; }
	void AdjustFlySpeedScale( int iWheelDelta );
	float GetEffectiveFlySpeed() const;

	KeyValues *VmfToKeyValues( const char *pszVmf );
	void KeyValuesToVmf( KeyValues *pKV, CUtlBuffer &vmf );

	bool LoadVmf( const char *pszVmf );
	bool SaveCurrentVmf();
	bool SaveToVmf( const char *pszVmf, bool bAllowCreateNew = true );
	const char *GetCurrentVmfPath();
	bool HasLastSavedState();
	bool LoadLastSavedState();
	bool HasUnsavedChanges() const { return m_bDirtyVmf; }

	enum EDITORINTERACTION_MODE
	{
		EDITORINTERACTION_SELECT = 0,
		EDITORINTERACTION_ADD,
		EDITORINTERACTION_TRANSLATE,
		EDITORINTERACTION_ROTATE,

		EDITORINTERACTION_COUNT,
	};

	void SetEditorInteractionMode( EDITORINTERACTION_MODE mode );
	EDITORINTERACTION_MODE GetEditorInteractionMode();

	enum EDITOR_SELECTEDAXIS
	{
		EDITORAXIS_NONE = 0,
		EDITORAXIS_X,
		EDITORAXIS_Y,
		EDITORAXIS_Z,
		EDITORAXIS_SCREEN,
		EDITORAXIS_PLANE_XY,
		EDITORAXIS_PLANE_XZ,
		EDITORAXIS_PLANE_YZ,

		EDITORAXIS_COUNT,
		EDITORAXIS_FIRST = EDITORAXIS_X,
		EDITORAXIS_FIRST_PLANE = EDITORAXIS_PLANE_XY,
	};

	EDITOR_SELECTEDAXIS GetCurrentSelectedAxis();
	void SetCurrentSelectedAxis( EDITOR_SELECTEDAXIS axis );
	void UpdateCurrentSelectedAxis( int x, int y );
	float GetGizmoScale( const Vector &center ) const;

	enum EDITOR_DBG_MODES
	{
		EDITOR_DBG_OFF = 0,
		EDITOR_DBG_LIGHTING,
		EDITOR_DBG_DEPTH,
		EDITOR_DBG_NORMALS,
		EDITOR_DBG_ALBEDO,
		EDITOR_DBG_VOLUMETRICS,

		EDITOR_DBG_COUNT,
	};

	EDITOR_DBG_MODES GetDebugMode();
	void SetDebugMode( EDITOR_DBG_MODES mode );

	// Grid / angle snap & visualizers
	void SetGridSnap( int iUnits );
	int GetGridSnap() const { return m_iGridSnap; }
	void SetAngleSnap( float flDegrees );
	float GetAngleSnap() const { return m_flAngleSnap; }
	void SetShowCones( bool bShow ) { m_bShowCones = bShow; }
	bool GetShowCones() const { return m_bShowCones; }
	void SetShowRadii( bool bShow ) { m_bShowRadii = bShow; }
	bool GetShowRadii() const { return m_bShowRadii; }
	void SetShowAllCones( bool bShow ) { m_bShowAllCones = bShow; }
	bool GetShowAllCones() const { return m_bShowAllCones; }

	def_light_t *AddLightFromScreen( int x, int y, KeyValues *pData );
	def_light_t *AddLightAtCrosshair( KeyValues *pData );
	bool SelectLight( int x, int y, bool bGroup, bool bToggle );
	bool SelectLights( int *pi2_BoundsMin, int *pi2_BoundsMax,
		bool bGroup, bool bToggle );
	void SelectAllLights();
	bool SelectLightByIndex( int iIndex, bool bClearOthers = true );
	bool CycleSelection( int iDelta );
	void MoveSelectedLights( Vector delta );
	void RotateSelectedLights( VMatrix matRotate );

	// Mapper productivity actions
	int DuplicateSelectedLights();
	bool FocusCameraOnSelection();
	bool AimSelectedAtCrosshair();
	bool MatchSelectedToCamera();
	bool ApplyPresetToSelection( const char *pszPresetName, bool bCreateIfNone = true );

	static int GetPresetCount();
	static const char *GetPresetId( int iIndex );
	static const char *GetPresetDisplayName( int iIndex );
	static bool IsCookieCubemap( const char *pszCookie );
	static bool InspectCookieVtfHeader( const char *pszCookie, bool &bIsCubeOut );

	void ClearSelection();
	bool IsLightSelected( def_light_t *l );
	void DeleteSelectedLights();
	void SetSelectionCenterLocked( bool locked );

	KeyValues *GetKVFromLight( def_light_t *pLight );
	void GetKVFromAll( CUtlVector< KeyValues* > &listOut );
	void GetKVFromSelection( CUtlVector< KeyValues* > &listOut );
	void ApplyKVToSelection( KeyValues *pKVChanges );
	void ApplySpawnflagBitToSelection( int iBit, bool bSet );
	void ApplyColorIntensityToSelection( LIGHT_PARAM_ID param, int iIntensity );

	int GetNumLights() const;
	def_light_t *GetLight( int iIndex ) const;
	def_light_t *GetSelectedLight( int iIndex ) const;
	int GetNumSelected();
	bool IsAnythingSelected();
	Vector GetSelectionCenter();
	QAngle GetSelectionOrientation();

	Vector GetViewOrigin();
	QAngle GetViewAngles();
	Vector GetPickingRay( int x, int y );

	void ApplyLightStateToKV( lightData_Global_t state );
	void ApplyKVToGlobalLight( KeyValues *pKVChanges );
	void ApplySpawnflagBitToGlobalLight( int iBit, bool bSet );
	KeyValues *EnsureKVGlobalLight();
	KeyValues *GetKVGlobalLight();
	bool IsGlobalLightEdited() const { return m_bGlobalLightEdited; }

	const lightData_Global_t &GetGlobalState();

	// Undo / Redo stack
	void PushUndoState( const char *pszDesc );
	void BeginContinuousEdit( const char *pszDesc );
	void EndContinuousEdit();
	bool Undo();
	bool Redo();
	bool CancelAndRevertLastUndo();
	bool CanUndo() const { return m_hUndoStack.Count() > 0; }
	bool CanRedo() const { return m_hRedoStack.Count() > 0; }
	int GetUndoCount() const { return m_hUndoStack.Count(); }
	int GetRedoCount() const { return m_hRedoStack.Count(); }
	void ClearUndoHistory();

	// Status bar / toast feedback & diagnostics
	void SetStatusMessage( const char *pszFmt, ... );
	const char *GetStatusMessage( float *pflAgeOut = NULL ) const;
	void DumpEditorState() const;

private:

	struct UndoStep_t
	{
		char szDesc[64];
		CUtlVector< KeyValues* > lights;
		CUtlVector< int > selectedIndices;
		~UndoStep_t();
	};

	UndoStep_t *CaptureSnapshot( const char *pszDesc ) const;
	void RestoreSnapshot( const UndoStep_t *pStep );
	void ClearLastSavedSnapshot();
	void CaptureLastSavedSnapshot();

	void DestroyOwnedWorldLight( def_light_t *pW );
	void DestroyAllOwnedWorldLights();
	void CopyEditorLightToWorldLight( const def_light_editor_t *pEditor, def_light_t *pW );
	void SyncSingleEditorLightToWorld( def_light_editor_t *pEditor );

	bool m_bActive;
	bool m_bLightsActive;
	bool m_bGlobalLightEdited;
	bool m_bDirtyVmf;
	bool m_bInContinuousEdit;

	bool m_bSelectionCenterLocked;
	Vector m_vecSelectionCenterCache;

	void ApplyEditorLightsToWorld( bool bVisible );
	void SyncEditorLightsToWorld();
	void FlushEditorLights( bool bForShutdown = false );
	void ImportWorldLightsToEditor();
	void AssignEditorIdsFromVmfText( const char *pText, int nLen );
	bool LoadLightsFromVmfText( const char *pText, int nLen );
	bool PatchVmfTextAndWrite( const char *pszDestPath, const char *pSourceText, int nSourceLen );

	void AddEditorLight( def_light_t *pDef );

	void AddLightToSelection( def_light_t *l );
	void RemoveLightFromSelection( def_light_t *l );

	char m_szCurrentVmf[MAX_PATH*4];
	char m_szStatusMsg[256];
	float m_flStatusMsgTime;

	CUtlVector< def_light_t* > m_hEditorLights;
	CUtlVector< def_light_t* > m_hSelectedLights;
	CUtlVector< def_light_t* > m_hOwnedWorldLights;
	CUtlVector< def_light_t* > m_hSortedSpriteCache;

	CUtlVector< KeyValues* > m_hLastSavedLights;
	CUtlVector< UndoStep_t* > m_hUndoStack;
	CUtlVector< UndoStep_t* > m_hRedoStack;

	KeyValues *m_pKVGlobalLight;
	lightData_Global_t m_EditorGlobalState;

	Vector m_vecEditorView_Origin;
	QAngle m_angEditorView_Angles;
	Vector m_vecMoveDir;
	float m_flMoveUp;
	bool m_bMoveBoost;
	float m_flFlySpeedScale;
	Vector m_vecEditorView_Velocity;

	int m_iGridSnap;
	float m_flAngleSnap;
	bool m_bShowCones;
	bool m_bShowRadii;
	bool m_bShowAllCones;

	EDITORINTERACTION_MODE m_iInteractionMode;

	CMaterialReference m_matSprite_Light;
	CMaterialReference m_matSelect;
	CMaterialReference m_matHelper;
	CMaterialReference m_matHelperNoZ;
	CMaterialReference m_matDebugDepth;
	CMaterialReference m_matDebugNormals;
	CMaterialReference m_matDebugLightaccum;
	CMaterialReference m_matDebugAlbedo;
	CMaterialReference m_matDebugVolum;

	EDITOR_SELECTEDAXIS m_iCurrentSelectedAxis;
	EDITOR_DBG_MODES m_iDebugMode;

	void EnsureHelperNoZMaterial();
	void RenderSprites();
	void RenderSelection();
	void RenderLightVisualizers();

	void RenderHelpers();
	void RenderTranslate();
	void RenderRotate();
};

CLightingEditor *GetLightingEditor();

#endif
