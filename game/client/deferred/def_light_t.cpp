
#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_rt.h"
#include "deferred/deferred_shadowcache.h"
#include "deferred/deferred_lightreach.h"

#include "view_shared.h"
#include "bsptreedata.h"
#include "collisionutils.h"
#include "raytrace.h"

#include "tier0/memdbgon.h"

class CLightLeafEnum : public ISpatialLeafEnumerator
{
public:
	bool EnumerateLeaf( int leaf, intp context )
	{
		m_LeafList.AddToTail( leaf );
		return true;
	}

	CUtlVectorFixedGrowable< int, 512 > m_LeafList;
};

BEGIN_DATADESC_NO_BASE( def_light_t )

	DEFINE_KEYFIELD( pos, FIELD_VECTOR, GetLightParamName( LPARAM_ORIGIN ) ),
	DEFINE_KEYFIELD( ang, FIELD_VECTOR, GetLightParamName( LPARAM_ANGLES ) ),

	DEFINE_KEYFIELD( col_diffuse, FIELD_VECTOR, GetLightParamName( LPARAM_DIFFUSE ) ),
	DEFINE_KEYFIELD( col_ambient, FIELD_VECTOR, GetLightParamName( LPARAM_AMBIENT ) ),

	DEFINE_KEYFIELD( flRadius, FIELD_FLOAT, GetLightParamName( LPARAM_RADIUS ) ),
	DEFINE_KEYFIELD( flFalloffPower, FIELD_FLOAT, GetLightParamName( LPARAM_POWER ) ),
	DEFINE_KEYFIELD( flSpotCone_Inner, FIELD_FLOAT, GetLightParamName( LPARAM_SPOTCONE_INNER ) ),
	DEFINE_KEYFIELD( flSpotCone_Outer, FIELD_FLOAT, GetLightParamName( LPARAM_SPOTCONE_OUTER ) ),

	DEFINE_KEYFIELD( iVisible_Dist, FIELD_SHORT, GetLightParamName( LPARAM_VIS_DIST ) ),
	DEFINE_KEYFIELD( iVisible_Range, FIELD_SHORT, GetLightParamName( LPARAM_VIS_RANGE ) ),
	DEFINE_KEYFIELD( iShadow_Dist, FIELD_SHORT, GetLightParamName( LPARAM_SHADOW_DIST ) ),
	DEFINE_KEYFIELD( iShadow_Range, FIELD_SHORT, GetLightParamName( LPARAM_SHADOW_RANGE ) ),

	DEFINE_KEYFIELD( iLighttype, FIELD_CHARACTER, GetLightParamName( LPARAM_LIGHTTYPE ) ),
	DEFINE_KEYFIELD( iFlags, FIELD_SHORT, GetLightParamName( LPARAM_SPAWNFLAGS ) ),
	DEFINE_KEYFIELD( iCookieIndex, FIELD_CHARACTER, GetLightParamName( LPARAM_COOKIETEX ) ),

	DEFINE_KEYFIELD( flStyle_Amount, FIELD_FLOAT, GetLightParamName( LPARAM_STYLE_AMT ) ),
	DEFINE_KEYFIELD( flStyle_Speed, FIELD_FLOAT, GetLightParamName( LPARAM_STYLE_SPEED ) ),
	DEFINE_KEYFIELD( flStyle_Smooth, FIELD_FLOAT, GetLightParamName( LPARAM_STYLE_SMOOTH ) ),
	DEFINE_KEYFIELD( flStyle_Random, FIELD_FLOAT, GetLightParamName( LPARAM_STYLE_RANDOM ) ),
	DEFINE_KEYFIELD( iStyleSeed, FIELD_SHORT, GetLightParamName( LPARAM_STYLE_SEED ) ),

#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
	DEFINE_KEYFIELD( flVolumeLOD0Dist, FIELD_FLOAT, GetLightParamName( LPARAM_VOLUME_LOD0_DIST ) ),
	DEFINE_KEYFIELD( flVolumeLOD1Dist, FIELD_FLOAT, GetLightParamName( LPARAM_VOLUME_LOD1_DIST ) ),
	DEFINE_KEYFIELD( flVolumeLOD2Dist, FIELD_FLOAT, GetLightParamName( LPARAM_VOLUME_LOD2_DIST ) ),
	DEFINE_KEYFIELD( flVolumeLOD3Dist, FIELD_FLOAT, GetLightParamName( LPARAM_VOLUME_LOD3_DIST ) ),
#endif
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	DEFINE_KEYFIELD( iVolumeSamples, FIELD_INTEGER, GetLightParamName( LPARAM_VOLUME_SAMPLES ) ),
#endif
END_DATADESC()

IMesh *def_light_t::pMeshUnitSphere = NULL;

