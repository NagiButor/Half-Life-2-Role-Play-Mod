
#include "deferred_includes.h"

CDeferredExtension __g_defExt;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CDeferredExtension, IDeferredExtension, DEFERRED_EXTENSION_VERSION, __g_defExt );

CDeferredExtension::CDeferredExtension()
{
	m_bDefLightingEnabled = false;
	m_vecSwayPrevious.Init();
	m_vecSwayCurrent.Init();

	m_vecOrigin.Init();
	m_vecForward.Init();
	m_flZDists[0] = m_flZDists[1] = m_flZDists[2] = 0;
	m_matTFrustumD.Identity();
	m_matMainViewToScreenTex.Identity();
	m_bReflectionView = false;
	m_bReflectionHDR = false;
	m_bMainViewSkySkip = false;
	Q_memset( m_dataOrtho, 0, sizeof( m_dataOrtho ) );
	Q_memset( m_dataProj, 0, sizeof( m_dataProj ) );
	Q_memset( &m_dataGeneral, 0, sizeof( m_dataGeneral ) );
	Q_memset( &m_dataVolume, 0, sizeof( m_dataVolume ) );
	Q_memset( &m_dataRadiosity, 0, sizeof( m_dataRadiosity ) );
	Q_memset( &m_globalLight, 0, sizeof( m_globalLight ) );

	m_pTexNormals = NULL;
	m_pTexDepth = NULL;
	m_pTexLightAccum = NULL;
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
	m_pTexLightCtrl = NULL;
#elif DEFCFG_DEFERRED_SHADING == 1
	m_pTexAlbedo = NULL;
	m_pTexSpecular = NULL;
#endif

	Q_memset( m_pTexShadowDepth_Ortho, 0, sizeof( ITexture* ) * MAX_SHADOW_ORTHO );
	Q_memset( m_pTexShadowDepthRaw_Ortho, 0, sizeof( ITexture* ) * MAX_SHADOW_ORTHO );
	Q_memset( m_pTexShadowDepth_DP, 0, sizeof( ITexture* ) * MAX_SHADOW_DP );
	Q_memset( m_pTexShadowDepth_Proj, 0, sizeof( ITexture* ) * MAX_SHADOW_PROJ );
	Q_memset( m_pTexCookie, 0, sizeof( ITexture* ) * NUM_COOKIE_SLOTS );
	m_pTexVolumePrePass = NULL;
	Q_memset( m_pTexShadowRad_Ortho, 0, sizeof( ITexture* ) * 2 );
	Q_memset( m_pTexRadBuffer, 0, sizeof( ITexture* ) * 2 );
	Q_memset( m_pTexRadNormal, 0, sizeof( ITexture* ) * 2 );

	m_pTexClouds = NULL;
	m_pTexCloudHistory = NULL;
	m_pTexCloudRaw = NULL;
	m_pTexCloudNoise = NULL;
	m_pTexWeatherMap = NULL;
	m_pTexRainMap = NULL;
	m_pTexSSAO = NULL;
	m_pTexSSAOBlur = NULL;

	m_pTexLightReach = NULL;
	m_bHDRSceneActive = false;
	m_pTexSceneCopy = NULL;
	m_pTexDepthMip = NULL;
	for ( ITexture *&layer : m_pTexShaftLayers ) layer = NULL;
	m_vecShaftFrame.Init( 0, 0, 0, 0 );
	m_matPreviousShaft.Identity();
	m_matCurrentShaft.Identity();
	m_pTexDepthQuarter = NULL;
	m_vecDepthMipAtlasInfo.Init( 1, 1, 1, 1 );
	m_pTexSkyIBLSrc = NULL;
	m_pTexSkyIBL = NULL;
	m_pTexSSR = NULL;
	m_pTexSSRBlur = NULL;
	m_pTexSSGIRaw = NULL;
	m_pTexSSGIHistPrev = NULL;
	m_pTexSSGIHistCur = NULL;
	m_pTexSSGIDepthPrev = NULL;
	m_pTexSSGIDenoised = NULL;
	m_pTexPuddleRefl = NULL;
	m_matWorldToPuddleRefl.Identity();
	m_vecPuddlePlane.Init( 0, 0, 0, 0 );
	m_pTexEnvFaces = NULL;
	m_pTexEnvIBLSrc = NULL;
	m_pTexEnvIBL = NULL;
	m_bEnvProbeValid = false;
	m_pTexTAAHistPrev = NULL;
	m_pTexTAADepthPrev = NULL;

	m_pTexFPlusCSMAtlas = NULL;
	m_pTexFPlusLampAtlas = NULL;
	m_pTexFPlusGIAtlas = NULL;
	m_pTexFPlusRainMap = NULL;
	m_pTexFPlusSceneDepth = NULL;
	m_pTexFPlusDepthQuarter = NULL;
	m_pTexFPlusVolum0 = NULL;
	m_pTexFPlusVolum1 = NULL;
	m_pTexFPlusCubeA = NULL;
	m_pTexFPlusCubeB = NULL;
	m_flFPlusCubeBlend = 0.0f;
	m_pTexFPlusGISlotA = NULL;
	m_pTexFPlusGISlotB = NULL;
	m_pTexFPlusGIOvercast = NULL;
	m_pTexFPlusGIStaticLamps = NULL;
	Q_memset( m_pTexFPlusSkyA, 0, sizeof( m_pTexFPlusSkyA ) );
	Q_memset( m_pTexFPlusSkyB, 0, sizeof( m_pTexFPlusSkyB ) );

	m_pflCommonLightData = NULL;
	m_iCommon_NumRows = 0;
	m_iNumCommon_ShadowedCookied = 0;
	m_iNumCommon_Shadowed = 0;
	m_iNumCommon_Cookied = 0;
	m_iNumCommon_Simple = 0;
}

