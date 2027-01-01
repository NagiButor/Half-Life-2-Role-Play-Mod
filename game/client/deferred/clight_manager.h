#ifndef C_LIGHT_MANAGER_H
#define C_LIGHT_MANAGER_H

class CViewSetup;
class CDeferredViewRender;
#if DEFCFG_USE_SSE
struct def_light_presortdatax4_t;
#endif

extern ConVar r_deferred_light_visleaf_cull;

class CLightingManager : public CAutoGameSystemPerFrame
{
	typedef CAutoGameSystemPerFrame BaseClass;
public:

	CLightingManager();
	~CLightingManager();

	virtual bool Init();
	virtual void Shutdown();

	virtual void LevelInitPostEntity();
	virtual void LevelShutdownPostEntity();

	virtual void Update( float ft );

	void SetRenderWorldLights( bool bRender );

	void LightSetup( const CViewSetup &setup );
	void LightTearDown();
	void SetRenderConstants( const VMatrix &ScreenToWorld,
		const CViewSetup &setup );

	void OnCookieStringReceived( const char *pszString, const int &index );
	void OnMaterialReload();

	void AddLight( def_light_t *l );
	bool RemoveLight( def_light_t *l );
	typedef void (*DefLightDestroyedFn)( def_light_t *l );
	void SetLightDestroyedCallback( DefLightDestroyedFn pfn );
	void NotifyLightDestroyed( def_light_t *l );
	bool IsLightRendered( def_light_t *l ) const;
	void GetAllDeferredLights( CUtlVector< def_light_t* > &outLights ) const;
	bool IsTempLight( const def_light_t *l ) const;

	int CountTempLights() const;
	void AddTempLight( def_light_temp_t *l );
	void UpdateTemplights(float deltaTime);

#if DEFCFG_USE_SSE
	void AllocateSortDataBuffer();
	void BuildLightSortDataBuffer();
#endif

	void ClearTmpLists();

	// update volatile data - internal xforms, final light col bleh
	void PrepareLights();

	// HL2RPM: lend shadows to the nearest point lights that have none (once per frame)
	void UpdateShadowBudget( const Vector &vecViewOrigin );

	// initialize the render list
	void CullLights();

	// determine which lights to draw fullscreen or per world projection
	void SortLights();

	// draw all lights set up for rendering
	void RenderLights( const CViewSetup &view, CDeferredViewRender *pCaller );

	// HL2RPM: pack top active point & spot lights for off-screen planar reflection views (composite_ps30 REFLECTVIEW)
	void FillReflectLights( const Vector &vecRefOrigin, const Vector &vecRefFwd, reflectLightsData_t &out );

	// add volumes to scene after composition (returns true when volumetrics were rendered into buffer 0;
	// when bSkipBlend is true, caller fuses buffer 0 into HL2RPM_POSTFX instead of running volume_blend)
	bool RenderVolumetrics( const CViewSetup &view, bool bSkipBlend, bool bSubmerged, float &shaftFade );

	// debugging crap
	void DoSceneDebug();
	void DebugLights_Draw_Boundingboxes();
#if DEBUG
	void DebugLights_Draw_DebugMeshes();
#endif
	void DumpLights() const;
	void ProfileShadowPresets() const;

private:

	bool m_bDrawWorldLights;

	enum
	{
#if DEFCFG_EXTRA_SORT
		LSORT_POINT_WORLD_SIMPLE = 0,
		LSORT_POINT_WORLD_ADVANCED,
		LSORT_POINT_FULLSCREEN_SIMPLE,
		LSORT_POINT_FULLSCREEN_ADVANCED,
		LSORT_SPOT_WORLD_SIMPLE,
		LSORT_SPOT_WORLD_ADVANCED,
		LSORT_SPOT_FULLSCREEN_SIMPLE,
		LSORT_SPOT_FULLSCREEN_ADVANCED,
#else
		LSORT_POINT_WORLD = 0,
		LSORT_POINT_FULLSCREEN,
		LSORT_SPOT_WORLD,
		LSORT_SPOT_FULLSCREEN,
#endif

		LSORT_COUNT,
	};

#if DEFCFG_USE_SSE
	def_light_presortdatax4_t* m_pSortDataX4;
	int m_SortBufferDataSize;
	unsigned int m_uiSortDataCount;
	bool m_bSortDataNeedsRealloc;
#endif

	CUtlVector< def_light_t* > m_hDeferredLights;
	CUtlVector< def_light_temp_t* > m_hDeferredTempLights;

	CUtlVector< def_light_t* > m_hRenderLights;
	CUtlVector< def_light_t* > m_hPreSortedLights[ LSORT_COUNT ];

	def_light_t *m_pSunVolumetricLight;

	VMatrix m_matScreenToWorld;
	Vector m_vecViewOrigin;
	Vector m_vecForward;
	float m_flzNear;
	bool m_bDrawVolumetrics;
	int m_iShadowBudgetFrame;
	DefLightDestroyedFn m_pfnLightDestroyed;

	FORCEINLINE float DoLightStyle( def_light_t *l );
	FORCEINLINE int WriteLight( def_light_t *l, float *pfl4 );
	FORCEINLINE void DrawVolumePrepass( bool bDoModelTransform, const CViewSetup &view, def_light_t *l );

#if DEBUG
	bool m_bVolatileLists;
#endif
};

extern CLightingManager *GetLightingManager();

#endif