def_light_t::def_light_t( bool bWorld )
{
	bWorldLight = bWorld;
	bEditorLocked = false;

	pos.Init();
	ang.Init();

	col_diffuse.Init( 1, 1, 1 );
	col_ambient.Init();

	flRadius = 256.0f;
	flFalloffPower = 2.0f;

	iLighttype = DEFLIGHTTYPE_POINT;
	iFlags = DEFLIGHT_ENABLED | DEFLIGHT_DIRTY_XFORMS | DEFLIGHT_DIRTY_RENDERMESH;
	bBudgetShadow = false;
	bFireLight = false;
	flBudgetFade = 1.0f;
	flCapLightFade = 1.0f;
	flCapShadowFade = 0.0f;
	flShadowCapLightFade = 1.0f;
	iLastLightSeenFrame = -1000;
	iLastShadowActiveFrame = -1000;
	iOccludedFrames = 0;
	iActiveSpotShadowRes = 0;
	flAuthoredRadius = 0.0f;
	bRadiusClamped = false;
	bWasLightActive = false;
	bWasShadowActive = false;
	bHighPriorityShadow = false;
	vecLastLosEye.Init( 0.0f, 0.0f, 0.0f );
	flOccLightFade = 1.0f;
	iLastLosFrame = -1000;
	iBudgetOccFrames = 0;
	bHasViewLOS = true;
	bPlayerInLightLOS = false;
	bFreezeDynamicShadow = false;
	bAllowPlayerShadowBypass = false;
	iCookieIndex = 0;
	iOldCookieIndex = 0;
	pCookie = NULL;

	flSpotCone_Inner = SPOT_DEGREE_TO_RAD( 35 );
	flSpotCone_Outer = SPOT_DEGREE_TO_RAD( 45 );
	flFOV = 90.0f;

	iVisible_Dist = 2048;
	iVisible_Range = 512;
	iShadow_Dist = 1536;
	iShadow_Range = 512;

	iStyleSeed = RandomInt( 0, DEFLIGHT_SEED_MAX );
	flStyle_Amount = 0;
	flStyle_Smooth = 0;
	flStyle_Random = 0;
	flStyle_Speed = 0;
	flLastRandomTime = 0;
	flLastRandomValue = 0;

	iNumLeaves = 0;

	iReachSlot = -1;
	flReachParam = -1.0f;
	flReachFade = 0.0f;
	reachTrackPos.Init();
	flReachTrackRadius = -1.0f;
	flReachStillSince = 0.0f;
	bReachBounds = false;
	reach_min.Init();
	reach_max.Init();
	reachBoundsPos.Init();
	flReachBoundsRadius = 0.0f;

#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
	flVolumeLOD0Dist = 128;
	flVolumeLOD1Dist = 256;
	flVolumeLOD2Dist = 512;
	flVolumeLOD3Dist = 1024;
#endif

#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	iVolumeSamples= 50;
#endif

	iShadowExcludeEntIndex = -1;

	worldTransform.Identity();

#if DEBUG
	pMesh_Debug = NULL;
	pMesh_Debug_Volumetrics = NULL;
#endif

	pMesh_World = NULL;
	pMesh_Volumetrics = NULL;
	pMesh_VolumPrepass = NULL;
}

def_light_t::~def_light_t()
{
	DeferredShadowCache_OnLightRemoved( this );
	DeferredLightReach_OnLightRemoved( this );

	ClearCookie();

	DestroyMeshes();
}

void def_light_t::DestroyMeshes()
{
	CMatRenderContextPtr pRenderContext( materials );

	if ( pMesh_World && pMesh_World != pMeshUnitSphere )
		pRenderContext->DestroyStaticMesh( pMesh_World );
	pMesh_World = NULL;

	if ( pMesh_Volumetrics && pMesh_Volumetrics != pMeshUnitSphere )
		pRenderContext->DestroyStaticMesh( pMesh_Volumetrics );
	pMesh_Volumetrics = NULL;

	if ( pMesh_VolumPrepass && pMesh_VolumPrepass != pMeshUnitSphere )
		pRenderContext->DestroyStaticMesh( pMesh_VolumPrepass );
	pMesh_VolumPrepass = NULL;

#if DEBUG
	if ( pMesh_Debug && pMesh_Debug != pMeshUnitSphere )
		pRenderContext->DestroyStaticMesh( pMesh_Debug );
	pMesh_Debug = NULL;

	if ( pMesh_Debug_Volumetrics && pMesh_Debug_Volumetrics != pMeshUnitSphere )
		pRenderContext->DestroyStaticMesh( pMesh_Debug_Volumetrics );
	pMesh_Debug_Volumetrics = NULL;
#endif
}

void def_light_t::ShutdownSharedMeshes()
{
	CMatRenderContextPtr pRenderContext( materials );

	if ( pMeshUnitSphere )
	{
		pRenderContext->DestroyStaticMesh( pMeshUnitSphere );
		pMeshUnitSphere = NULL;
	}
}

def_light_t *def_light_t::AllocateFromKeyValues( KeyValues *pKV )
{
	def_light_t *pRet = new def_light_t();

	pRet->ApplyKeyValueProperties( pKV );

	return pRet;
}