CDeferredExtension::~CDeferredExtension()
{
	if ( m_pflCommonLightData )
	{
		m_pflCommonLightData->DeleteThis();
		m_pflCommonLightData = NULL;
	}
}


void CDeferredExtension::EnableDeferredLighting()
{
	m_bDefLightingEnabled = true;
}

bool CDeferredExtension::IsDeferredLightingEnabled() const
{
	return m_bDefLightingEnabled;
}

bool CDeferredExtension::IsRadiosityEnabled() const
{
	static ConVarRef refRadiosity( "r_deferred_radiosity" );

	Assert( refRadiosity.IsValid() );

	return refRadiosity.GetBool();
}

void CDeferredExtension::CommitCommonData( const Vector& origin,
										   const Vector& fwd,
										   const float& zNear, const float& zFar,
										   const VMatrix& matTFrustum
#if DEFCFG_BILATERAL_DEPTH_TEST
										   , const VMatrix &matWorldCameraDepthTex
#endif
																							)
{
	m_vecOrigin.Init( origin, 1.0f );
	m_vecForward.Init( fwd, 0.0f );
	m_flZDists[0] = zNear;
	m_flZDists[1] = zFar;
	m_matTFrustumD = matTFrustum;
#if DEFCFG_BILATERAL_DEPTH_TEST
	m_matWorldCameraDepthTex = matWorldCameraDepthTex;
#endif
}

void CDeferredExtension::CommitZScale( const float &zFar )
{
	m_flZDists[2] = zFar;
}

void CDeferredExtension::CommitShadowData_Rain( const shadowData_ortho_t &data )
{
	m_dataRainShadow = data;
}

void CDeferredExtension::CommitShadowData_Ortho( const int &index, const shadowData_ortho_t &data )
{
	Assert( index >= 0 && index < SHADOW_NUM_CASCADES );
	m_dataOrtho[ index ] = data;
}