KeyValues *def_light_t::AllocateAsKeyValues()
{
	typedescription_t *dt = GetDataDescMap()->dataDesc;
	int iNumFields = GetDataDescMap()->dataNumFields;

	KeyValues *pRet = new KeyValues( "deflight" );

	for ( int iField = 0; iField < iNumFields; iField++ )
	{
		typedescription_t &pField = dt[ iField ];
		const char *pszFieldName = pField.externalName;

		if ( !Q_stricmp( pszFieldName, GetLightParamName( LPARAM_DIFFUSE ) ) ||
			!Q_stricmp( pszFieldName, GetLightParamName( LPARAM_AMBIENT ) ) )
		{
			Vector col;
			Q_memcpy( col.Base(), reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], pField.fieldSizeInBytes );

			char tmp[256] = {0};
			vecToStringCol( col, tmp, sizeof( tmp ) );

			pRet->SetString( pszFieldName, tmp );
		}
		else if ( !Q_stricmp( pszFieldName, GetLightParamName( LPARAM_COOKIETEX ) ) )
		{
			if ( !HasCookie() || g_pStringTable_LightCookies == NULL )
				continue;

			int iFieldCookieIndex = 0;
			Q_memcpy( &iFieldCookieIndex, reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], pField.fieldSizeInBytes );

			const char *pszCookieName = g_pStringTable_LightCookies->GetString( iFieldCookieIndex );

			if ( pszCookieName != NULL && *pszCookieName )
			{
				pRet->SetString( pszFieldName, pszCookieName );
			}
		}
		else if ( !Q_stricmp( pszFieldName, GetLightParamName( LPARAM_ORIGIN ) ) ||
			!Q_stricmp( pszFieldName, GetLightParamName( LPARAM_ANGLES ) ) )
		{
			Vector iFieldPos;
			Q_memcpy( iFieldPos.Base(), reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], pField.fieldSizeInBytes );

			pRet->SetString( pszFieldName, VarArgs( "%.2f %.2f %.2f", XYZ( iFieldPos ) ) );
		}
		else
		{
			switch ( pField.fieldType )
			{
			default:
					Assert( 0 );
				break;
			case FIELD_FLOAT:
				{
					float fl1 = 0;
					Q_memcpy( &fl1, reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], pField.fieldSizeInBytes );

					if ( !Q_stricmp( pszFieldName, GetLightParamName( LPARAM_SPOTCONE_INNER ) ) ||
						!Q_stricmp( pszFieldName, GetLightParamName( LPARAM_SPOTCONE_OUTER ) ) )
						fl1 = SPOT_RAD_TO_DEGREE( fl1 );

					pRet->SetFloat( pszFieldName, fl1 );
				}
				break;
			case FIELD_INTEGER:
			case FIELD_SHORT:
			case FIELD_CHARACTER:
				{
					int it1 = 0;
					Q_memcpy( &it1, reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], pField.fieldSizeInBytes );
					if ( !Q_stricmp( pszFieldName, GetLightParamName( LPARAM_SPAWNFLAGS ) ) )
					{
						const int kConfigMask = DEFLIGHT_ENABLED | DEFLIGHT_SHADOW_ENABLED | DEFLIGHT_COOKIE_ENABLED | DEFLIGHT_VOLUMETRICS_ENABLED | DEFLIGHT_LIGHTSTYLE_ENABLED;
						it1 &= kConfigMask;
					}
					pRet->SetInt( pszFieldName, it1 );
				}
				break;
			}
		}
	}

	return pRet;
}

void def_light_t::ApplyKeyValueProperties( KeyValues *pKV )
{
	const int iOldLightType = iLighttype;
	typedescription_t *dt = GetDataDescMap()->dataDesc;
	int iNumFields = GetDataDescMap()->dataNumFields;

	for ( KeyValues *pValue = pKV->GetFirstValue(); pValue; pValue = pValue->GetNextValue() )
	{
		const char *pszKeyName = pValue->GetName();

		if ( !pszKeyName || !*pszKeyName )
			continue;

		for ( int iField = 0; iField < iNumFields; iField++ )
		{
			typedescription_t &pField = dt[ iField ];

			if ( !Q_stricmp( pField.externalName, pszKeyName ) )
			{
				if ( !Q_stricmp( pszKeyName, GetLightParamName( LPARAM_DIFFUSE ) ) ||
					!Q_stricmp( pszKeyName, GetLightParamName( LPARAM_AMBIENT ) ) )
				{
					Vector col = stringColToVec( pValue->GetString() );
					Q_memcpy( reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], col.Base(), pField.fieldSizeInBytes );
				}
				else if ( !Q_stricmp( pszKeyName, GetLightParamName( LPARAM_COOKIETEX ) ) )
				{
					const char *pszTextureName = pValue->GetString();
					IDefCookie *pCookieValidate = CreateCookieInstance( pszTextureName );

					if ( pCookieValidate != NULL )
					{
						delete pCookieValidate;

						if ( g_pStringTable_LightCookies != NULL )
						{
							int iAddedCookie = g_pStringTable_LightCookies->AddString( false, pszTextureName );
							if ( iAddedCookie != INVALID_STRING_INDEX && iAddedCookie >= 0 && iAddedCookie < MAX_COOKIE_TEXTURES )
								Q_memcpy( reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], &iAddedCookie, pField.fieldSizeInBytes );
						}
					}
				}
				else if ( !Q_stricmp( pszKeyName, GetLightParamName( LPARAM_ORIGIN ) ) ||
					!Q_stricmp( pszKeyName, GetLightParamName( LPARAM_ANGLES ) ) )
				{
					float f[3] = { 0 };
					UTIL_StringToFloatArray( f, 3, pValue->GetString() );
					Q_memcpy( reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], f, pField.fieldSizeInBytes );
				}
				else
				{
					switch ( pField.fieldType )
					{
					default:
							Assert( 0 );
						break;
					case FIELD_FLOAT:
						{
							float fl1 = pValue->GetFloat();

							if ( !Q_stricmp( pszKeyName, GetLightParamName( LPARAM_SPOTCONE_INNER ) ) ||
								!Q_stricmp( pszKeyName, GetLightParamName( LPARAM_SPOTCONE_OUTER ) ) )
								fl1 = SPOT_DEGREE_TO_RAD( fl1 );

							Q_memcpy( reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], &fl1, pField.fieldSizeInBytes );
						}
						break;
					case FIELD_INTEGER:
					case FIELD_SHORT:
					case FIELD_CHARACTER:
						{
							int it1 = pValue->GetInt();
							if ( !Q_stricmp( pszKeyName, GetLightParamName( LPARAM_SPAWNFLAGS ) ) )
							{
								const int kConfigMask = DEFLIGHT_ENABLED | DEFLIGHT_SHADOW_ENABLED | DEFLIGHT_COOKIE_ENABLED | DEFLIGHT_VOLUMETRICS_ENABLED | DEFLIGHT_LIGHTSTYLE_ENABLED;
								it1 &= kConfigMask;
							}
							Q_memcpy( reinterpret_cast<byte*>( this ) + pField.fieldOffset[0], &it1, pField.fieldSizeInBytes );
						}
						break;
					}
				}

				break;
			}
		}
	}

	if ( !IsFinite( flSpotCone_Inner ) || !IsFinite( flSpotCone_Outer ) )
	{
		flSpotCone_Inner = SPOT_DEGREE_TO_RAD( 35 );
		flSpotCone_Outer = SPOT_DEGREE_TO_RAD( 45 );
	}

	const float kMinConeCosSep = 0.001f;
	flSpotCone_Outer = Max( 0.0871557f, Min( flSpotCone_Outer, 0.9999619f ) );

	if ( iOldLightType != iLighttype )
	{
		DeferredShadowCache_OnLightRemoved( this );
		DeferredLightReach_OnLightRemoved( this );
		bReachBounds = false;

		if ( iLighttype == DEFLIGHTTYPE_SPOT )
		{
			if ( flSpotCone_Outer >= 0.998f )
			{
				flSpotCone_Outer = SPOT_DEGREE_TO_RAD( 45 );
				flSpotCone_Inner = SPOT_DEGREE_TO_RAD( 35 );
			}
			else if ( flSpotCone_Inner <= flSpotCone_Outer + kMinConeCosSep )
			{
				flSpotCone_Inner = Min( 1.0f, flSpotCone_Outer + 0.025f );
			}
		}
	}

	if ( flSpotCone_Inner <= flSpotCone_Outer + kMinConeCosSep )
	{
		if ( flSpotCone_Outer + kMinConeCosSep <= 1.0f )
			flSpotCone_Inner = flSpotCone_Outer + kMinConeCosSep;
		else
		{
			flSpotCone_Inner = 1.0f;
			flSpotCone_Outer = Max( 0.0871557f, 1.0f - kMinConeCosSep );
		}
	}
	flSpotCone_Inner = Min( flSpotCone_Inner, 1.0f );

	MakeDirtyAll();
}

void def_light_t::UpdateCookieTexture()
{
	if ( !HasCookie() )
		return;

	if ( g_pStringTable_LightCookies == NULL )
		return;

	if ( iOldCookieIndex == iCookieIndex &&
		pCookie != NULL && pCookie->IsValid() )
		return;

	const char *pszCookieName = g_pStringTable_LightCookies->GetString( iCookieIndex );

	if ( pszCookieName == NULL || *pszCookieName == '\0' )
		return;

	delete pCookie;
	pCookie = NULL;

	pCookie = CreateCookieInstance( pszCookieName );

	iOldCookieIndex = iCookieIndex;
}

bool def_light_t::IsCookieReady()
{
	return pCookie != NULL && pCookie->IsValid();
}

ITexture *def_light_t::GetCookieForDraw( const int iTargetIndex )
{
	Assert( pCookie != NULL );

	pCookie->PreRender( iTargetIndex );
	return pCookie->GetCookieTarget( iTargetIndex );
}

void def_light_t::SetCookie( IDefCookie *pSetCookie )
{
	ClearCookie();
	this->pCookie = pSetCookie;
}

void def_light_t::ClearCookie()
{
	delete pCookie;
	pCookie = NULL;
}

IDefCookie *def_light_t::CreateCookieInstance( const char *pszCookieName )
{
	CVGUIProjectable *pVProj = CProjectableFactory::AllocateProjectableByScript( pszCookieName );
	if ( pVProj != NULL )
		return new CDefCookieProjectable( pVProj );

	ITexture *pTex = materials->FindTexture( pszCookieName, TEXTURE_GROUP_OTHER );
	if ( !IsErrorTexture( pTex ) )
		return new CDefCookieTexture( pTex );

	return NULL;
}