void CDeferredExtension::CommitShadowData_Proj( const int &index, const shadowData_proj_t &data )
{
	Assert( index >= 0 && index < MAX_SHADOW_PROJ );
	m_dataProj[ index ] = data;
}

void CDeferredExtension::CommitShadowData_General( const shadowData_general_t &data )
{
	m_dataGeneral = data;
}

void CDeferredExtension::CommitVolumeData( const volumeData_t &data )
{
	m_dataVolume = data;
}

void CDeferredExtension::CommitRadiosityData( const radiosityData_t &data )
{
	m_dataRadiosity = data;
}

void CDeferredExtension::CommitLightData_Global( const lightData_Global_t &data )
{
	m_globalLight = data;
}

void CDeferredExtension::CommitLightData_Common( lightDataCommon_t* pData )
{
	if ( m_pflCommonLightData )
		m_pflCommonLightData->DeleteThis();

	m_pflCommonLightData = pData;
	if ( pData )
	{
		m_iCommon_NumRows = pData->numRows;
		m_iNumCommon_ShadowedCookied = pData->numShadowedCookied;
		m_iNumCommon_Shadowed = pData->numShadowed;
		m_iNumCommon_Cookied = pData->numCookied;
		m_iNumCommon_Simple = pData->numSimple;
	}
	else
	{
		m_iCommon_NumRows = 0;
		m_iNumCommon_ShadowedCookied = 0;
		m_iNumCommon_Shadowed = 0;
		m_iNumCommon_Cookied = 0;
		m_iNumCommon_Simple = 0;
	}
}

void CDeferredExtension::CommitTexture_General( ITexture *pTexNormals, ITexture *pTexDepth,
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
		ITexture *pTexLightingCtrl,
#elif DEFCFG_DEFERRED_SHADING == 1
		ITexture *pTexAlbedo,
		ITexture *pTexSpecular,
#endif
		ITexture *pTexLightAccum )
{
	m_pTexNormals = pTexNormals;
	m_pTexDepth = pTexDepth;
	m_pTexLightAccum = pTexLightAccum;
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
	m_pTexLightCtrl = pTexLightingCtrl;
#elif DEFCFG_DEFERRED_SHADING == 1
	m_pTexAlbedo = pTexAlbedo;
	m_pTexSpecular = pTexSpecular;
#endif
}
void CDeferredExtension::CommitTexture_CascadedDepthRaw( const int &index, ITexture *pTexDepthRaw )
{
	Assert( index >= 0 && index < MAX_SHADOW_ORTHO );
	m_pTexShadowDepthRaw_Ortho[ index ] = pTexDepthRaw;
}

void CDeferredExtension::CommitTexture_CascadedDepth( const int &index, ITexture *pTexShadowDepth )
{
	Assert( index >= 0 && index < MAX_SHADOW_ORTHO );
	m_pTexShadowDepth_Ortho[ index ] = pTexShadowDepth;
}

void CDeferredExtension::CommitTexture_DualParaboloidDepth( const int &index, ITexture *pTexShadowDepth )
{
	Assert( index >= 0 && index < MAX_SHADOW_DP );
	m_pTexShadowDepth_DP[ index ] = pTexShadowDepth;
}

void CDeferredExtension::CommitTexture_ProjectedDepth( const int &index, ITexture *pTexShadowDepth )
{
	Assert( index >= 0 && index < MAX_SHADOW_PROJ );
	m_pTexShadowDepth_Proj[ index ] = pTexShadowDepth;
}

void CDeferredExtension::CommitTexture_Cookie( const int &index, ITexture *pTexCookie )
{
	Assert( index >= 0 && index < NUM_COOKIE_SLOTS );
	m_pTexCookie[ index ] = pTexCookie;
}

void CDeferredExtension::CommitTexture_VolumePrePass( ITexture *pTexVolumePrePass )
{
	m_pTexVolumePrePass = pTexVolumePrePass;
}

void CDeferredExtension::CommitTexture_ShadowRadOutput_Ortho( ITexture *pAlbedo, ITexture *pNormal )
{
	m_pTexShadowRad_Ortho[0] = pAlbedo;
	m_pTexShadowRad_Ortho[1] = pNormal;
}

void CDeferredExtension::CommitTexture_Radiosity( ITexture *pTexRadBuffer0, ITexture *pTexRadBuffer1,
		ITexture *pTexRadNormal0, ITexture *pTexRadNormal1 )
{
	m_pTexRadBuffer[0] = pTexRadBuffer0;
	m_pTexRadBuffer[1] = pTexRadBuffer1;
	m_pTexRadNormal[0] = pTexRadNormal0;
	m_pTexRadNormal[1] = pTexRadNormal1;
}

// HL2RPM weather
void CDeferredExtension::CommitWeatherData( const weatherData_t &data )
{
	const bool bCloudValid = m_dataWeather.bCloudTextureValid;
	m_dataWeather = data;
	m_dataWeather.bCloudTextureValid = bCloudValid; // toggled separately around the main view
}

void CDeferredExtension::CommitWeatherCloudTextureValid( const bool &bValid )
{
	m_dataWeather.bCloudTextureValid = bValid;
}

void CDeferredExtension::CommitTexture_Weather( ITexture *pCloudTexture, ITexture *pCloudHistory, ITexture *pCloudRaw,
	ITexture *pCloudNoise, ITexture *pWeatherMap, ITexture *pRainMap )
{
	m_pTexClouds = pCloudTexture;
	m_pTexCloudHistory = pCloudHistory;
	m_pTexCloudRaw = pCloudRaw;
	m_pTexCloudNoise = pCloudNoise;
	m_pTexWeatherMap = pWeatherMap;
	m_pTexRainMap = pRainMap;
}

// HL2RPM ambient occlusion
void CDeferredExtension::CommitSSAOData( const ssaoData_t &data )
{
	m_dataSSAO = data;
}

void CDeferredExtension::CommitMainViewToScreenTex( const VMatrix &matWorldToScreenTex )
{
	m_matMainViewToScreenTex = matWorldToScreenTex;
}

void CDeferredExtension::CommitReflectionView( const bool &bReflection )
{
	// The planar target itself is LDR. Preserve the parent camera's scale so
	// reflected sky can be decoded as radiance before the main tonemap.
	m_bReflectionHDR = bReflection && m_bHDRSceneActive;
	m_bReflectionView = bReflection;
}

void CDeferredExtension::CommitMainViewSkySkip( const bool &bSkip )
{
	m_bMainViewSkySkip = bSkip;
}

void CDeferredExtension::CommitTexture_SSAO( ITexture *pAO, ITexture *pBlur )
{
	m_pTexSSAO = pAO;
	m_pTexSSAOBlur = pBlur;
}

void CDeferredExtension::CommitGIData( const giData_t &data )
{
	m_dataGI = data;
}

void CDeferredExtension::CommitTexture_LightReach( ITexture *pReach )
{
	m_pTexLightReach = pReach;
}

void CDeferredExtension::CommitPostFXData( const postfxData_t &data )
{
	m_dataPostFX = data;
}

void CDeferredExtension::CommitHDRSceneActive( const bool &bHDRScene )
{
	m_bHDRSceneActive = bHDRScene;
}

void CDeferredExtension::CommitTexture_SceneCopy( ITexture *pSceneCopy )
{
	m_pTexSceneCopy = pSceneCopy;
}

void CDeferredExtension::CommitShaftFrame( const Vector4D &frame, const Vector &delta )
{
	// Ordered on the same render queue as the main camera, even when
	// mat_queue_mode is threaded or a reflection precedes this view.
	m_matPreviousShaft = m_matCurrentShaft;
	// Previous clip transform for points relative to the current eye.
	// In the perspective matrix the UV and homogeneous W rows vanish
	// at the eye. Use the view displacement to avoid world-space drift.
	for ( int row = 0; row < 4; ++row )
	{
		float *r = m_matPreviousShaft[row];
		r[3] = r[0] * delta.x + r[1] * delta.y + r[2] * delta.z;
	}
	m_matCurrentShaft = m_matMainViewToScreenTex;
	m_vecShaftFrame = frame;
}