void def_light_t::UpdateMatrix()
{
	if ( iLighttype != DEFLIGHTTYPE_SPOT )
		return;

	if ( !IsFinite( flSpotCone_Inner ) || !IsFinite( flSpotCone_Outer ) )
	{
		flSpotCone_Inner = SPOT_DEGREE_TO_RAD( 35 );
		flSpotCone_Outer = SPOT_DEGREE_TO_RAD( 45 );
	}

	const float kMinConeCosSep = 0.001f;
	flSpotCone_Outer = Max( 0.0871557f, Min( flSpotCone_Outer, 1.0f - kMinConeCosSep ) );
	flSpotCone_Inner = Max( flSpotCone_Outer + kMinConeCosSep, Min( flSpotCone_Inner, 1.0f ) );

	float aCOS = acos( flSpotCone_Outer );
	flFOV = RAD2DEG( aCOS ) * 2.0f;
	//flConeRadius = tan( aCOS ) * flRadius;

	VMatrix matPerspective, matView, matViewProj;

	matView.Identity();
	matView.SetupMatrixOrgAngles( vec3_origin, ang );
	MatrixSourceToDeviceSpace( matView );
	matView = matView.Transpose3x3();

	Vector viewPosition;
	Vector3DMultiply( matView, pos, viewPosition );
	matView.SetTranslation( -viewPosition );

	const float flFarZ = Max( flRadius, DEFLIGHT_SPOT_ZNEAR + 1.0f );
	MatrixBuildPerspectiveX( matPerspective, flFOV, 1, DEFLIGHT_SPOT_ZNEAR, flFarZ );
	MatrixMultiply( matPerspective, matView, matViewProj );

	MatrixInverseGeneral( matViewProj, spotMVPInv );
	MatrixInverseGeneral( matPerspective, spotVPInv );

	VMatrix screenToTexture;
	MatrixBuildScale( screenToTexture, 0.5f, -0.5f, 1.0f );
	// D3D9 half-texel alignment for exact spot shadow & cookie projection
	const float flHalfTexel = 0.5f / (float)Max( 1, GetShadowResolution_Spot() );
	screenToTexture[0][3] = screenToTexture[1][3] = 0.5f + flHalfTexel;
	MatrixMultiply( screenToTexture, matViewProj, spotWorldToTex );

	spotWorldToTex = spotWorldToTex.Transpose();

	UpdateFrustum();
}

void def_light_t::UpdateFrustum()
{
	const float flFarZ = Max( flRadius, DEFLIGHT_SPOT_ZNEAR + 1.0f );
	GeneratePerspectiveFrustum( pos, ang, DEFLIGHT_SPOT_ZNEAR, flFarZ, flFOV, 1, spotFrustum );
}

void def_light_t::UpdateXForms()
{
	normalizeAngles( ang );

	Vector fwd;
	AngleVectors( ang, &fwd );
	backDir = -fwd;

	flMaxDistSqr = iVisible_Dist + iVisible_Range;
	flMaxDistSqr *= flMaxDistSqr;

#define __ND0 1.0f
#define __ND1 0.57735f

	switch ( iLighttype )
	{
	default:
		Assert( 0 );
	case DEFLIGHTTYPE_POINT:
		{
			const Vector vecExtents( flRadius, flRadius, flRadius );
			bounds_min_naive = pos - vecExtents;
			bounds_max_naive = pos + vecExtents;
			bounds_min = bounds_min_naive;
			bounds_max = bounds_max_naive;

			boundsCenter = pos;
		}
		break;
	case DEFLIGHTTYPE_SPOT:
		{
			Vector points[5];
			const int numPoints = ARRAYSIZE( points );
#if DEFCFG_USE_SSE
			static bool bSIMDDataInitialised = false;
			static fltx4 _normPos[4];
			
			if ( !bSIMDDataInitialised )
			{
				_normPos[0] = LoadOneSIMD();

				const float pNormPos1[4] = { -1, 1, 1, 1 },
					pNormPos2[4] = { -1, -1, 1, 1 },
					pNormPos3[4] = { 1, -1, 1, 1 };

				_normPos[1] = _mm_loadu_ps( pNormPos1 );
				_normPos[2] = _mm_loadu_ps( pNormPos2 );
				_normPos[3] = _mm_loadu_ps( pNormPos3 );

				bSIMDDataInitialised = true;
			}

			fltx4 _spotMVPInvSSE[4];

			_spotMVPInvSSE[0] =	_mm_loadu_ps( spotMVPInv[0] );
			_spotMVPInvSSE[1] =	_mm_loadu_ps( spotMVPInv[1] );
			_spotMVPInvSSE[2] =	_mm_loadu_ps( spotMVPInv[2] );
			_spotMVPInvSSE[3] =	_mm_loadu_ps( spotMVPInv[3] );

			TransposeSIMD
				(
					_spotMVPInvSSE[0],
					_spotMVPInvSSE[1],
					_spotMVPInvSSE[2],
					_spotMVPInvSSE[3]
				);

			for( int i = 0; i < 4; i++ )
			{
				fltx4 pointx4 = FourDotProducts( _spotMVPInvSSE, _normPos[i] );

				float _w = SubFloat( pointx4, 3 );
				if( _w != 0 )
				{
					_w = 1.0f / _w;
				}

				pointx4 = MulSIMD( pointx4, ReplicateX4( _w ) );

				Q_memcpy( points[i].Base(), &SubFloat( pointx4, 0 ), 3 * sizeof(float) );
			}
#else
			static const Vector _normPos[4] = {
				Vector( 1, 1, 1 ),
				Vector( -1, 1, 1 ),
				Vector( -1, -1, 1 ),
				Vector( 1, -1, 1 ),
			};

			points[4] = pos;

			for ( int i = 0; i < 4; i++ )
				Vector3DMultiplyPositionProjective( spotMVPInv, _normPos[i], points[i] );
#endif
			points[4] = pos;

			CalcBoundaries( points, numPoints, bounds_min_naive, bounds_max_naive );
			bounds_min = bounds_min_naive;
			bounds_max = bounds_max_naive;

			boundsCenter = bounds_min_naive + ( bounds_max_naive - bounds_min_naive ) * 0.5f;
		}
		break;
	}

	if ( ( bounds_max - bounds_min ).LengthSqr() < 1 )
	{
		const Vector nudge( __ND1, __ND1, __ND1 );
		bounds_max = pos + nudge;
		bounds_min = pos - nudge;
	}

	QAngle worldAng = ang;
	if ( IsPoint() )
		worldAng.Init();

	if ( iLighttype == DEFLIGHTTYPE_POINT )
	{
		VMatrix tmp;
		tmp.SetupMatrixOrgAngles( vec3_origin, worldAng );

		VMatrix scale;
		scale.Identity();
		MatrixBuildScale( scale, flRadius, flRadius, flRadius );
		MatrixMultiply( tmp, scale, worldTransform );

		worldTransform.SetTranslation( pos );
	}
	else
		worldTransform.SetupMatrixOrgAngles( pos, worldAng );

	// HL2RPM: the reach box holds only for point lights at the place and radius it was traced for
	if ( bReachBounds && ( !IsPoint() || reachBoundsPos != pos || flReachBoundsRadius != flRadius ) )
		bReachBounds = false;

	UpdateLeaves();
}

void def_light_t::UpdatePointTransformFast()
{
	Assert( IsPoint() );

	flMaxDistSqr = iVisible_Dist + iVisible_Range;
	flMaxDistSqr *= flMaxDistSqr;

	const Vector vecExt( flRadius, flRadius, flRadius );
	bounds_min_naive = pos - vecExt;
	bounds_max_naive = pos + vecExt;
	bounds_min = bounds_min_naive;
	bounds_max = bounds_max_naive;
	boundsCenter = pos;

	worldTransform.Identity();
	MatrixBuildScale( worldTransform, flRadius, flRadius, flRadius );
	worldTransform.SetTranslation( pos );

	if ( bReachBounds && ( reachBoundsPos != pos || flReachBoundsRadius != flRadius ) )
		bReachBounds = false;
}

// HL2RPM: the leaves the light is culled by (CLightingManager::CullLights - visibility data, occlusion
// buffer; the shadow budget) are those of all it can reach: its radius / cone (bounds_*_naive), or, once
// its reach map is traced, the box of what its rays reached. They were the leaves of bounds_min/max -
// the box of the 14 (5 for a spot) traces above: the light that falls between those rays (through a
// door, past a corner, on the floor far off) lies in leaves that box misses, and a lamp whose listed
// leaves were out of view was culled while its light was in plain sight - it went out and came back
// as the player moved ("FIXME: inaccurate with e.g. angled lights, causes popping" in CullLights).
void def_light_t::GetCullBounds( Vector &vecMins, Vector &vecMaxs ) const
{
	if ( bReachBounds && IsPoint() )
	{
		// (never more than the light's own reach)
		for ( int i = 0; i < 3; i++ )
		{
			vecMins[i] = Max( reach_min[i], bounds_min_naive[i] );
			vecMaxs[i] = Min( reach_max[i], bounds_max_naive[i] );
		}
		if ( vecMins.x <= vecMaxs.x && vecMins.y <= vecMaxs.y && vecMins.z <= vecMaxs.z )
			return;
	}
	vecMins = bounds_min_naive;
	vecMaxs = bounds_max_naive;
}

void def_light_t::UpdateLeaves()
{
	Vector vecMins, vecMaxs;
	GetCullBounds( vecMins, vecMaxs );

	CLightLeafEnum leaves;
	ISpatialQuery* pQuery = engine->GetBSPTreeQuery();
	pQuery->EnumerateLeavesInBox( vecMins, vecMaxs, &leaves, 0 );

	// (more than fit: the list is left incomplete and CullLights does not cull by leaves)
	iNumLeaves = Min( DEFLIGHT_MAX_LEAVES, leaves.m_LeafList.Count() );
	Q_memcpy( iLeaveIDs, leaves.m_LeafList.Base(), sizeof(int) * iNumLeaves );
}

void def_light_t::SetReachBounds( const Vector &vecMins, const Vector &vecMaxs )
{
	bReachBounds = true;
	reach_min = vecMins;
	reach_max = vecMaxs;
	reachBoundsPos = pos;
	flReachBoundsRadius = flRadius;
	UpdateLeaves();
}

void def_light_t::ClearReachBounds()
{
	if ( !bReachBounds )
		return;
	bReachBounds = false;
	UpdateLeaves();
}

void def_light_t::UpdateRenderMesh()
{
	if ( iLighttype == DEFLIGHTTYPE_POINT && pMesh_World != NULL && pMesh_World == pMeshUnitSphere )
	{
		return;
	}

	CMatRenderContextPtr pRenderContext( materials );

#if DEBUG
	if ( pMesh_Debug != NULL )
	{
		if ( pMesh_Debug != pMeshUnitSphere )
			pRenderContext->DestroyStaticMesh( pMesh_Debug );
		pMesh_Debug = NULL;
	}

	pMesh_Debug = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_NORMAL | VERTEX_TEXCOORD_SIZE( 0, 2 ),
		TEXTURE_GROUP_OTHER,
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_WIREFRAME_DEBUG ) );

	switch ( iLighttype )
	{
	default:
		Assert( 0 );
		break;
	case DEFLIGHTTYPE_POINT:
			BuildSphere( &pMesh_Debug, false );
		break;
	case DEFLIGHTTYPE_SPOT:
			BuildCone( pMesh_Debug );
		break;
	}