void CDeferredExtension::CommitTexture_ShaftLayer( int index, ITexture *pTexture )
{
	Assert( index >= 0 && index < ARRAYSIZE( m_pTexShaftLayers ) );
	m_pTexShaftLayers[index] = pTexture;
}

void CDeferredExtension::CommitTexture_DepthPyramid( ITexture *pDepthMip, ITexture *pDepthQuarter )
{
	m_pTexDepthMip = pDepthMip;
	m_pTexDepthQuarter = pDepthQuarter;
}

void CDeferredExtension::CommitDepthMipAtlasInfo( const Vector4D &vecInfo )
{
	m_vecDepthMipAtlasInfo = vecInfo;
}

void CDeferredExtension::CommitTexture_SkyIBL( ITexture *pSkyIBLSrc, ITexture *pSkyIBL )
{
	m_pTexSkyIBLSrc = pSkyIBLSrc;
	m_pTexSkyIBL = pSkyIBL;
}

void CDeferredExtension::CommitTexture_SSR( ITexture *pSSR, ITexture *pSSRBlur )
{
	m_pTexSSR = pSSR;
	m_pTexSSRBlur = pSSRBlur;
}

void CDeferredExtension::CommitBakeField( const deferredBakeField_t &field )
{
	m_BakeField = field;
}

void CDeferredExtension::CommitLocalProbe( const deferredLocalProbe_t &probe )
{
	m_LocalProbe = probe;
}

void CDeferredExtension::CommitTexture_SSGI( ITexture *pRaw, ITexture *pHistPrev, ITexture *pHistCur, ITexture *pDepthPrev, ITexture *pDenoised )
{
	m_pTexSSGIRaw = pRaw;
	m_pTexSSGIHistPrev = pHistPrev;
	m_pTexSSGIHistCur = pHistCur;
	m_pTexSSGIDepthPrev = pDepthPrev;
	m_pTexSSGIDenoised = pDenoised;
}

void CDeferredExtension::CommitPuddlePlanarData( ITexture *pTexPuddleRefl, const VMatrix &matWorldToPuddleRefl, const Vector4D &vecPuddlePlane )
{
	m_pTexPuddleRefl = pTexPuddleRefl;
	m_matWorldToPuddleRefl = matWorldToPuddleRefl;
	m_vecPuddlePlane = vecPuddlePlane;
}

void CDeferredExtension::CommitReflectLights( const reflectLightsData_t &data )
{
	m_dataReflectLights = data;
}

void CDeferredExtension::CommitTexture_EnvProbe( ITexture *pEnvFaces, ITexture *pEnvIBLSrc, ITexture *pEnvIBL, bool bValid )
{
	m_pTexEnvFaces = pEnvFaces;
	m_pTexEnvIBLSrc = pEnvIBLSrc;
	m_pTexEnvIBL = pEnvIBL;
	m_bEnvProbeValid = bValid;
}

// Render thread only. Keep the wind used by the main G-buffer. The
// weather cache and shadow views can upload other states between frames.
bool CDeferredExtension::PrepareTreeMotion( const float *pWind, float *pPrevious )
{
	if ( m_vecSwayCurrent.w == 0 )
	{
		const float elapsed = pWind[2] - m_vecSwayPrevious.z;
		const bool valid = m_vecSwayPrevious.w > 0.0f && elapsed > 0 && elapsed < 0.30f;
		m_vecSwayCurrent.Init( pWind[0], pWind[1], pWind[2], valid ? 2.0f : 1.0f );
	}
	if ( m_vecSwayCurrent.w < 1.5f )
		return false;
	pPrevious[0] = m_vecSwayPrevious.x;
	pPrevious[1] = m_vecSwayPrevious.y;
	pPrevious[2] = m_vecSwayPrevious.z;
	pPrevious[3] = 1;
	return true;
}