#endif

	if ( pMesh_World != NULL )
	{
		if ( pMesh_World != pMeshUnitSphere )
			pRenderContext->DestroyStaticMesh( pMesh_World );
		pMesh_World = NULL;
	}

	IMaterial *pWorldMaterial = NULL;

	switch ( iLighttype )
	{
	default:
		Assert( 0 );
		break;
	case DEFLIGHTTYPE_POINT:
			pWorldMaterial = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_POINT_WORLD );
		break;
	case DEFLIGHTTYPE_SPOT:
			pWorldMaterial = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_SPOT_WORLD );
		break;
	}

	if ( pWorldMaterial == NULL )
		return;

	if ( iLighttype == DEFLIGHTTYPE_POINT && pMeshUnitSphere != NULL )
	{
		pMesh_World = pMeshUnitSphere;
		return;
	}

	pMesh_World = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ),
		TEXTURE_GROUP_OTHER, pWorldMaterial );

	switch ( iLighttype )
	{
	default:
		Assert( 0 );
		break;
	case DEFLIGHTTYPE_POINT:
			BuildSphere( &pMesh_World );
		break;
	case DEFLIGHTTYPE_SPOT:
			BuildCone( pMesh_World );
		break;
	}
}

void def_light_t::UpdateVolumetrics()
{
	if ( HasVolumetrics() && iLighttype == DEFLIGHTTYPE_POINT && pMesh_Volumetrics != NULL && pMesh_Volumetrics == pMeshUnitSphere )
	{
		return;
	}

	CMatRenderContextPtr pRenderContext( materials );

#if DEBUG
	if ( pMesh_Debug_Volumetrics != NULL )
		pRenderContext->DestroyStaticMesh( pMesh_Debug_Volumetrics );
	pMesh_Debug_Volumetrics = NULL;

	if ( HasVolumetrics() )
	{
		pMesh_Debug_Volumetrics = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_NORMAL | VERTEX_TEXCOORD_SIZE( 0, 2 ),
			TEXTURE_GROUP_OTHER,
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_WIREFRAME_DEBUG ) );

		switch ( iLighttype )
		{
			default:
			Assert( 0 );
			break;
		case DEFLIGHTTYPE_POINT:
				BuildSphere( &pMesh_Debug_Volumetrics );
			break;
		case DEFLIGHTTYPE_SPOT:
				BuildCone( pMesh_Debug_Volumetrics );
			break;
		}
	}
#endif

	if ( pMesh_Volumetrics != NULL )
	{
		if ( pMesh_Volumetrics != pMeshUnitSphere )
			pRenderContext->DestroyStaticMesh( pMesh_Volumetrics );
		pMesh_Volumetrics = NULL;
	}

	if ( pMesh_VolumPrepass != NULL )
		pRenderContext->DestroyStaticMesh( pMesh_VolumPrepass );
	pMesh_VolumPrepass = NULL;

	if ( !HasVolumetrics() )
		return;

	switch ( iLighttype )
	{
	default:
		Assert( 0 );
		break;
	case DEFLIGHTTYPE_POINT:
		{
			IMaterial *pVolumeMaterial = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_POINT_WORLD );

			if ( pVolumeMaterial != NULL )
			{
				if ( pMeshUnitSphere != NULL )
				{
					pMesh_Volumetrics = pMeshUnitSphere;
				}
				else
				{
					pMesh_Volumetrics = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ),
						TEXTURE_GROUP_OTHER, pVolumeMaterial );
					BuildSphere( &pMesh_Volumetrics );
				}
			}
		}
		break;
	case DEFLIGHTTYPE_SPOT:
		{
			IMaterial *pVolumeMaterial = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_SPOT_WORLD );

			// Phase 5 uses analytical ray-cone intersection; do not gate spotlight volumetrics on legacy _rt_VolumPrepass
			if ( pVolumeMaterial != NULL )
			{
				pMesh_Volumetrics = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ),
					TEXTURE_GROUP_OTHER, pVolumeMaterial );
				BuildCone( pMesh_Volumetrics );
			}
		}
		break;
	}
}