void CDeferredExtension::CommitTAAData( const taaData_t &data )
{
	m_dataTAA = data;
	// Draws for the main view have now finished. Mark this resolve for the
	// motion variant even if no rigid models moved. An invisible frame,
	// pause or time discontinuity must not reuse stale wind vectors.
	if ( m_vecSwayCurrent.w > 1.5f )
		m_dataTAA.matPrevW2S[2][0] = 1.0f;
	m_vecSwayPrevious = m_vecSwayCurrent;
	m_vecSwayCurrent.w = 0.0f;
}

void CDeferredExtension::CommitTexture_TAA( ITexture *pHistPrev, ITexture *pDepthPrev )
{
	m_pTexTAAHistPrev = pHistPrev;
	m_pTexTAADepthPrev = pDepthPrev;
}

void CDeferredExtension::CommitForwardPlusData( const forwardPlusData_t &data )
{
	m_dataFPlus = data;
}

void CDeferredExtension::CommitForwardPlusLights( const forwardPlusLights_t &lights )
{
	m_dataFPlusLights = lights;
}

void CDeferredExtension::CommitForwardPlusSkyData( const forwardPlusSkyData_t &sky )
{
	m_dataFPlusSky = sky;
}

void CDeferredExtension::CommitForwardPlusGIBlendData( const forwardPlusGIBlendData_t &blend )
{
	m_dataFPlusGIBlend = blend;
}

void CDeferredExtension::CommitForwardPlusTextures( ITexture *pCSMAtlas, ITexture *pLampAtlas, ITexture *pFPGIAtlas, ITexture *pRainMap )
{
	m_pTexFPlusCSMAtlas = pCSMAtlas;
	m_pTexFPlusLampAtlas = pLampAtlas;
	m_pTexFPlusGIAtlas = pFPGIAtlas;
	m_pTexFPlusRainMap = pRainMap;
}

void CDeferredExtension::CommitForwardPlusVolumTextures( ITexture *pSceneDepth, ITexture *pDepthQuarter, ITexture *pVolum0, ITexture *pVolum1 )
{
	m_pTexFPlusSceneDepth = pSceneDepth;
	m_pTexFPlusDepthQuarter = pDepthQuarter;
	m_pTexFPlusVolum0 = pVolum0;
	m_pTexFPlusVolum1 = pVolum1;
}

void CDeferredExtension::CommitForwardPlusCubemaps( ITexture *pCubeA, ITexture *pCubeB, float flBlend )
{
	m_pTexFPlusCubeA = pCubeA;
	m_pTexFPlusCubeB = pCubeB;
	m_flFPlusCubeBlend = flBlend;
}

void CDeferredExtension::CommitForwardPlusGIBlendTextures( ITexture *pSlotA, ITexture *pSlotB, ITexture *pSlotOvercast, ITexture *pStaticLamps )
{
	m_pTexFPlusGISlotA = pSlotA;
	m_pTexFPlusGISlotB = pSlotB;
	m_pTexFPlusGIOvercast = pSlotOvercast;
	m_pTexFPlusGIStaticLamps = pStaticLamps;
}

void CDeferredExtension::CommitForwardPlusSkyTextures( ITexture *const pSkyA[ FPLUS_SKYFACE_COUNT ], ITexture *const pSkyB[ FPLUS_SKYFACE_COUNT ] )
{
	for ( int i = 0; i < FPLUS_SKYFACE_COUNT; ++i )
	{
		m_pTexFPlusSkyA[ i ] = pSkyA ? pSkyA[ i ] : NULL;
		m_pTexFPlusSkyB[ i ] = pSkyB ? pSkyB[ i ] : NULL;
	}
}