void def_light_t::BuildBox( IMesh *pMesh )
{
	CMeshBuilder meshBuilder;

	meshBuilder.Begin( pMesh, MATERIAL_QUADS, 6 );

	meshBuilder.Position3f( -flRadius, -flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( flRadius, -flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( flRadius, flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, flRadius, -flRadius );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( flRadius, flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( flRadius, flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( flRadius, -flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( flRadius, -flRadius, flRadius );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -flRadius, flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, -flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, -flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, flRadius, -flRadius );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( flRadius, flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( flRadius, flRadius, -flRadius );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( flRadius, -flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( flRadius, -flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, -flRadius, -flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, -flRadius, flRadius );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( flRadius, flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( flRadius, -flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, -flRadius, flRadius );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -flRadius, flRadius, flRadius );
	meshBuilder.AdvanceVertex();

	meshBuilder.End();
}

void def_light_t::BuildSphere( IMesh **pMesh, bool bUseSharedUnitSphere )
{
	if ( bUseSharedUnitSphere && pMeshUnitSphere )
	{
		*pMesh = pMeshUnitSphere;
		return;
	}

	const float flSphereRadius = 1.05f;
	const int iNumLa = 10;
	const int iNumLo = 11;

	const int iNumPoints = iNumLa * iNumLo;
	Vector cachedPoints[ iNumPoints ];

	for ( int iLa = 0; iLa < iNumLa; iLa++ )
	for ( int iLo = 0; iLo < iNumLo; iLo++ )
	{
		const int iPoint = iLa * iNumLo + iLo;
		const float flLa = iLa / (float)( iNumLa - 1.0f );
		const float flLo = iLo / (float)iNumLo;

		Assert( iPoint >= 0 && iPoint < iNumPoints );

		cachedPoints[ iPoint ].Init( sin( M_PI * flLa ) * cos( 2.0f * M_PI * flLo ),
			sin( M_PI * flLa ) * sin( 2.0f * M_PI * flLo ),
			cos( M_PI * flLa ) );

		cachedPoints[ iPoint ] *= flSphereRadius;
	}

	const int iNumVerts = iNumLo * 2 * ( iNumLa - 1 ) + ( iNumLo - 1 ) * 2 + 1;

	CMeshBuilder meshbuilder;
	meshbuilder.Begin( *pMesh, MATERIAL_TRIANGLE_STRIP, iNumVerts );

	for ( int iLo = 0; iLo < iNumLo; iLo++ )
	for ( int iLa = 0; iLa < iNumLa - 1; iLa++ )
	{
		const bool bLimitLo = iLo == iNumLo - 1;
		const bool bLimitLa = iLa == iNumLa - 1;

		int iPoint0 = iLa * iNumLo + iLo;
		int iPoint2 = ( bLimitLa ? 0 : ( iLa + 1 ) * iNumLo ) + iLo;
		int iPoint3 = ( iLa + 1 ) * iNumLo + ( bLimitLo ? 0 : iLo + 1 );

		Assert( iPoint0 >= 0 && iPoint0 < iNumPoints );
		Assert( iPoint2 >= 0 && iPoint2 < iNumPoints );

		Vector p;

		if ( iLa == 0 )
		{
			Assert( iPoint3 >= 0 && iPoint3 < iNumPoints );

			if ( iLo != 0 )
			{
				// degenerate
				meshbuilder.Position3fv( cachedPoints[ iPoint0 ].Base() );
				meshbuilder.AdvanceVertex();
			}

			// top triangle
			meshbuilder.Position3fv( cachedPoints[ iPoint0 ].Base() );
			meshbuilder.AdvanceVertex();

			meshbuilder.Position3fv( cachedPoints[ iPoint3 ].Base() );
			meshbuilder.AdvanceVertex();

			meshbuilder.Position3fv( cachedPoints[ iPoint2 ].Base() );
			meshbuilder.AdvanceVertex();
		}
		else if ( iLa == ( iNumLa - 2 ) )
		{
			// center vert
			meshbuilder.Position3fv( cachedPoints[ iPoint2 ].Base() );
			meshbuilder.AdvanceVertex();

			// degenerate
			meshbuilder.Position3fv( cachedPoints[ iPoint2 ].Base() );
			meshbuilder.AdvanceVertex();
		}
		else
		{
			Assert( iPoint3 >= 0 && iPoint3 < iNumPoints );

			// lower two points per quad
			meshbuilder.Position3fv( cachedPoints[ iPoint3 ].Base() );
			meshbuilder.AdvanceVertex();

			meshbuilder.Position3fv( cachedPoints[ iPoint2 ].Base() );
			meshbuilder.AdvanceVertex();
		}
	}

	meshbuilder.End();

	if ( bUseSharedUnitSphere )
		pMeshUnitSphere = *pMesh;
}

void def_light_t::BuildCone( IMesh *pMesh )
{
	CMeshBuilder meshBuilder;

	static const Vector _normPos[4] = {
		Vector( 1, 1, 1 ),
		Vector( -1, 1, 1 ),
		Vector( -1, -1, 1 ),
		Vector( 1, -1, 1 ),
	};

	Vector world[4];

	for ( int i = 0; i < 4; i++ )
	{
		Vector3DMultiplyPositionProjective( spotVPInv, _normPos[i], world[i] );

		VectorDeviceToSourceSpace( world[i] );
	}

	meshBuilder.Begin( pMesh, MATERIAL_TRIANGLES, 6 );

	meshBuilder.Position3fv( world[0].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[1].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[2].Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( world[0].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[2].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[3].Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( vec3_origin.Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[1].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[0].Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( vec3_origin.Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[3].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[2].Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( vec3_origin.Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[2].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[1].Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( vec3_origin.Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[0].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[3].Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.End();
}

void def_light_t::BuildConeFlipped( IMesh *pMesh )
{
	CMeshBuilder meshBuilder;

	// same as worldmesh, just flipped
	// flipping culling the shader seems broken, don't wanna even try flipping it from the client.
	static const Vector _normPos[4] = {
		Vector( 1, 1, 1 ),
		Vector( -1, 1, 1 ),
		Vector( -1, -1, 1 ),
		Vector( 1, -1, 1 ),
	};

	Vector world[4];

	for ( int i = 0; i < 4; i++ )
	{
		Vector3DMultiplyPositionProjective( spotVPInv, _normPos[i], world[i] );

		VectorDeviceToSourceSpace( world[i] );
	}

	meshBuilder.Begin( pMesh, MATERIAL_TRIANGLES, 6 );

	meshBuilder.Position3fv( world[2].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[1].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[0].Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( world[3].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[2].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[0].Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( world[0].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[1].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( vec3_origin.Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( world[2].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[3].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( vec3_origin.Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( world[1].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[2].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( vec3_origin.Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3fv( world[3].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( world[0].Base() );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3fv( vec3_origin.Base() );
	meshBuilder.AdvanceVertex();

	meshBuilder.End();
}
