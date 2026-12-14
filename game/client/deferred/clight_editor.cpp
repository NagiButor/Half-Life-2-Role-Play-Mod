
#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_verbose.h"
#include "deferred/deferred_bounce.h"
#include "deferred/deferred_dlight_bridge.h"
#include "deferred/deferred_weaponlight.h"
#include "deferred/deferred_firelight.h"
#include "deferred/deferred_shadowcache.h"
#include "hl2rpm_forwardplus.h"

#ifdef SHADEREDITOR
#include "ShaderEditor/ShaderEditorSystem.h"
#include "ShaderEditor/IVShaderEditor.h"
#include "iviewrender_beams.h"
#include "viewrender.h"
#endif

#include <functional>
#include <stdarg.h>
#include <math.h>
#include <ctype.h>

#include "view_shared.h"
#include "view.h"

#include "collisionutils.h"
#include "beamdraw.h"
#include "materialsystem/itexture.h"

#include "filesystem.h"

#include "tier0/memdbgon.h"

static const int kLightConfigFlagMask = ( DEFLIGHT_ENABLED | DEFLIGHT_SHADOW_ENABLED | DEFLIGHT_COOKIE_ENABLED | DEFLIGHT_VOLUMETRICS_ENABLED | DEFLIGHT_LIGHTSTYLE_ENABLED );
static const int kDefaultShadowDist = 1536;
static const int kDefaultShadowRange = 512;
static const int kMinVolumeSamples = 12;
static const int kMaxVolumeSamples = 48;
static const int kDefaultVolumeSamples = 28;
static const float kDefaultSpotInnerDeg = 30.0f;
static const float kDefaultSpotOuterDeg = 45.0f;

#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
static int GetLiveVolumetricSampleCap()
{
	static ConVarRef cvarVolSamples( "r_deferred_volumetrics_samples" );
	if ( cvarVolSamples.IsValid() )
		return Max( kMinVolumeSamples, cvarVolSamples.GetInt() );
	return kDefaultVolumeSamples;
}
#endif

static bool IsDeferredLightClassname( const char *pszClass )
{
	return pszClass != NULL && ( !Q_stricmp( pszClass, "light_deferred" ) || !Q_stricmp( pszClass, "light_deferred_spot" ) );
}

static bool IsAbsolutePathSimple( const char *pszPath )
{
	if ( pszPath == NULL || *pszPath == 0 )
		return false;

	if ( ( ( pszPath[0] >= 'A' && pszPath[0] <= 'Z' ) || ( pszPath[0] >= 'a' && pszPath[0] <= 'z' ) ) && pszPath[1] == ':' )
		return true;

	return pszPath[0] == '/' || pszPath[0] == '\\';
}

static void NormalizeVmfPath( const char *pszIn, char *pszOut, int maxLen )
{
	if ( pszIn == NULL || maxLen <= 0 )
	{
		if ( pszOut && maxLen > 0 )
			*pszOut = 0;
		return;
	}

	Q_snprintf( pszOut, maxLen, "%s", pszIn );
	Q_FixSlashes( pszOut );

	if ( !IsAbsolutePathSimple( pszOut ) )
	{
		char fullPath[MAX_PATH * 4];
		if ( g_pFullFileSystem->RelativePathToFullPath( pszOut, "MOD", fullPath, sizeof( fullPath ) ) )
		{
			Q_strncpy( pszOut, fullPath, maxLen );
			pszOut[maxLen - 1] = 0;
			Q_FixSlashes( pszOut );
		}
	}
}

static bool ReadWholeFileBinary( const char *pszPath, CUtlBuffer &outBuf )
{
	outBuf.Purge();
	outBuf.SetBufferType( false, false );
	if ( !pszPath || !*pszPath )
		return false;

	const char *pszPathID = IsAbsolutePathSimple( pszPath ) ? NULL : "MOD";
	FileHandle_t hFile = g_pFullFileSystem->Open( pszPath, "rb", pszPathID );
	if ( !hFile && pszPathID != NULL )
		hFile = g_pFullFileSystem->Open( pszPath, "rb", "GAME" );
	if ( !hFile )
		return false;

	const unsigned int nSize = g_pFullFileSystem->Size( hFile );
	outBuf.EnsureCapacity( (int)nSize + 1 );
	if ( nSize > 0 )
	{
		const int nRead = g_pFullFileSystem->Read( outBuf.Base(), (int)nSize, hFile );
		g_pFullFileSystem->Close( hFile );
		if ( nRead != (int)nSize )
		{
			outBuf.Purge();
			return false;
		}
		outBuf.SeekPut( CUtlBuffer::SEEK_HEAD, nRead );
	}
	else
	{
		g_pFullFileSystem->Close( hFile );
		outBuf.SeekPut( CUtlBuffer::SEEK_HEAD, 0 );
	}

	// Place a non-counted NUL sentinel right past the valid byte range for safe C-string peeks.
	static_cast<char*>( outBuf.Base() )[ outBuf.TellPut() ] = '\0';
	return true;
}

static bool WriteWholeFileBinary( const char *pszPath, const void *pData, int nBytes )
{
	if ( !pszPath || !*pszPath || ( nBytes > 0 && !pData ) )
		return false;

	const char *pszPathID = IsAbsolutePathSimple( pszPath ) ? NULL : "MOD";
	FileHandle_t hFile = g_pFullFileSystem->Open( pszPath, "wb", pszPathID );
	if ( !hFile )
		return false;

	int nWritten = 0;
	if ( nBytes > 0 )
		nWritten = g_pFullFileSystem->Write( pData, nBytes, hFile );

	g_pFullFileSystem->Close( hFile );
	return ( nWritten == nBytes );
}

static void AppendEscapedVmfString( CUtlBuffer &buf, const char *psz )
{
	buf.PutChar( '"' );
	if ( psz )
	{
		for ( const char *p = psz; *p; ++p )
		{
			if ( *p == '"' )
				buf.PutChar( '\\' );
			buf.PutChar( *p );
		}
	}
	buf.PutChar( '"' );
}

// ---------------------------------------------------------------------------
// Non-destructive VMF top-level entity block scanner
// Preserves all comments, world/solid/side/group blocks, empty "" values,
// escaped quotes, and formatting verbatim.
// ---------------------------------------------------------------------------
struct VmfEntitySpan_t
{
	int iBlockStart;	// Byte offset of start of line containing "entity"
	int iBraceOpen;		// Byte offset of '{'
	int iBraceClose;	// Byte offset of matching '}'
	int iBlockEnd;		// Byte offset past trailing newline of '}'
};

static bool ParseQuotedPairOnLine( const char *pLine, int nLen, char *pszKey, int nKeyMax, char *pszVal, int nValMax )
{
	int i = 0;
	while ( i < nLen && ( pLine[i] == ' ' || pLine[i] == '\t' ) )
		++i;
	if ( i >= nLen || pLine[i] != '"' )
		return false;
	++i;

	int k = 0;
	while ( i < nLen && pLine[i] != '"' )
	{
		if ( pLine[i] == '\\' && ( i + 1 ) < nLen && pLine[i + 1] == '"' )
			++i;
		if ( k < nKeyMax - 1 )
			pszKey[k++] = pLine[i];
		++i;
	}
	if ( i >= nLen || pLine[i] != '"' )
		return false;
	pszKey[k] = '\0';
	++i;

	while ( i < nLen && ( pLine[i] == ' ' || pLine[i] == '\t' ) )
		++i;
	if ( i >= nLen || pLine[i] != '"' )
		return false;
	++i;

	int v = 0;
	while ( i < nLen && pLine[i] != '"' )
	{
		if ( pLine[i] == '\\' && ( i + 1 ) < nLen && pLine[i + 1] == '"' )
			++i;
		if ( v < nValMax - 1 )
			pszVal[v++] = pLine[i];
		++i;
	}
	if ( i >= nLen || pLine[i] != '"' )
		return false;
	pszVal[v] = '\0';
	return true;
}

static void ScanTopLevelVmfEntities( const char *pText, int nLen, CUtlVector< VmfEntitySpan_t > &outEntities )
{
	outEntities.RemoveAll();
	if ( !pText || nLen <= 0 )
		return;

	int iDepth = 0;
	bool bInQuote = false;
	int iLineStart = 0;
	int iLastHeaderStart = -1;
	bool bLastHeaderIsEntity = false;
	VmfEntitySpan_t curSpan = { 0, 0, 0, 0 };
	bool bInEntity = false;

	for ( int i = 0; i < nLen; )
	{
		const char c = pText[i];

		if ( bInQuote )
		{
			if ( c == '\\' && ( i + 1 ) < nLen )
			{
				i += 2;
				continue;
			}
			if ( c == '"' )
				bInQuote = false;
			else if ( c == '\n' )
			{
				bInQuote = false;
				iLineStart = i + 1;
			}
			++i;
			continue;
		}

		// Line comment outside quotes
		if ( c == '/' && ( i + 1 ) < nLen && pText[i + 1] == '/' )
		{
			while ( i < nLen && pText[i] != '\n' )
				++i;
			if ( i < nLen )
			{
				++i;
				iLineStart = i;
			}
			continue;
		}

		if ( c == '"' )
		{
			bInQuote = true;
			++i;
			continue;
		}

		if ( c == '{' )
		{
			if ( iDepth == 0 && bLastHeaderIsEntity && iLastHeaderStart >= 0 )
			{
				bInEntity = true;
				curSpan.iBlockStart = iLastHeaderStart;
				curSpan.iBraceOpen = i;
			}
			++iDepth;
			bLastHeaderIsEntity = false;
			iLastHeaderStart = -1;
			++i;
			continue;
		}

		if ( c == '}' )
		{
			if ( iDepth > 0 )
				--iDepth;
			if ( iDepth == 0 && bInEntity )
			{
				curSpan.iBraceClose = i;
				int iEnd = i + 1;
				while ( iEnd < nLen && ( pText[iEnd] == ' ' || pText[iEnd] == '\t' ) )
					++iEnd;
				if ( iEnd < nLen && pText[iEnd] == '\r' )
					++iEnd;
				if ( iEnd < nLen && pText[iEnd] == '\n' )
					++iEnd;
				curSpan.iBlockEnd = iEnd;
				outEntities.AddToTail( curSpan );
				bInEntity = false;
			}
			++i;
			continue;
		}

		if ( c == '\n' )
		{
			if ( iDepth == 0 )
			{
				int s = iLineStart;
				int e = i;
				if ( e > s && pText[e - 1] == '\r' )
					--e;
				while ( s < e && ( pText[s] == ' ' || pText[s] == '\t' ) )
					++s;
				while ( e > s && ( pText[e - 1] == ' ' || pText[e - 1] == '\t' ) )
					--e;
				if ( e > s )
				{
					const int tokLen = e - s;
					if ( ( tokLen == 6 && !Q_strnicmp( pText + s, "entity", 6 ) ) ||
						( tokLen == 8 && !Q_strnicmp( pText + s, "\"entity\"", 8 ) ) )
					{
						iLastHeaderStart = iLineStart;
						bLastHeaderIsEntity = true;
					}
					else
					{
						bLastHeaderIsEntity = false;
						iLastHeaderStart = -1;
					}
				}
			}
			++i;
			iLineStart = i;
			continue;
		}

		++i;
	}
}

static KeyValues *ParseEntityDepth1Keys( const char *pText, const VmfEntitySpan_t &span )
{
	KeyValues *pKV = new KeyValues( "entity" );
	int iSubDepth = 0;
	int i = span.iBraceOpen + 1;
	const int iLimit = span.iBraceClose;

	while ( i < iLimit )
	{
		const int iLineStart = i;
		while ( i < iLimit && pText[i] != '\n' )
			++i;
		int iLineEnd = i;
		if ( iLineEnd > iLineStart && pText[iLineEnd - 1] == '\r' )
			--iLineEnd;
		if ( i < iLimit && pText[i] == '\n' )
			++i;

		const char *pLine = pText + iLineStart;
		const int nLineLen = iLineEnd - iLineStart;

		// Count braces outside quotes on this line
		bool bInQ = false;
		bool bHasBrace = false;
		for ( int j = 0; j < nLineLen; ++j )
		{
			if ( bInQ )
			{
				if ( pLine[j] == '\\' && ( j + 1 ) < nLineLen )
				{
					++j;
					continue;
				}
				if ( pLine[j] == '"' )
					bInQ = false;
			}
			else
			{
				if ( pLine[j] == '/' && ( j + 1 ) < nLineLen && pLine[j + 1] == '/' )
					break;
				if ( pLine[j] == '"' )
					bInQ = true;
				else if ( pLine[j] == '{' )
				{
					++iSubDepth;
					bHasBrace = true;
				}
				else if ( pLine[j] == '}' )
				{
					if ( iSubDepth > 0 )
						--iSubDepth;
					bHasBrace = true;
				}
			}
		}

		if ( iSubDepth == 0 && !bHasBrace )
		{
			char szKey[128];
			char szVal[512];
			if ( ParseQuotedPairOnLine( pLine, nLineLen, szKey, sizeof( szKey ), szVal, sizeof( szVal ) ) && szKey[0] != '\0' )
			{
				pKV->SetString( szKey, szVal );
			}
		}
	}

	return pKV;
}

static int FindMaxVmfIdAcrossFile( const char *pText, int nLen )
{
	int iMaxId = 0;
	int i = 0;
	while ( i < nLen )
	{
		const int iLineStart = i;
		while ( i < nLen && pText[i] != '\n' )
			++i;
		int iLineEnd = i;
		if ( iLineEnd > iLineStart && pText[iLineEnd - 1] == '\r' )
			--iLineEnd;
		if ( i < nLen && pText[i] == '\n' )
			++i;

		char szKey[32];
		char szVal[64];
		if ( ParseQuotedPairOnLine( pText + iLineStart, iLineEnd - iLineStart, szKey, sizeof( szKey ), szVal, sizeof( szVal ) ) )
		{
			if ( !Q_stricmp( szKey, "id" ) )
			{
				const int id = atoi( szVal );
				if ( id > iMaxId )
					iMaxId = id;
			}
		}
	}
	return iMaxId;
}

static void DetectLineEnding( const char *pText, int nLen, const char *&pszEOL )
{
	for ( int i = 0; i < nLen; ++i )
	{
		if ( pText[i] == '\n' )
		{
			pszEOL = ( i > 0 && pText[i - 1] == '\r' ) ? "\r\n" : "\n";
			return;
		}
	}
	pszEOL = "\r\n";
}

static void PatchEntityBlockText( const char *pText, const VmfEntitySpan_t &span, KeyValues *pUpdates, const char *pszEOL, CUtlBuffer &outBuf )
{
	// Track which keys from pUpdates we already replaced in-place.
	CUtlVector< KeyValues* > hRemaining;
	for ( KeyValues *pVal = pUpdates->GetFirstValue(); pVal; pVal = pVal->GetNextValue() )
		hRemaining.AddToTail( pVal );

	// Emit header through '{' and its trailing newline.
	int iBodyStart = span.iBraceOpen + 1;
	if ( iBodyStart < span.iBraceClose && pText[iBodyStart] == '\r' )
		++iBodyStart;
	if ( iBodyStart < span.iBraceClose && pText[iBodyStart] == '\n' )
		++iBodyStart;

	outBuf.Put( pText + span.iBlockStart, iBodyStart - span.iBlockStart );

	bool bInsertedMissing = false;
	int iSubDepth = 0;
	int i = iBodyStart;
	const int iLimit = span.iBraceClose;

	auto FlushMissingKeys = [&]()
	{
		if ( bInsertedMissing )
			return;
		bInsertedMissing = true;
		FOR_EACH_VEC( hRemaining, r )
		{
			KeyValues *pVal = hRemaining[r];
			if ( !pVal )
				continue;
			outBuf.PutChar( '\t' );
			AppendEscapedVmfString( outBuf, pVal->GetName() );
			outBuf.PutChar( ' ' );
			AppendEscapedVmfString( outBuf, pVal->GetString() );
			outBuf.Put( pszEOL, Q_strlen( pszEOL ) );
		}
	};

	while ( i < iLimit )
	{
		const int iLineStart = i;
		while ( i < iLimit && pText[i] != '\n' )
			++i;
		int iLineContentEnd = i;
		if ( iLineContentEnd > iLineStart && pText[iLineContentEnd - 1] == '\r' )
			--iLineContentEnd;
		const int iNextLine = ( i < iLimit && pText[i] == '\n' ) ? ( i + 1 ) : i;

		const char *pLine = pText + iLineStart;
		const int nContentLen = iLineContentEnd - iLineStart;

		if ( iSubDepth == 0 )
		{
			char szKey[128];
			char szVal[512];
			if ( ParseQuotedPairOnLine( pLine, nContentLen, szKey, sizeof( szKey ), szVal, sizeof( szVal ) ) )
			{
				int iMatchIdx = -1;
				FOR_EACH_VEC( hRemaining, r )
				{
					if ( hRemaining[r] && !Q_stricmp( hRemaining[r]->GetName(), szKey ) )
					{
						iMatchIdx = r;
						break;
					}
				}

				if ( iMatchIdx >= 0 )
				{
					// Preserve leading indentation verbatim
					int iIndent = 0;
					while ( iIndent < nContentLen && ( pLine[iIndent] == ' ' || pLine[iIndent] == '\t' ) )
						++iIndent;
					if ( iIndent > 0 )
						outBuf.Put( pLine, iIndent );
					else
						outBuf.PutChar( '\t' );

					AppendEscapedVmfString( outBuf, szKey );
					outBuf.PutChar( ' ' );
					AppendEscapedVmfString( outBuf, hRemaining[iMatchIdx]->GetString() );
					outBuf.Put( pszEOL, Q_strlen( pszEOL ) );

					hRemaining[iMatchIdx] = NULL;
					i = iNextLine;
					continue;
				}
			}
			else
			{
				// Check if we're starting a nested sub-block (e.g. "editor" or "connections") -
				// insert any newly-added keys cleanly right before sub-blocks.
				int s = 0;
				while ( s < nContentLen && ( pLine[s] == ' ' || pLine[s] == '\t' ) )
					++s;
				if ( s < nContentLen && pLine[s] != '/' && pLine[s] != '}' )
				{
					FlushMissingKeys();
				}
			}
		}

		// Update sub-block brace depth for this verbatim line
		bool bInQ = false;
		for ( int j = 0; j < nContentLen; ++j )
		{
			if ( bInQ )
			{
				if ( pLine[j] == '\\' && ( j + 1 ) < nContentLen )
				{
					++j;
					continue;
				}
				if ( pLine[j] == '"' )
					bInQ = false;
			}
			else
			{
				if ( pLine[j] == '/' && ( j + 1 ) < nContentLen && pLine[j + 1] == '/' )
					break;
				if ( pLine[j] == '"' )
					bInQ = true;
				else if ( pLine[j] == '{' )
					++iSubDepth;
				else if ( pLine[j] == '}' && iSubDepth > 0 )
					--iSubDepth;
			}
		}

		outBuf.Put( pText + iLineStart, iNextLine - iLineStart );
		i = iNextLine;
	}

	FlushMissingKeys();

	// Emit closing '}' and trailing newline verbatim.
	outBuf.Put( pText + span.iBraceClose, span.iBlockEnd - span.iBraceClose );
}

static void AppendNewLightEntityBlock( CUtlBuffer &outBuf, KeyValues *pKV, const char *pszEOL )
{
	const int nEol = Q_strlen( pszEOL );
	outBuf.Put( "entity", 6 );
	outBuf.Put( pszEOL, nEol );
	outBuf.Put( "{", 1 );
	outBuf.Put( pszEOL, nEol );

	for ( KeyValues *pVal = pKV->GetFirstValue(); pVal; pVal = pVal->GetNextValue() )
	{
		outBuf.PutChar( '\t' );
		AppendEscapedVmfString( outBuf, pVal->GetName() );
		outBuf.PutChar( ' ' );
		AppendEscapedVmfString( outBuf, pVal->GetString() );
		outBuf.Put( pszEOL, nEol );
	}

	outBuf.Put( "\teditor", 7 );
	outBuf.Put( pszEOL, nEol );
	outBuf.Put( "\t{", 2 );
	outBuf.Put( pszEOL, nEol );
	outBuf.Put( "\t\t\"color\" \"220 30 220\"", 22 );
	outBuf.Put( pszEOL, nEol );
	outBuf.Put( "\t\t\"visgroupshown\" \"1\"", 21 );
	outBuf.Put( pszEOL, nEol );
	outBuf.Put( "\t\t\"visgroupautoshown\" \"1\"", 25 );
	outBuf.Put( pszEOL, nEol );
	outBuf.Put( "\t}", 2 );
	outBuf.Put( pszEOL, nEol );
	outBuf.Put( "}", 1 );
	outBuf.Put( pszEOL, nEol );
}

// ---------------------------------------------------------------------------
// Curated quick light presets
// ---------------------------------------------------------------------------
struct EditorLightPreset_t
{
	const char *pszId;
	const char *pszDisplayName;
	int iLightType;
	const char *pszDiffuse;
	const char *pszAmbient;
	float flRadius;
	float flPower;
	float flConeInner;
	float flConeOuter;
	int iSpawnFlags;
	int iShadowDist;
	int iShadowRange;
	int iVolumeSamples;
	float flStyleAmt;
	float flStyleSpeed;
	float flStyleSmooth;
	float flStyleRandom;
	bool bAimDownOnCreate;
};

static const EditorLightPreset_t g_EditorLightPresets[] =
{
	{ "warm_bulb",        "Warm Bulb (Point)",         DEFLIGHTTYPE_POINT, "255 205 145 420", "255 180 110 24",  320.0f, 1.8f, 30.0f, 45.0f, DEFLIGHT_ENABLED, 1536, 512, 28, 0.0f, 2.0f, 0.5f, 0.5f, false },
	{ "cool_tube",        "Cool Tube (Point)",         DEFLIGHTTYPE_POINT, "195 225 255 380", "160 200 255 20",  384.0f, 1.6f, 30.0f, 45.0f, DEFLIGHT_ENABLED, 1536, 512, 28, 0.0f, 2.0f, 0.5f, 0.5f, false },
	{ "flashlight_spot",  "Flashlight (Spot)",         DEFLIGHTTYPE_SPOT,  "255 245 225 900", "200 210 230 0",   768.0f, 1.5f, 26.0f, 44.0f, DEFLIGHT_ENABLED | DEFLIGHT_SHADOW_ENABLED, 1536, 512, 28, 0.0f, 2.0f, 0.5f, 0.5f, false },
	{ "streetlight_spot", "Streetlight (Spot)",        DEFLIGHTTYPE_SPOT,  "255 190 115 1100","255 160 90 16",  1024.0f, 1.7f, 45.0f, 75.0f, DEFLIGHT_ENABLED | DEFLIGHT_SHADOW_ENABLED, 2048, 512, 28, 0.0f, 2.0f, 0.5f, 0.5f, true  },
	{ "volumetric_shaft", "Volumetric Shaft (Spot)",   DEFLIGHTTYPE_SPOT,  "220 235 255 1200","180 205 255 0",  1024.0f, 1.5f, 22.0f, 42.0f, DEFLIGHT_ENABLED | DEFLIGHT_SHADOW_ENABLED | DEFLIGHT_VOLUMETRICS_ENABLED, 2048, 512, 28, 0.0f, 2.0f, 0.5f, 0.5f, false },
	{ "fire_ember",       "Fire / Ember (Flicker)",    DEFLIGHTTYPE_POINT, "255 130 45 520",  "255 90 25 20",    280.0f, 2.0f, 30.0f, 45.0f, DEFLIGHT_ENABLED | DEFLIGHT_LIGHTSTYLE_ENABLED, 1024, 384, 28, 0.35f, 8.0f, 0.35f, 0.70f, false },
};

static void EnsureValidSpotCones( def_light_t *pLight )
{
	if ( !pLight || !pLight->IsSpot() )
		return;

	const float kMaxValidCosOuter = (float)SPOT_DEGREE_TO_RAD( 2.0f );
	const float kMinValidCosOuter = (float)SPOT_DEGREE_TO_RAD( 179.0f );
	const float kMaxValidCosInner = (float)SPOT_DEGREE_TO_RAD( 0.5f );

	if ( !IsFinite( pLight->flSpotCone_Inner ) || !IsFinite( pLight->flSpotCone_Outer ) ||
		pLight->flSpotCone_Outer >= kMaxValidCosOuter ||
		pLight->flSpotCone_Outer <= kMinValidCosOuter )
	{
		pLight->flSpotCone_Inner = (float)SPOT_DEGREE_TO_RAD( kDefaultSpotInnerDeg );
		pLight->flSpotCone_Outer = (float)SPOT_DEGREE_TO_RAD( kDefaultSpotOuterDeg );
		return;
	}

	if ( pLight->flSpotCone_Inner <= pLight->flSpotCone_Outer + 0.002f ||
		pLight->flSpotCone_Inner > kMaxValidCosInner )
	{
		const float flOuterDeg = clamp( (float)SPOT_RAD_TO_DEGREE( clamp( pLight->flSpotCone_Outer, -1.0f, 1.0f ) ), 4.0f, 178.0f );
		const float flInnerDeg = clamp( flOuterDeg * 0.67f, 1.0f, flOuterDeg - 2.0f );
		pLight->flSpotCone_Inner = (float)SPOT_DEGREE_TO_RAD( flInnerDeg );
		pLight->flSpotCone_Outer = (float)SPOT_DEGREE_TO_RAD( flOuterDeg );
	}
}

static void EnsureDefaultShadowDistances( def_light_t *pLight )
{
	if ( !pLight )
		return;
	if ( pLight->iShadow_Dist == 0 && pLight->iShadow_Range == 0 )
	{
		pLight->iShadow_Dist = kDefaultShadowDist;
		pLight->iShadow_Range = kDefaultShadowRange;
	}
}

static const char *GetCookieNameForLight( const def_light_editor_t *pLight )
{
	if ( !pLight || !pLight->bHasValidCookie || g_pStringTable_LightCookies == NULL )
		return "";
	if ( pLight->iCookieIndex >= g_pStringTable_LightCookies->GetNumStrings() )
		return "";
	const char *psz = g_pStringTable_LightCookies->GetString( pLight->iCookieIndex );
	return ( psz != NULL ) ? psz : "";
}

static void ClearEditorLightCookie( def_light_editor_t *pLight, bool bClearFlag = true )
{
	if ( !pLight )
		return;
	pLight->ClearCookie();
	pLight->iCookieIndex = 0;
	pLight->bHasValidCookie = false;
	if ( bClearFlag )
		pLight->iFlags &= ~DEFLIGHT_COOKIE_ENABLED;
}

static bool SyncCookieValidityFromKV( def_light_editor_t *pLight, KeyValues *pKV )
{
	if ( !pLight )
		return false;
	const char *pszCookie = pKV ? pKV->GetString( GetLightParamName( LPARAM_COOKIETEX ), "" ) : "";
	if ( !pszCookie || !*pszCookie )
	{
		ClearEditorLightCookie( pLight, false );
		return false;
	}
	if ( g_pStringTable_LightCookies != NULL &&
		pLight->iCookieIndex < g_pStringTable_LightCookies->GetNumStrings() )
	{
		const char *pszStored = g_pStringTable_LightCookies->GetString( pLight->iCookieIndex );
		if ( pszStored && !Q_stricmp( pszStored, pszCookie ) )
		{
			pLight->bHasValidCookie = true;
			return true;
		}
	}
	pLight->bHasValidCookie = false;
	return false;
}

static CLightingEditor __g_lightingEditor;
CLightingEditor *GetLightingEditor()
{
	return &__g_lightingEditor;
}

#ifdef SHADEREDITOR
extern IVShaderEditor *shaderEdit;
#endif

def_light_editor_t::def_light_editor_t()
{
	iEditorId = -1;
	pWorldLight = NULL;
	pSourceLight = NULL;
	bSourceWasWorldLight = false;
	bOwnsWorldLight = false;
	bHasValidCookie = false;
	vecOriginalPos.Init();
	bHasOriginalPos = false;
}

CLightingEditor::UndoStep_t::~UndoStep_t()
{
	FOR_EACH_VEC( lights, i )
	{
		if ( lights[i] )
			lights[i]->deleteThis();
	}
	lights.Purge();
	selectedIndices.Purge();
}

CLightingEditor::CLightingEditor()
	: BaseClass( "LightingEditorSystem" )
{
	m_bActive = false;
	m_bLightsActive = false;
	m_bGlobalLightEdited = false;
	m_bDirtyVmf = false;
	m_bInContinuousEdit = false;
	m_bSelectionCenterLocked = false;

	m_iDebugMode = EDITOR_DBG_OFF;

	m_pKVGlobalLight = NULL;
	*m_szCurrentVmf = 0;
	*m_szStatusMsg = 0;
	m_flStatusMsgTime = -100.0f;

	m_vecEditorView_Origin = vec3_origin;
	m_angEditorView_Angles = vec3_angle;

	m_vecEditorView_Velocity = vec3_origin;
	m_vecMoveDir = vec3_origin;
	m_flMoveUp = 0.0f;
	m_bMoveBoost = false;
	m_flFlySpeedScale = 1.0f;
	m_vecSelectionCenterCache.Init();

	m_iGridSnap = 0;
	m_flAngleSnap = 0.0f;
	m_bShowCones = true;
	m_bShowRadii = true;
	m_bShowAllCones = false;

	m_iInteractionMode = EDITORINTERACTION_SELECT;
	m_iCurrentSelectedAxis = EDITORAXIS_NONE;
}

CLightingEditor::~CLightingEditor()
{
	ClearUndoHistory();
	ClearLastSavedSnapshot();
	DestroyAllOwnedWorldLights();

	if ( m_pKVGlobalLight )
	{
		m_pKVGlobalLight->deleteThis();
		m_pKVGlobalLight = NULL;
	}
}

// Strict weak ordering comparator (returns 0 on equality).
int DefLightSort( def_light_t *const *d0, def_light_t *const *d1 )
{
	const Vector &viewOrg = CurrentViewOrigin();
	const float dist0 = ( viewOrg - ( *d0 )->pos ).LengthSqr();
	const float dist1 = ( viewOrg - ( *d1 )->pos ).LengthSqr();

	if ( dist0 > dist1 )
		return -1;
	if ( dist0 < dist1 )
		return 1;
	return 0;
}

static void EnsureEditorBaseMaterials( CMaterialReference &matSprite, CMaterialReference &matSelect, CMaterialReference &matHelper )
{
	if ( !matSprite || matSprite->IsErrorMaterial() )
	{
		matSprite.Shutdown();
		matSprite.Init( "deferred/editor_light", TEXTURE_GROUP_OTHER, false );
		if ( !matSprite || matSprite->IsErrorMaterial() )
		{
			matSprite.Shutdown();
			KeyValues *pVMT = new KeyValues( "UnlitGeneric" );
			pVMT->SetString( "$basetexture", "sprites/light_glow02" );
			pVMT->SetInt( "$additive", 1 );
			pVMT->SetInt( "$vertexcolor", 1 );
			pVMT->SetInt( "$vertexalpha", 1 );
			pVMT->SetInt( "$nofog", 1 );
			pVMT->SetInt( "$nocull", 1 );
			pVMT->SetFloat( "$hdrcolorscale", 2.0f );
			matSprite.Init( materials->CreateMaterial( "__def_editor_light_sprite", pVMT ) );
			if ( matSprite )
				matSprite->Refresh();
		}
	}

	if ( !matSelect || matSelect->IsErrorMaterial() )
	{
		matSelect.Shutdown();
		matSelect.Init( "deferred/editor_select", TEXTURE_GROUP_OTHER, false );
		if ( !matSelect || matSelect->IsErrorMaterial() )
		{
			matSelect.Shutdown();
			KeyValues *pVMT = new KeyValues( "UnlitGeneric" );
			pVMT->SetString( "$basetexture", "white" );
			pVMT->SetInt( "$additive", 1 );
			pVMT->SetInt( "$vertexcolor", 1 );
			pVMT->SetInt( "$vertexalpha", 1 );
			pVMT->SetFloat( "$alpha", 0.25f );
			pVMT->SetInt( "$nofog", 1 );
			pVMT->SetInt( "$nocull", 1 );
			matSelect.Init( materials->CreateMaterial( "__def_editor_select", pVMT ) );
			if ( matSelect )
				matSelect->Refresh();
		}
	}

	if ( !matHelper || matHelper->IsErrorMaterial() )
	{
		matHelper.Shutdown();
		matHelper.Init( "deferred/editor_helper", TEXTURE_GROUP_OTHER, false );
		if ( !matHelper || matHelper->IsErrorMaterial() )
		{
			matHelper.Shutdown();
			KeyValues *pVMT = new KeyValues( "UnlitGeneric" );
			pVMT->SetString( "$basetexture", "white" );
			pVMT->SetInt( "$vertexcolor", 1 );
			pVMT->SetInt( "$vertexalpha", 1 );
			pVMT->SetInt( "$translucent", 1 );
			pVMT->SetInt( "$nofog", 1 );
			pVMT->SetInt( "$nocull", 1 );
			matHelper.Init( materials->CreateMaterial( "__def_editor_helper", pVMT ) );
			if ( matHelper )
				matHelper->Refresh();
		}
	}
}

bool CLightingEditor::Init()
{
	EnsureEditorBaseMaterials( m_matSprite_Light, m_matSelect, m_matHelper );
	return true;
}

void CLightingEditor::Shutdown()
{
	FlushEditorLights( true );
	DestroyAllOwnedWorldLights();
	ClearUndoHistory();
	ClearLastSavedSnapshot();

	if ( m_pKVGlobalLight != NULL )
	{
		m_pKVGlobalLight->deleteThis();
		m_pKVGlobalLight = NULL;
	}

	m_matSprite_Light.Shutdown();
	m_matSelect.Shutdown();
	m_matHelper.Shutdown();
	m_matHelperNoZ.Shutdown();
	m_matDebugDepth.Shutdown();
	m_matDebugNormals.Shutdown();
	m_matDebugLightaccum.Shutdown();
	m_matDebugAlbedo.Shutdown();
	m_matDebugVolum.Shutdown();
}

void CLightingEditor::EnsureHelperNoZMaterial()
{
	if ( m_matHelperNoZ )
		return;

	KeyValues *pVMT = new KeyValues( "UnlitGeneric" );
	pVMT->SetString( "$basetexture", "white" );
	pVMT->SetInt( "$vertexcolor", 1 );
	pVMT->SetInt( "$vertexalpha", 1 );
	pVMT->SetInt( "$translucent", 1 );
	pVMT->SetInt( "$nofog", 1 );
	pVMT->SetInt( "$ignorez", 1 );
	m_matHelperNoZ.Init( materials->CreateMaterial( "__def_editor_helper_noz", pVMT ) );
}

void CLightingEditor::LevelInitPostEntity()
{
	CDeferredLightGlobal *pGlobal = GetGlobalLight();
	if ( pGlobal != NULL )
		m_EditorGlobalState = pGlobal->GetState();
	else
		m_EditorGlobalState = lightData_Global_t();

	m_bGlobalLightEdited = false;
	m_bDirtyVmf = false;
}

void CLightingEditor::LevelShutdownPreEntity()
{
	// Do NOT materialize new owned world lights right before unloading the map.
	m_bActive = false;
	if ( m_bLightsActive && GetLightingManager() != NULL )
	{
		ApplyEditorLightsToWorld( false );
		m_bLightsActive = false;
		GetLightingManager()->SetRenderWorldLights( true );
	}

	FlushEditorLights( true );
	DestroyAllOwnedWorldLights();
	ClearUndoHistory();
	ClearLastSavedSnapshot();

	if ( m_pKVGlobalLight != NULL )
	{
		m_pKVGlobalLight->deleteThis();
		m_pKVGlobalLight = NULL;
	}

	m_bGlobalLightEdited = false;
	m_bDirtyVmf = false;
	m_bInContinuousEdit = false;
	m_szCurrentVmf[0] = '\0';
	m_szStatusMsg[0] = '\0';
	m_iCurrentSelectedAxis = EDITORAXIS_NONE;
	SetDebugMode( EDITOR_DBG_OFF );
}

void CLightingEditor::OnExternalLightDestroyed( const def_light_t *pLight )
{
	if ( !pLight )
		return;

	// Never treat our own owned backing light as an external entity here.
	if ( m_hOwnedWorldLights.HasElement( const_cast<def_light_t*>( pLight ) ) )
		return;

	FOR_EACH_VEC( m_hEditorLights, i )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hEditorLights[i] );
		if ( !pE )
			continue;

		if ( pE->pSourceLight == pLight )
			pE->pSourceLight = NULL;

		if ( pE->pWorldLight == pLight && !pE->bOwnsWorldLight )
			pE->pWorldLight = NULL;
	}
}

void CLightingEditor::DestroyOwnedWorldLight( def_light_t *pW )
{
	if ( !pW )
		return;

	if ( m_hOwnedWorldLights.FindAndRemove( pW ) )
	{
		if ( GetLightingManager() != NULL )
			GetLightingManager()->RemoveLight( pW );
		DeferredShadowCache_OnLightRemoved( pW );
		delete pW;
	}
}

void CLightingEditor::DestroyAllOwnedWorldLights()
{
	FOR_EACH_VEC( m_hOwnedWorldLights, i )
	{
		def_light_t *pW = m_hOwnedWorldLights[i];
		if ( !pW )
			continue;
		if ( GetLightingManager() != NULL )
			GetLightingManager()->RemoveLight( pW );
		DeferredShadowCache_OnLightRemoved( pW );
		delete pW;
	}
	m_hOwnedWorldLights.Purge();
}

bool CLightingEditor::IsLightingEditorAllowed()
{
	if ( !engine->IsInGame() )
		return false;

	const bool bRendererSupported =
		( GetDeferredManager() != NULL && GetDeferredManager()->IsDeferredRenderingEnabled() )
		|| ForwardPlus_IsEnabled();
	if ( !bRendererSupported )
		return false;

	// Allow seamlessly in single-player / local maps (e.g. map canyon_loop).
	// In multiplayer sessions, require sv_cheats 1 so remote clients cannot wallhack/free-fly.
	if ( gpGlobals && gpGlobals->maxClients > 1 )
	{
		static ConVarRef cvarCheats( "sv_cheats" );
		if ( cvarCheats.IsValid() && !cvarCheats.GetBool() )
			return false;
	}

	return true;
}

void CLightingEditor::SetMoveInput( float flForward, float flRight, float flUp, bool bBoost )
{
	m_vecMoveDir.x = clamp( flForward, -1.0f, 1.0f );
	m_vecMoveDir.y = clamp( flRight, -1.0f, 1.0f );
	m_vecMoveDir.z = bBoost ? 1.0f : 0.0f;
	m_flMoveUp = clamp( flUp, -1.0f, 1.0f );
	m_bMoveBoost = bBoost;
}

void CLightingEditor::AdjustFlySpeedScale( int iWheelDelta )
{
	if ( iWheelDelta > 0 )
		m_flFlySpeedScale = Min( m_flFlySpeedScale * 1.25f, 8.0f );
	else if ( iWheelDelta < 0 )
		m_flFlySpeedScale = Max( m_flFlySpeedScale / 1.25f, 0.15f );

	SetStatusMessage( "Camera speed: %.0f u/s (%.2fx)", GetEffectiveFlySpeed(), m_flFlySpeedScale );
}

float CLightingEditor::GetEffectiveFlySpeed() const
{
	const float flBase = ( m_bMoveBoost || m_vecMoveDir.z > 0.5f ) ? 700.0f : 300.0f;
	return flBase * m_flFlySpeedScale;
}

void CLightingEditor::Update( float ft )
{
	if ( !IsEditorActive() )
		return;

	if ( !IsLightingEditorAllowed() )
	{
		SetEditorActive( false );
		return;
	}

	const float flSafeDt = clamp( ft, 0.0f, 0.25f );

	Vector fwd, right;
	AngleVectors( m_angEditorView_Angles, &fwd, &right, NULL );

	const float flIdealSpeed = GetEffectiveFlySpeed();
	Vector vecIdealMove = fwd * m_vecMoveDir.x + right * m_vecMoveDir.y + Vector( 0.0f, 0.0f, 1.0f ) * m_flMoveUp;
	if ( vecIdealMove.LengthSqr() > 1.0f )
		vecIdealMove.NormalizeInPlace();
	vecIdealMove *= flIdealSpeed;

	// Exponential frame-rate-independent damping (stable even at <10 FPS hitches).
	const float flDamp = 1.0f - expf( -10.0f * flSafeDt );
	Vector vecDelta = vecIdealMove - m_vecEditorView_Velocity;
	if ( !vecDelta.IsZero() )
		m_vecEditorView_Velocity += vecDelta * flDamp;

	if ( m_vecEditorView_Velocity.LengthSqr() > 0.25f )
		m_vecEditorView_Origin += m_vecEditorView_Velocity * flSafeDt;
	else if ( vecIdealMove.IsZero() )
		m_vecEditorView_Velocity.Init();
}

void CLightingEditor::SetSelectionCenterLocked( bool locked )
{
	if ( locked && IsAnythingSelected() )
		m_vecSelectionCenterCache = GetSelectionCenter();

	m_bSelectionCenterLocked = locked;
}

CLightingEditor::EDITOR_DBG_MODES CLightingEditor::GetDebugMode()
{
	return m_iDebugMode;
}

void CLightingEditor::SetDebugMode( EDITOR_DBG_MODES mode )
{
	if ( mode < EDITOR_DBG_OFF || mode >= EDITOR_DBG_COUNT )
		mode = EDITOR_DBG_OFF;
	if ( mode != EDITOR_DBG_OFF && !( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() ) )
	{
		m_iDebugMode = EDITOR_DBG_OFF;
		SetStatusMessage( "G-buffer debug views are only available in Deferred mode" );
		return;
	}
	m_iDebugMode = mode;
}

void CLightingEditor::SetGridSnap( int iUnits )
{
	if ( iUnits < 0 )
		iUnits = 0;
	m_iGridSnap = iUnits;
	if ( m_iGridSnap > 0 )
		SetStatusMessage( "Grid snap: %d u", m_iGridSnap );
	else
		SetStatusMessage( "Grid snap: Off" );
}

void CLightingEditor::SetAngleSnap( float flDegrees )
{
	m_flAngleSnap = clamp( flDegrees, 0.0f, 90.0f );
	if ( m_flAngleSnap > 0.0f )
		SetStatusMessage( "Angle snap: %.0f deg", m_flAngleSnap );
	else
		SetStatusMessage( "Angle snap: Off" );
}

CLightingEditor::EDITOR_SELECTEDAXIS CLightingEditor::GetCurrentSelectedAxis()
{
	return m_iCurrentSelectedAxis;
}

void CLightingEditor::SetCurrentSelectedAxis( EDITOR_SELECTEDAXIS axis )
{
	m_iCurrentSelectedAxis = axis;
}

float CLightingEditor::GetGizmoScale( const Vector &center ) const
{
	const CViewSetup *setup = view ? view->GetViewSetup() : NULL;
	const Vector viewOrg = setup ? setup->origin : m_vecEditorView_Origin;
	const float flFov = setup ? clamp( setup->fov, 15.0f, 140.0f ) : 75.0f;
	const float flDist = Max( ( center - viewOrg ).Length(), 24.0f );
	const float flScale = flDist * tanf( DEG2RAD( flFov * 0.5f ) ) * 0.0055f;
	return clamp( flScale, 0.65f, 14.0f );
}

void CLightingEditor::OnRender()
{
	if ( !IsEditorActive() )
		return;

	if ( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() )
	{
#ifdef SHADEREDITOR
	const EDITOR_DBG_MODES dbg = GetDebugMode();
	if ( dbg != EDITOR_DBG_OFF && dbg <= EDITOR_DBG_NORMALS && g_ShaderEditorSystem->IsReady() )
	{
		const char *pszDebugList[] = {
			"dbg_editor_ppe_lighting",
			"dbg_editor_ppe_depth",
			"dbg_editor_ppe_normals",
		};
		const char *pszDebugName = pszDebugList[ dbg - 1 ];

		int iDbgIndex = shaderEdit->GetPPEIndex( pszDebugName );
		if ( iDbgIndex != -1 )
			shaderEdit->DrawPPEOnDemand( iDbgIndex );
	}
#else
	const EDITOR_DBG_MODES dbg = GetDebugMode();
	ITexture *pTex = NULL;
	CMaterialReference *pMatRef = NULL;
	const char *pszMatName = NULL;
	bool bFrameScaledRT = true;

	switch ( dbg )
	{
	default:
	case EDITOR_DBG_OFF:
		break;
	case EDITOR_DBG_LIGHTING:
		pTex = GetDefRT_Lightaccum();
		if ( !pTex )
			pTex = GetDefRT_Scene();
		if ( !pTex )
			pTex = GetDefRT_SceneCopy();
		pMatRef = &m_matDebugLightaccum;
		pszMatName = "__def_debug_lightaccum";
		break;
	case EDITOR_DBG_DEPTH:
		pTex = GetDefRT_Depth();
		pMatRef = &m_matDebugDepth;
		pszMatName = "__def_debug_depth";
		break;
	case EDITOR_DBG_NORMALS:
		pTex = GetDefRT_Normals();
		pMatRef = &m_matDebugNormals;
		pszMatName = "__def_debug_normals";
		break;
	case EDITOR_DBG_ALBEDO:
		pTex = GetDefRT_Albedo();
		pMatRef = &m_matDebugAlbedo;
		pszMatName = "__def_debug_albedo";
		break;
	case EDITOR_DBG_VOLUMETRICS:
		pTex = GetDefRT_VolumetricsBuffer( 0 );
		pMatRef = &m_matDebugVolum;
		pszMatName = "__def_debug_volum";
		bFrameScaledRT = false;
		break;
	}

	if ( pTex && pMatRef && pszMatName )
	{
		if ( !( *pMatRef ) )
		{
			KeyValues *pVMT = new KeyValues( "DebugTextureView" );
			pVMT->SetString( "$basetexture", pTex->GetName() );
			pVMT->SetInt( "$showalpha", 0 );
			pMatRef->Init( materials->CreateMaterial( pszMatName, pVMT ) );
		}

		if ( *pMatRef )
		{
			CMatRenderContextPtr pRenderContext( materials );
			int vpX = 0, vpY = 0, vpW = 0, vpH = 0;
			pRenderContext->GetViewport( vpX, vpY, vpW, vpH );
			if ( vpW <= 0 || vpH <= 0 )
				engine->GetScreenSize( vpW, vpH );

			const int texW = Max( pTex->GetActualWidth(), 1 );
			const int texH = Max( pTex->GetActualHeight(), 1 );
			int srcW = texW;
			int srcH = texH;
			if ( bFrameScaledRT && DeferredRenderScale_IsActive() )
			{
				int frameW = 0, frameH = 0;
				DeferredRenderScale_GetFrameSize( frameW, frameH );
				if ( frameW > 0 && frameH > 0 && frameW <= texW && frameH <= texH )
				{
					srcW = frameW;
					srcH = frameH;
				}
			}

			pRenderContext->DrawScreenSpaceRectangle( *pMatRef,
				0, 0, vpW, vpH,
				0.0f, 0.0f, (float)srcW - 1.0f, (float)srcH - 1.0f,
				texW, texH );
		}
	}
#endif
	}

	EnsureEditorBaseMaterials( m_matSprite_Light, m_matSelect, m_matHelper );
	RenderSprites();
	RenderLightVisualizers();
	RenderSelection();
	RenderHelpers();
}

// Batched, frustum-culled sprite icon rendering (1 dynamic draw call per 1024 lights instead of N DrawHalo calls).
void CLightingEditor::RenderSprites()
{
	if ( m_hEditorLights.Count() == 0 || !m_matSprite_Light )
		return;

	const Vector viewOrg = CurrentViewOrigin();
	const Vector viewFwd = CurrentViewForward();
	const Vector viewRight = CurrentViewRight();
	const Vector viewUp = CurrentViewUp();

	m_hSortedSpriteCache.RemoveAll();
	m_hSortedSpriteCache.EnsureCapacity( m_hEditorLights.Count() );

	const float kMaxSpriteDistSqr = 16384.0f * 16384.0f;

	FOR_EACH_VEC( m_hEditorLights, i )
	{
		def_light_t *pLight = m_hEditorLights[i];
		if ( !pLight )
			continue;

		const Vector toLight = pLight->pos - viewOrg;
		const float flAlong = DotProduct( toLight, viewFwd );
		if ( flAlong <= 1.0f )
			continue;

		const float flDistSqr = toLight.LengthSqr();
		const bool bSel = IsLightSelected( pLight );
		if ( !bSel && flDistSqr > kMaxSpriteDistSqr )
			continue;

		// Generous cone reject (~120 deg total) to cull behind-plane/far-offscreen sprites.
		if ( !bSel && flDistSqr > 256.0f * 256.0f && flAlong * flAlong < flDistSqr * 0.04f )
			continue;

		m_hSortedSpriteCache.AddToTail( pLight );
	}

	if ( m_hSortedSpriteCache.Count() == 0 )
		return;

	m_hSortedSpriteCache.Sort( DefLightSort );

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( m_matSprite_Light );

	const int nTotal = m_hSortedSpriteCache.Count();
	const int kMaxQuadsPerBatch = 1024;

	for ( int iBase = 0; iBase < nTotal; iBase += kMaxQuadsPerBatch )
	{
		const int nBatch = Min( kMaxQuadsPerBatch, nTotal - iBase );
		IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, m_matSprite_Light );
		CMeshBuilder mb;
		mb.Begin( pMesh, MATERIAL_QUADS, nBatch );

		for ( int k = 0; k < nBatch; ++k )
		{
			def_light_t *pLight = m_hSortedSpriteCache[ iBase + k ];
			const Vector &origin = pLight->pos;
			const bool bEnabled = ( pLight->iFlags & DEFLIGHT_ENABLED ) != 0;

			float flC3[3] = { 0.4f, 0.4f, 0.4f };
			if ( !bEnabled )
			{
				flC3[0] = 0.55f; flC3[1] = 0.18f; flC3[2] = 0.18f;
			}
			else
			{
				const float flPeak = Max( pLight->col_diffuse[0], Max( pLight->col_diffuse[1], pLight->col_diffuse[2] ) );
				if ( flPeak > 0.001f )
				{
					const float flScale = clamp( flPeak, 0.45f, 1.0f ) / flPeak;
					flC3[0] = clamp( pLight->col_diffuse[0] * flScale, 0.0f, 1.0f );
					flC3[1] = clamp( pLight->col_diffuse[1] * flScale, 0.0f, 1.0f );
					flC3[2] = clamp( pLight->col_diffuse[2] * flScale, 0.0f, 1.0f );
				}
			}

			const float flSize = pLight->IsSpot() ? ( LIGHT_BOX_SIZE * 1.1f ) : LIGHT_BOX_SIZE;
			const Vector rVec = viewRight * flSize;
			const Vector uVec = viewUp * flSize;

			Vector p0 = origin - rVec + uVec;
			Vector p1 = origin + rVec + uVec;
			Vector p2 = origin + rVec - uVec;
			Vector p3 = origin - rVec - uVec;

			mb.Position3fv( p0.Base() ); mb.Color3fv( flC3 ); mb.TexCoord2f( 0, 0.0f, 0.0f ); mb.AdvanceVertex();
			mb.Position3fv( p1.Base() ); mb.Color3fv( flC3 ); mb.TexCoord2f( 0, 1.0f, 0.0f ); mb.AdvanceVertex();
			mb.Position3fv( p2.Base() ); mb.Color3fv( flC3 ); mb.TexCoord2f( 0, 1.0f, 1.0f ); mb.AdvanceVertex();
			mb.Position3fv( p3.Base() ); mb.Color3fv( flC3 ); mb.TexCoord2f( 0, 0.0f, 1.0f ); mb.AdvanceVertex();
		}

		mb.End();
		pMesh->Draw();
	}
}

static void EmitLine( CMeshBuilder &mb, const Vector &a, const Vector &b, const Vector &col, float flAlpha = 1.0f )
{
	mb.Position3fv( a.Base() );
	mb.Color4f( col.x, col.y, col.z, flAlpha );
	mb.TexCoord2f( 0, 0.0f, 0.0f );
	mb.AdvanceVertex();

	mb.Position3fv( b.Base() );
	mb.Color4f( col.x, col.y, col.z, flAlpha );
	mb.TexCoord2f( 0, 0.0f, 0.0f );
	mb.AdvanceVertex();
}

void CLightingEditor::RenderLightVisualizers()
{
	if ( !m_bShowCones && !m_bShowRadii && !m_bShowAllCones )
		return;

	if ( m_hSelectedLights.Count() == 0 && !m_bShowAllCones )
		return;

	EnsureHelperNoZMaterial();
	IMaterial *pLineMat = m_matHelperNoZ ? (IMaterial*)m_matHelperNoZ : (IMaterial*)m_matHelper;
	if ( !pLineMat )
		return;

	CMatRenderContextPtr pRenderContext( materials );

	// 1) Depth-tested world-space radius / cone lines for selected lights (lets mappers see geometry intersections!).
	if ( m_matHelper && m_hSelectedLights.Count() > 0 )
	{
		pRenderContext->Bind( m_matHelper );
		FOR_EACH_VEC( m_hSelectedLights, i )
		{
			def_light_t *l = m_hSelectedLights[i];
			if ( !l )
				continue;

			const float flRad = clamp( l->flRadius, 1.0f, 8192.0f );
			const bool bEnabled = ( l->iFlags & DEFLIGHT_ENABLED ) != 0;

			if ( l->IsPoint() && m_bShowRadii )
			{
				const int kSegs = 36;
				const Vector colOuter = bEnabled ? Vector( 0.45f, 0.85f, 1.0f ) : Vector( 0.75f, 0.25f, 0.25f );

				IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, m_matHelper );
				CMeshBuilder mb;
				mb.Begin( pMesh, MATERIAL_LINES, kSegs * 3 );

				const float flStep = ( 2.0f * (float)M_PI ) / (float)kSegs;
				for ( int s = 0; s < kSegs; ++s )
				{
					const float a0 = s * flStep;
					const float a1 = ( s + 1 ) * flStep;
					const float c0 = cosf( a0 ) * flRad, s0 = sinf( a0 ) * flRad;
					const float c1 = cosf( a1 ) * flRad, s1 = sinf( a1 ) * flRad;

					// XY circle
					EmitLine( mb, l->pos + Vector( c0, s0, 0.0f ), l->pos + Vector( c1, s1, 0.0f ), colOuter, 1.0f );
					// XZ circle
					EmitLine( mb, l->pos + Vector( c0, 0.0f, s0 ), l->pos + Vector( c1, 0.0f, s1 ), colOuter * 0.8f, 1.0f );
					// YZ circle
					EmitLine( mb, l->pos + Vector( 0.0f, c0, s0 ), l->pos + Vector( 0.0f, c1, s1 ), colOuter * 0.8f, 1.0f );
				}

				mb.End();
				pMesh->Draw();
			}
			else if ( l->IsSpot() && m_bShowCones )
			{
				Vector fwd, right, up;
				AngleVectors( l->ang, &fwd, &right, &up );

				const float flCosOuter = clamp( l->flSpotCone_Outer, 0.05f, 0.9999f );
				const float flCosInner = clamp( l->flSpotCone_Inner, flCosOuter, 0.99999f );
				const float flHalfOuterRad = acosf( flCosOuter );
				const float flHalfInnerRad = acosf( flCosInner );

				const float flConeLen = clamp( flRad, 16.0f, 2048.0f );
				const float flOuterBaseR = flConeLen * tanf( Min( flHalfOuterRad, DEG2RAD( 86.0f ) ) );
				const float flInnerBaseR = flConeLen * tanf( Min( flHalfInnerRad, DEG2RAD( 85.0f ) ) );
				const float flMidLen = flConeLen * 0.5f;
				const float flMidOuterR = flOuterBaseR * 0.5f;

				const int kSegs = 28;
				const int kOuterRays = 8;
				const int kInnerRays = 4;
				const bool bHasVol = l->HasVolumetrics();
				const int nVolLines = bHasVol ? kSegs : 0;
				const int nTotalLines = kSegs * 3 + kOuterRays + kInnerRays + nVolLines;

				const Vector colOuter = bEnabled ? Vector( 0.25f, 0.92f, 1.0f ) : Vector( 0.85f, 0.25f, 0.25f );
				const Vector colInner = bEnabled ? Vector( 1.0f, 0.92f, 0.35f ) : Vector( 0.65f, 0.25f, 0.25f );
				const Vector colMid = colOuter * 0.55f;
				const Vector colVol( 0.35f, 1.0f, 0.72f );

				const Vector baseCenter = l->pos + fwd * flConeLen;
				const Vector midCenter = l->pos + fwd * flMidLen;
				const Vector volCenter = l->pos + fwd * ( flConeLen * 0.22f );
				const float flVolR = flOuterBaseR * 0.22f;

				IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, m_matHelper );
				CMeshBuilder mb;
				mb.Begin( pMesh, MATERIAL_LINES, nTotalLines );

				const float flStep = ( 2.0f * (float)M_PI ) / (float)kSegs;
				for ( int s = 0; s < kSegs; ++s )
				{
					const float a0 = s * flStep;
					const float a1 = ( s + 1 ) * flStep;
					const Vector dir0 = right * cosf( a0 ) + up * sinf( a0 );
					const Vector dir1 = right * cosf( a1 ) + up * sinf( a1 );

					EmitLine( mb, baseCenter + dir0 * flOuterBaseR, baseCenter + dir1 * flOuterBaseR, colOuter );
					EmitLine( mb, midCenter + dir0 * flMidOuterR, midCenter + dir1 * flMidOuterR, colMid );
					EmitLine( mb, baseCenter + dir0 * flInnerBaseR, baseCenter + dir1 * flInnerBaseR, colInner );
					if ( bHasVol )
						EmitLine( mb, volCenter + dir0 * flVolR, volCenter + dir1 * flVolR, colVol );
				}

				for ( int r = 0; r < kOuterRays; ++r )
				{
					const float a = r * ( 2.0f * (float)M_PI / (float)kOuterRays );
					const Vector dir = right * cosf( a ) + up * sinf( a );
					EmitLine( mb, l->pos, baseCenter + dir * flOuterBaseR, colOuter );
				}

				for ( int r = 0; r < kInnerRays; ++r )
				{
					const float a = r * ( 2.0f * (float)M_PI / (float)kInnerRays );
					const Vector dir = right * cosf( a ) + up * sinf( a );
					EmitLine( mb, l->pos, baseCenter + dir * flInnerBaseR, colInner );
				}

				mb.End();
				pMesh->Draw();
			}
		}
	}

	// 2) Always-visible forward aim arrow for selected spot lights (+ optional short cones for unselected spots).
	pRenderContext->Bind( pLineMat );
	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_t *l = m_hSelectedLights[i];
		if ( !l || !l->IsSpot() || !m_bShowCones )
			continue;

		Vector fwd, right, up;
		AngleVectors( l->ang, &fwd, &right, &up );

		const float flArrowLen = clamp( l->flRadius * 0.30f, 36.0f, 160.0f );
		const float flHeadLen = flArrowLen * 0.20f;
		const float flHeadW = flArrowLen * 0.08f;
		const Vector tip = l->pos + fwd * flArrowLen;
		const Vector headBase = tip - fwd * flHeadLen;
		const Vector colArrow( 1.0f, 0.95f, 0.3f );

		IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, pLineMat );
		CMeshBuilder mb;
		mb.Begin( pMesh, MATERIAL_LINES, 5 );
		EmitLine( mb, l->pos, tip, colArrow, 0.95f );
		EmitLine( mb, tip, headBase + right * flHeadW, colArrow, 0.95f );
		EmitLine( mb, tip, headBase - right * flHeadW, colArrow, 0.95f );
		EmitLine( mb, tip, headBase + up * flHeadW, colArrow, 0.95f );
		EmitLine( mb, tip, headBase - up * flHeadW, colArrow, 0.95f );
		mb.End();
		pMesh->Draw();
	}

	if ( m_bShowAllCones )
	{
		const Vector viewOrg = CurrentViewOrigin();
		const int kSmallSegs = 12;
		FOR_EACH_VEC( m_hEditorLights, i )
		{
			def_light_t *l = m_hEditorLights[i];
			if ( !l || !l->IsSpot() || IsLightSelected( l ) )
				continue;
			if ( ( l->pos - viewOrg ).LengthSqr() > 4096.0f * 4096.0f )
				continue;

			Vector fwd, right, up;
			AngleVectors( l->ang, &fwd, &right, &up );
			const float flCosOuter = clamp( l->flSpotCone_Outer, 0.1f, 0.9999f );
			const float flLen = 48.0f;
			const float flR = flLen * tanf( Min( acosf( flCosOuter ), DEG2RAD( 80.0f ) ) );
			const Vector baseCenter = l->pos + fwd * flLen;
			const Vector col( 0.4f, 0.78f, 0.95f );

			IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, pLineMat );
			CMeshBuilder mb;
			mb.Begin( pMesh, MATERIAL_LINES, kSmallSegs + 4 );
			const float flStep = ( 2.0f * (float)M_PI ) / (float)kSmallSegs;
			for ( int s = 0; s < kSmallSegs; ++s )
			{
				const Vector d0 = right * cosf( s * flStep ) + up * sinf( s * flStep );
				const Vector d1 = right * cosf( ( s + 1 ) * flStep ) + up * sinf( ( s + 1 ) * flStep );
				EmitLine( mb, baseCenter + d0 * flR, baseCenter + d1 * flR, col, 0.45f );
			}
			for ( int r = 0; r < 4; ++r )
			{
				const float a = r * ( (float)M_PI * 0.5f );
				EmitLine( mb, l->pos, baseCenter + ( right * cosf( a ) + up * sinf( a ) ) * flR, col, 0.45f );
			}
			mb.End();
			pMesh->Draw();
		}
	}
}

void CLightingEditor::RenderSelection()
{
	if ( m_hSelectedLights.Count() == 0 || !m_matSelect )
		return;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( m_matSelect );

	CUtlVector< def_light_t* > hSelectedLights;
	hSelectedLights.AddVectorToTail( m_hSelectedLights );
	hSelectedLights.Sort( DefLightSort );

	const int kMaxBoxesPerBatch = 256;
	for ( int iBase = 0; iBase < hSelectedLights.Count(); iBase += kMaxBoxesPerBatch )
	{
		const int nBatch = Min( kMaxBoxesPerBatch, hSelectedLights.Count() - iBase );
		IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, m_matSelect );

		CMeshBuilder meshBuilder;
		meshBuilder.Begin( pMesh, MATERIAL_QUADS, 6 * nBatch );

		for ( int i = 0; i < nBatch; ++i )
		{
			def_light_t *l = hSelectedLights[ iBase + i ];
			const Vector position = l->pos;
			const float flSize = LIGHT_BOX_SIZE;
			Vector color( 0.45f, 1.0f, 0.25f );

			Vector points[8] = {
				Vector( flSize, flSize, flSize ),
				Vector( -flSize, flSize, flSize ),
				Vector( flSize, -flSize, flSize ),
				Vector( flSize, flSize, -flSize ),
				Vector( -flSize, -flSize, flSize ),
				Vector( flSize, -flSize, -flSize ),
				Vector( -flSize, flSize, -flSize ),
				Vector( -flSize, -flSize, -flSize ),
			};

			for ( int p = 0; p < 8; p++ )
				points[p] += position;

			static const int iPlaneSetup[6][4] = {
				{7,5,3,6},
				{0,3,5,2},
				{1,4,7,6},
				{0,1,6,3},
				{2,5,7,4},
				{0,2,4,1},
			};

			static const Vector2D uvs[4] = {
				Vector2D( 0, 0 ),
				Vector2D( 1, 0 ),
				Vector2D( 1, 1 ),
				Vector2D( 0, 1 ),
			};

			if ( !( l->iFlags & DEFLIGHT_ENABLED ) )
				color.Init( 1.0f, 0.25f, 0.25f );
			else if ( !GetLightingManager()->IsLightRendered( l ) )
				color.Init( 1.0f, 0.85f, 0.25f );
			else if ( l->IsSpot() )
				color.Init( 0.25f, 0.95f, 1.0f );

			for ( int p = 0; p < 6; p++ )
			{
				for ( int v = 0; v < 4; v++ )
				{
					meshBuilder.Position3fv( points[iPlaneSetup[p][v]].Base() );
					meshBuilder.Color3fv( color.Base() );
					meshBuilder.TexCoord2fv( 0, uvs[v].Base() );
					meshBuilder.AdvanceVertex();
				}
			}
		}

		meshBuilder.End();
		pMesh->Draw();
	}
}

void CLightingEditor::RenderHelpers()
{
	if ( !IsAnythingSelected() )
		return;

	switch ( GetEditorInteractionMode() )
	{
	case EDITORINTERACTION_TRANSLATE:
		RenderTranslate();
		break;
	case EDITORINTERACTION_ROTATE:
		RenderRotate();
		break;
	default:
		break;
	}
}

void CLightingEditor::RenderTranslate()
{
	EnsureHelperNoZMaterial();
	IMaterial *pMat = m_matHelperNoZ ? (IMaterial*)m_matHelperNoZ : (IMaterial*)m_matHelper;
	if ( !pMat )
		return;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( pMat );

	const Vector center = GetSelectionCenter();
	const float flScale = GetGizmoScale( center );
	const bool bMultiSelected = ( GetNumSelected() > 1 );

	const int iSubDiv = 16;
	const float flOffset = bMultiSelected ? 0.0f : ( LIGHT_BOX_SIZE * flScale * 0.6f );
	const float flLengthBase = ( 22.0f + ( bMultiSelected ? 6.0f : 0.0f ) ) * flScale;
	const float flLengthTip = 9.0f * flScale;
	const float flRadiusBase = 1.25f * flScale;
	const float flRadiusTip = 3.8f * flScale;
	const float flAngleStep = 360.0f / (float)iSubDiv;

	static const Vector directions[3] = {
		Vector( 1, 0, 0 ),
		Vector( 0, 1, 0 ),
		Vector( 0, 0, 1 ),
	};

	static const Vector colors[3] = {
		Vector( HELPER_COLOR_MAX, HELPER_COLOR_MIN, HELPER_COLOR_MIN ),
		Vector( HELPER_COLOR_MIN, HELPER_COLOR_MAX, HELPER_COLOR_MIN ),
		Vector( HELPER_COLOR_MIN, HELPER_COLOR_MIN, HELPER_COLOR_MAX ),
	};

	static const int orient[3][2] = {
		{ 0, 1 },
		{ 2, 0 },
		{ 1, 2 },
	};

	const float flPlaneSize = 14.0f * flScale;

	for ( int iDir = 0; iDir < 3; iDir++ )
	{
		const Vector &fwd = directions[iDir];
		QAngle ang;
		VectorAngles( fwd, ang );

		IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, pMat );
		CMeshBuilder mB;
		mB.Begin( pMesh, MATERIAL_TRIANGLES, 5 * iSubDiv );

		Vector colHigh = colors[iDir];
		if ( GetCurrentSelectedAxis() == EDITORAXIS_FIRST + iDir )
			colHigh = SELECTED_AXIS_COLOR;
		const Vector colLow = colHigh * HELPER_COLOR_LOW;

		for ( int iStep = 0; iStep < iSubDiv; iStep++ )
		{
			QAngle angNext( ang );
			angNext.z += flAngleStep;

			Vector cUp, nUp;
			AngleVectors( ang, NULL, NULL, &cUp );
			AngleVectors( angNext, NULL, NULL, &nUp );

			Vector pos = center + fwd * flOffset;
			Vector tmp0 = pos + cUp * flRadiusBase;
			Vector tmp1 = pos + nUp * flRadiusBase;
			Vector tmp2 = tmp0 + fwd * flLengthBase;

			// disc end
			mB.Position3fv( pos.Base() );  mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colLow ), 0.95f );  mB.AdvanceVertex();
			mB.Position3fv( tmp0.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colLow ), 0.95f );  mB.AdvanceVertex();
			mB.Position3fv( tmp1.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colLow ), 0.95f );  mB.AdvanceVertex();

			// base cylinder
			mB.Position3fv( tmp1.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();
			mB.Position3fv( tmp0.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();
			mB.Position3fv( tmp2.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();

			mB.Position3fv( tmp1.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();
			mB.Position3fv( tmp2.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();
			tmp1 += fwd * flLengthBase;
			mB.Position3fv( tmp1.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();

			// disc mid
			pos += fwd * flLengthBase;
			tmp0 = pos + cUp * flRadiusTip;
			tmp1 = pos + nUp * flRadiusTip;
			mB.Position3fv( pos.Base() );  mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colLow ), 0.95f );  mB.AdvanceVertex();
			mB.Position3fv( tmp0.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colLow ), 0.95f );  mB.AdvanceVertex();
			mB.Position3fv( tmp1.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colLow ), 0.95f );  mB.AdvanceVertex();

			// tip cone
			mB.Position3fv( tmp1.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();
			mB.Position3fv( tmp0.Base() ); mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();
			pos += fwd * flLengthTip;
			mB.Position3fv( pos.Base() );  mB.TexCoord2f( 0, 0, 0 ); mB.Color4f( XYZ( colHigh ), 0.95f ); mB.AdvanceVertex();

			ang = angNext;
		}

		mB.End();
		pMesh->Draw();

		// Always draw subtle translucent plane drag square (bright yellow when hovered).
		const bool bHovered = ( GetCurrentSelectedAxis() == EDITORAXIS_FIRST_PLANE + iDir );
		const int axis_0 = orient[iDir][0];
		const int axis_1 = orient[iDir][1];

		Vector points[4] = { center, center, center, center };
		points[1][axis_0] += flPlaneSize;
		points[2][axis_0] += flPlaneSize;
		points[2][axis_1] += flPlaneSize;
		points[3][axis_1] += flPlaneSize;

		const Vector colPlane = bHovered ? SELECTED_AXIS_COLOR : ( ( colors[axis_0] + colors[axis_1] ) * 0.55f );
		const float flAlpha = bHovered ? 0.60f : 0.22f;

		IMesh *pPlaneMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, pMat );
		mB.Begin( pPlaneMesh, MATERIAL_QUADS, 2 );
		for ( int i = 3; i >= 0; i-- )
		{
			mB.Position3fv( points[i].Base() );
			mB.Color4f( XYZ( colPlane ), flAlpha );
			mB.TexCoord2f( 0, 0, 0 );
			mB.AdvanceVertex();
		}
		for ( int i = 0; i < 4; i++ )
		{
			mB.Position3fv( points[i].Base() );
			mB.Color4f( XYZ( colPlane ), flAlpha * 0.7f );
			mB.TexCoord2f( 0, 0, 0 );
			mB.AdvanceVertex();
		}
		mB.End();
		pPlaneMesh->Draw();
	}
}

void CLightingEditor::RenderRotate()
{
	EnsureHelperNoZMaterial();
	IMaterial *pMat = m_matHelperNoZ ? (IMaterial*)m_matHelperNoZ : (IMaterial*)m_matHelper;
	if ( !pMat )
		return;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( pMat );

	const Vector center = GetSelectionCenter();
	const QAngle orientation = GetSelectionOrientation();
	const float flScale = GetGizmoScale( center );

	const int iSubDiv = 48;
	const float flRadius = 30.0f * flScale;
	const float flThickness = 2.0f * flScale;
	const float flRotationStep = 360.0f / (float)iSubDiv;

	static const Vector colors[3] = {
		Vector( HELPER_COLOR_MAX, HELPER_COLOR_MIN, HELPER_COLOR_MIN ), // Pitch (local right)
		Vector( HELPER_COLOR_MIN, HELPER_COLOR_MAX, HELPER_COLOR_MIN ), // Yaw   (local up)
		Vector( HELPER_COLOR_MIN, HELPER_COLOR_MIN, HELPER_COLOR_MAX ), // Roll  (local fwd)
	};

	Vector basis[3];
	AngleVectors( orientation, &basis[0], &basis[1], &basis[2] );

	static const int iLookup[3][2] = {
		{ 1, 2 },
		{ 2, 1 },
		{ 0, 2 },
	};

	for ( int iDir = 0; iDir < 3; iDir++ )
	{
		Vector colHigh = colors[iDir];
		if ( iDir == GetCurrentSelectedAxis() - EDITORAXIS_FIRST )
			colHigh = SELECTED_AXIS_COLOR;
		const Vector colLow = colHigh * HELPER_COLOR_LOW;

		IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, pMat );
		CMeshBuilder mB;
		mB.Begin( pMesh, MATERIAL_QUADS, 2 * iSubDiv );

		QAngle angCur, angNext;
		VectorAngles( basis[iLookup[iDir][0]], basis[iLookup[iDir][1]], angCur );
		angNext = angCur;

		const float flCurrentRadius = flRadius - iDir * 0.275f * flScale;

		for ( int iStep = 0; iStep < iSubDiv; iStep++ )
		{
			angNext.z += flRotationStep;

			Vector cUp, nUp, cFwd;
			AngleVectors( angCur, &cFwd, NULL, &cUp );
			AngleVectors( angNext, NULL, NULL, &nUp );

			Vector tmp[4];
			tmp[0] = center + cUp * flCurrentRadius + cFwd * flThickness;
			tmp[1] = center + nUp * flCurrentRadius + cFwd * flThickness;
			tmp[2] = tmp[1] - cFwd * flThickness * 2.0f;
			tmp[3] = tmp[0] - cFwd * flThickness * 2.0f;

			for ( int iPoint = 0; iPoint < 4; iPoint++ )
			{
				mB.Position3fv( tmp[iPoint].Base() );
				mB.Color4f( XYZ( colHigh ), 0.90f );
				mB.TexCoord2f( 0, 0, 0 );
				mB.AdvanceVertex();
			}
			for ( int iPoint = 3; iPoint >= 0; iPoint-- )
			{
				mB.Position3fv( tmp[iPoint].Base() );
				mB.Color4f( XYZ( colLow ), 0.90f );
				mB.TexCoord2f( 0, 0, 0 );
				mB.AdvanceVertex();
			}

			angCur = angNext;
		}

		mB.End();
		pMesh->Draw();
	}
}

Vector CLightingEditor::GetViewOrigin()
{
	const CViewSetup *setup = view->GetViewSetup();
	return setup ? setup->origin : m_vecEditorView_Origin;
}

QAngle CLightingEditor::GetViewAngles()
{
	const CViewSetup *setup = view->GetViewSetup();
	return setup ? setup->angles : m_angEditorView_Angles;
}

void CLightingEditor::UpdateCurrentSelectedAxis( int x, int y )
{
	if ( !IsAnythingSelected() ||
		( GetEditorInteractionMode() != EDITORINTERACTION_TRANSLATE &&
		GetEditorInteractionMode() != EDITORINTERACTION_ROTATE ) )
	{
		SetCurrentSelectedAxis( EDITORAXIS_NONE );
		return;
	}

	const Vector picker = GetPickingRay( x, y );
	const Vector origin = GetViewOrigin();
	const Vector center = GetSelectionCenter();
	const QAngle orientation = GetSelectionOrientation();
	const float flScale = GetGizmoScale( center );

	Ray_t pickerRay;
	pickerRay.Init( origin, origin + picker * MAX_TRACE_LENGTH );

	EDITOR_SELECTEDAXIS idealAxis = EDITORAXIS_SCREEN;

	switch ( GetEditorInteractionMode() )
	{
	case EDITORINTERACTION_TRANSLATE:
		{
			const bool bMultiSelected = ( GetNumSelected() > 1 );
			const float flOffset = bMultiSelected ? 0.0f : ( LIGHT_BOX_SIZE * flScale * 0.6f );
			const float flBoxLength = flOffset + ( 31.0f + ( bMultiSelected ? 6.0f : 0.0f ) ) * flScale;
			const float flBoxThick = 4.5f * flScale;

			const Vector boxes[3][2] = {
				{ Vector( flOffset, -flBoxThick, -flBoxThick ), Vector( flBoxLength, flBoxThick, flBoxThick ) },
				{ Vector( -flBoxThick, flOffset, -flBoxThick ), Vector( flBoxThick, flBoxLength, flBoxThick ) },
				{ Vector( -flBoxThick, -flBoxThick, flOffset ), Vector( flBoxThick, flBoxThick, flBoxLength ) },
			};

			float flLastFrac = 2.0f;

			for ( int i = 0; i < 3; i++ )
			{
				CBaseTrace trace;
				if ( IntersectRayWithBox( pickerRay,
					center + boxes[i][0], center + boxes[i][1],
					0.5f * flScale, &trace ) )
				{
					if ( trace.fraction >= flLastFrac )
						continue;
					flLastFrac = trace.fraction;
					idealAxis = (EDITOR_SELECTEDAXIS)( EDITORAXIS_FIRST + i );
				}
			}

			if ( idealAxis == EDITORAXIS_SCREEN )
			{
				const float flPlaneSize = 14.0f * flScale;
				const float flPad = 1.5f * flScale;

				const Vector planes[3][2] = {
					{ Vector( 0, 0, -flPad ), Vector( flPlaneSize, flPlaneSize, flPad ) },
					{ Vector( 0, -flPad, 0 ), Vector( flPlaneSize, flPad, flPlaneSize ) },
					{ Vector( -flPad, 0, 0 ), Vector( flPad, flPlaneSize, flPlaneSize ) },
				};

				for ( int i = 0; i < 3; i++ )
				{
					CBaseTrace trace;
					if ( IntersectRayWithBox( pickerRay,
						center + planes[i][0], center + planes[i][1],
						0.5f * flScale, &trace ) )
					{
						if ( trace.fraction >= flLastFrac )
							continue;
						flLastFrac = trace.fraction;
						idealAxis = (EDITOR_SELECTEDAXIS)( EDITORAXIS_FIRST_PLANE + i );
					}
				}
			}
		}
		break;

	case EDITORINTERACTION_ROTATE:
		{
			// Fast analytic ray-plane + annulus radius test (3 tests total instead of 96 ray-ray segments).
			const float flRadius = 30.0f * flScale;
			const float flRingTol = 4.5f * flScale;
			float flBestT = FLT_MAX;

			Vector fwd, right, up;
			AngleVectors( orientation, &fwd, &right, &up );
			const Vector ringNormals[3] = { right, up, fwd };

			for ( int iDir = 0; iDir < 3; ++iDir )
			{
				const Vector &n = ringNormals[iDir];
				const float denom = DotProduct( picker, n );
				const float flCurRad = flRadius - iDir * 0.275f * flScale;

				if ( fabsf( denom ) > 0.04f )
				{
					const float t = DotProduct( center - origin, n ) / denom;
					if ( t > 0.0f && t < flBestT )
					{
						const Vector hit = origin + picker * t;
						const float flDistFromCenter = ( hit - center ).Length();
						if ( fabsf( flDistFromCenter - flCurRad ) <= flRingTol )
						{
							flBestT = t;
							idealAxis = (EDITOR_SELECTEDAXIS)( EDITORAXIS_FIRST + iDir );
						}
					}
				}
				else
				{
					// Near edge-on viewing: test closest point on ray to ring plane chord.
					const float t = DotProduct( center - origin, picker );
					if ( t > 0.0f && t < flBestT )
					{
						const Vector closest = origin + picker * t;
						const Vector delta = closest - center;
						const float flPlaneOff = fabsf( DotProduct( delta, n ) );
						const float flInPlane = ( delta - n * DotProduct( delta, n ) ).Length();
						if ( flPlaneOff <= flRingTol && flInPlane <= flCurRad + flRingTol )
						{
							flBestT = t;
							idealAxis = (EDITOR_SELECTEDAXIS)( EDITORAXIS_FIRST + iDir );
						}
					}
				}
			}
		}
		break;

	default:
		break;
	}

	SetCurrentSelectedAxis( idealAxis );
}

void CLightingEditor::SetEditorActive( bool bActive, bool bView, bool bLights )
{
	if ( bActive && !IsLightingEditorAllowed() )
		return;

	if ( bView )
		m_bActive = bActive;

	if ( bLights )
	{
		if ( GetLightingManager() == NULL )
			return;

		if ( bActive && m_hEditorLights.Count() == 0 )
			ImportWorldLightsToEditor();

		if ( bActive )
		{
			FOR_EACH_VEC( m_hEditorLights, i )
			{
				def_light_editor_t *pEditor = static_cast<def_light_editor_t*>( m_hEditorLights[i] );
				if ( pEditor && pEditor->pWorldLight )
					GetLightingManager()->RemoveLight( pEditor->pWorldLight );
			}
		}
		else if ( m_bLightsActive )
		{
			SyncEditorLightsToWorld();
		}

		m_bLightsActive = bActive;
		GetLightingManager()->SetRenderWorldLights( !bActive );
		ApplyEditorLightsToWorld( bActive );
	}
}

void CLightingEditor::CopyEditorLightToWorldLight( const def_light_editor_t *pEditor, def_light_t *pW )
{
	if ( !pEditor || !pW )
		return;

	const uint8 iOldType = pW->iLighttype;

	pW->pos = pEditor->pos;
	pW->ang = pEditor->ang;
	pW->flRadius = pEditor->flRadius;
	pW->flFalloffPower = pEditor->flFalloffPower;
	pW->col_diffuse = pEditor->col_diffuse;
	pW->col_ambient = pEditor->col_ambient;
	pW->iLighttype = pEditor->iLighttype;
	pW->flSpotCone_Inner = pEditor->flSpotCone_Inner;
	pW->flSpotCone_Outer = pEditor->flSpotCone_Outer;
	pW->iVisible_Dist = pEditor->iVisible_Dist;
	pW->iVisible_Range = pEditor->iVisible_Range;
	pW->iShadow_Dist = pEditor->iShadow_Dist;
	pW->iShadow_Range = pEditor->iShadow_Range;
	if ( !pEditor->bHasValidCookie || !pEditor->HasCookie() )
	{
		pW->ClearCookie();
		pW->iCookieIndex = 0;
	}
	else
	{
		pW->iCookieIndex = pEditor->iCookieIndex;
	}
	pW->iStyleSeed = pEditor->iStyleSeed;
	pW->flStyle_Amount = pEditor->flStyle_Amount;
	pW->flStyle_Smooth = pEditor->flStyle_Smooth;
	pW->flStyle_Random = pEditor->flStyle_Random;
	pW->flStyle_Speed = pEditor->flStyle_Speed;
#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
	pW->flVolumeLOD0Dist = pEditor->flVolumeLOD0Dist;
	pW->flVolumeLOD1Dist = pEditor->flVolumeLOD1Dist;
	pW->flVolumeLOD2Dist = pEditor->flVolumeLOD2Dist;
	pW->flVolumeLOD3Dist = pEditor->flVolumeLOD3Dist;
#endif
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	pW->iVolumeSamples = pEditor->iVolumeSamples;
#endif

	pW->iFlags = ( pEditor->iFlags & kLightConfigFlagMask );
	if ( !pEditor->bHasValidCookie )
		pW->iFlags &= ~DEFLIGHT_COOKIE_ENABLED;

	if ( iOldType != pW->iLighttype )
	{
		pW->ClearReachBounds();
		DeferredShadowCache_OnLightRemoved( pW );
	}

	pW->MakeDirtyAll();
}

void CLightingEditor::SyncSingleEditorLightToWorld( def_light_editor_t *pEditor )
{
	if ( !pEditor || !pEditor->pWorldLight )
		return;
	CopyEditorLightToWorldLight( pEditor, pEditor->pWorldLight );
}

void CLightingEditor::SyncEditorLightsToWorld()
{
	if ( GetLightingManager() == NULL )
		return;

	FOR_EACH_VEC( m_hEditorLights, i )
	{
		def_light_editor_t *pEditor = static_cast<def_light_editor_t*>( m_hEditorLights[i] );
		if ( !pEditor )
			continue;

		// Detach from entity-owned source lights so CDeferredLight updates won't overwrite edits.
		if ( pEditor->pSourceLight && !pEditor->bSourceWasWorldLight )
		{
			pEditor->pSourceLight->bEditorLocked = true;
			GetLightingManager()->RemoveLight( pEditor->pSourceLight );

			if ( pEditor->pWorldLight == pEditor->pSourceLight )
			{
				pEditor->pWorldLight = NULL;
				pEditor->bOwnsWorldLight = false;
			}
		}

		// Allocate a tracked backing world light if editor-only.
		if ( !pEditor->pWorldLight )
		{
			def_light_t *pNewWorld = new def_light_t();
			pEditor->pWorldLight = pNewWorld;
			pEditor->bOwnsWorldLight = true;
			m_hOwnedWorldLights.AddToTail( pNewWorld );
		}

		def_light_t *pW = pEditor->pWorldLight;
		CopyEditorLightToWorldLight( pEditor, pW );

		pW->bWorldLight = true;
		pW->bEditorLocked = true;
		pW->MakeDirtyAll();

		GetLightingManager()->RemoveLight( pW );
		GetLightingManager()->AddLight( pW );
	}
}

void CLightingEditor::ImportWorldLightsToEditor()
{
	if ( GetLightingManager() == NULL )
		return;

	CUtlVector< def_light_t* > worldLights;
	GetLightingManager()->GetAllDeferredLights( worldLights );

	FOR_EACH_VEC( worldLights, i )
	{
		def_light_t *pSrc = worldLights[i];
		if ( pSrc == NULL )
			continue;

		// Skip transient/synthetic lights that are not user-placed map lights (including firelights - fixes UAF!).
		if ( GetLightingManager()->IsTempLight( pSrc ) )
			continue;
		if ( DeferredBounce_IsBounceLight( pSrc ) )
			continue;
		if ( DeferredDLights_IsMirrored( pSrc ) )
			continue;
		if ( DeferredWeaponLights_IsWeaponLight( pSrc ) )
			continue;
		if ( DeferredFireLights_IsFireLight( pSrc ) )
			continue;
		if ( pSrc->iShadowExcludeEntIndex >= 0 )
			continue;
		if ( m_hOwnedWorldLights.HasElement( pSrc ) )
			continue;

		KeyValues *pKV = pSrc->AllocateAsKeyValues();
		if ( pKV == NULL )
			continue;

		def_light_editor_t *pDst = new def_light_editor_t();
		pDst->ApplyKeyValueProperties( pKV );
		// Preserve the source light's actual DEFLIGHT_ENABLED state instead of forcing disabled lights ON.
		pDst->iFlags = ( pSrc->iFlags & kLightConfigFlagMask );
		pDst->bWorldLight = false;
		pDst->iEditorId = -1;
		pDst->pWorldLight = pSrc;
		pDst->pSourceLight = pSrc;
		pDst->bSourceWasWorldLight = pSrc->bWorldLight;
		pDst->bOwnsWorldLight = false;
		pDst->bHasValidCookie = pSrc->HasCookie() && ( pSrc->IsCookieReady() ||
			( g_pStringTable_LightCookies != NULL &&
			  pSrc->iCookieIndex < g_pStringTable_LightCookies->GetNumStrings() &&
			  g_pStringTable_LightCookies->GetString( pSrc->iCookieIndex ) != NULL &&
			  g_pStringTable_LightCookies->GetString( pSrc->iCookieIndex )[0] != '\0' ) );
		if ( !pDst->bHasValidCookie )
		{
			pDst->ClearCookie();
			pDst->iCookieIndex = 0;
		}
		pDst->vecOriginalPos = pSrc->pos;
		pDst->bHasOriginalPos = true;
		pDst->MakeDirtyAll();
		pSrc->bEditorLocked = true;
		AddEditorLight( pDst );

		pKV->deleteThis();
	}
}

bool CLightingEditor::IsEditorActive()
{
	return m_bActive;
}

bool CLightingEditor::IsEditorLightingActive()
{
	return m_bLightsActive;
}

void CLightingEditor::SetEditorInteractionMode( EDITORINTERACTION_MODE mode )
{
	if ( mode < EDITORINTERACTION_SELECT || mode >= EDITORINTERACTION_COUNT )
		mode = EDITORINTERACTION_SELECT;
	DevMsg( 1, "SetEditorInteractionMode: %d\n", mode );
	m_iInteractionMode = mode;
}

CLightingEditor::EDITORINTERACTION_MODE CLightingEditor::GetEditorInteractionMode()
{
	return m_iInteractionMode;
}

void CLightingEditor::FlushEditorLights( bool bForShutdown )
{
	CLightingManager *pMgr = GetLightingManager();
	if ( pMgr == NULL )
	{
		m_hSelectedLights.Purge();
		m_hEditorLights.PurgeAndDeleteElements();
		return;
	}

	FOR_EACH_VEC( m_hEditorLights, i )
	{
		def_light_editor_t *pEditor = static_cast<def_light_editor_t*>( m_hEditorLights[i] );
		if ( !pEditor )
			continue;

		pMgr->RemoveLight( pEditor );
		DeferredShadowCache_OnLightRemoved( pEditor );

		if ( pEditor->pWorldLight )
		{
			if ( pEditor->bOwnsWorldLight )
			{
				DestroyOwnedWorldLight( pEditor->pWorldLight );
				pEditor->pWorldLight = NULL;
				pEditor->bOwnsWorldLight = false;
			}
			else if ( !bForShutdown && !m_bLightsActive )
			{
				// Restore non-owned entity/world light without ever double-adding.
				pEditor->pWorldLight->MakeDirtyAll();
				pMgr->RemoveLight( pEditor->pWorldLight );
				pMgr->AddLight( pEditor->pWorldLight );
			}
		}
	}

	m_hSelectedLights.Purge();
	m_hEditorLights.PurgeAndDeleteElements();
}

void CLightingEditor::ApplyEditorLightsToWorld( bool bVisible )
{
	CLightingManager *pMgr = GetLightingManager();
	if ( !pMgr )
		return;

	FOR_EACH_VEC_FAST( def_light_t*, m_hEditorLights, l )
	{
		pMgr->RemoveLight( l );
		if ( bVisible )
			pMgr->AddLight( l );
	}
	FOR_EACH_VEC_FAST_END
}

// Preserved public helper: NEVER replaces empty "" values with "_".
KeyValues *CLightingEditor::VmfToKeyValues( const char *pszVmf )
{
	CUtlBuffer raw;
	if ( !ReadWholeFileBinary( pszVmf, raw ) )
		return NULL;

	CUtlBuffer wrapped;
	wrapped.SetBufferType( true, true );
	wrapped.PutString( "\"VMFfile\"\r\n{\r\n" );
	if ( raw.TellPut() > 0 )
		wrapped.Put( raw.Base(), raw.TellPut() );
	wrapped.PutString( "\r\n}\r\n" );
	wrapped.PutChar( '\0' );
	wrapped.SeekGet( CUtlBuffer::SEEK_HEAD, 0 );

	KeyValues *pKV = new KeyValues( "" );
	if ( !pKV->LoadFromBuffer( pszVmf, wrapped ) )
	{
		pKV->deleteThis();
		return NULL;
	}
	return pKV;
}

// Preserved public helper: writes clean VMF text with NO trailing NUL byte.
void CLightingEditor::KeyValuesToVmf( KeyValues *pKV, CUtlBuffer &vmf )
{
	vmf.Purge();
	vmf.SetBufferType( false, false );
	if ( !pKV )
		return;

	auto VmfWriteIndent = []( CUtlBuffer &buf, int nIndent )
	{
		for ( int i = 0; i < nIndent; ++i )
			buf.PutChar( '\t' );
	};

	std::function< void( KeyValues*, int ) > VmfWriteBlock = [&]( KeyValues *pBlock, int nIndent )
	{
		if ( !pBlock )
			return;

		VmfWriteIndent( vmf, nIndent );
		const char *pszName = pBlock->GetName();
		vmf.Put( pszName, Q_strlen( pszName ) );
		vmf.Put( "\r\n", 2 );

		VmfWriteIndent( vmf, nIndent );
		vmf.Put( "{\r\n", 3 );

		for ( KeyValues *pValue = pBlock->GetFirstValue(); pValue; pValue = pValue->GetNextValue() )
		{
			VmfWriteIndent( vmf, nIndent + 1 );
			AppendEscapedVmfString( vmf, pValue->GetName() );
			vmf.PutChar( ' ' );
			AppendEscapedVmfString( vmf, pValue->GetString() );
			vmf.Put( "\r\n", 2 );
		}

		for ( KeyValues *pSub = pBlock->GetFirstTrueSubKey(); pSub; pSub = pSub->GetNextTrueSubKey() )
			VmfWriteBlock( pSub, nIndent + 1 );

		VmfWriteIndent( vmf, nIndent );
		vmf.Put( "}\r\n", 3 );
	};

	for ( KeyValues *pKey = pKV->GetFirstTrueSubKey(); pKey; pKey = pKey->GetNextTrueSubKey() )
		VmfWriteBlock( pKey, 0 );
}

void CLightingEditor::ClearLastSavedSnapshot()
{
	FOR_EACH_VEC( m_hLastSavedLights, i )
	{
		if ( m_hLastSavedLights[i] )
			m_hLastSavedLights[i]->deleteThis();
	}
	m_hLastSavedLights.Purge();
}

void CLightingEditor::CaptureLastSavedSnapshot()
{
	ClearLastSavedSnapshot();
	GetKVFromAll( m_hLastSavedLights );
}

void CLightingEditor::AssignEditorIdsFromVmfText( const char *pText, int nLen )
{
	CUtlVector< VmfEntitySpan_t > entities;
	ScanTopLevelVmfEntities( pText, nLen, entities );

	FOR_EACH_VEC( entities, e )
	{
		KeyValues *pKey = ParseEntityDepth1Keys( pText, entities[e] );
		if ( !IsDeferredLightClassname( pKey->GetString( "classname" ) ) )
		{
			pKey->deleteThis();
			continue;
		}

		const int iVmfId = pKey->GetInt( "id", -1 );
		const char *pszOrigin = pKey->GetString( "origin", "" );
		Vector vmfPos;
		const bool bValidPos = ( iVmfId >= 0 && pszOrigin[0] != '\0' && sscanf( pszOrigin, "%f %f %f", &vmfPos.x, &vmfPos.y, &vmfPos.z ) == 3 );
		pKey->deleteThis();
		if ( !bValidPos )
			continue;

		bool bAlreadyAssigned = false;
		FOR_EACH_VEC( m_hEditorLights, j )
		{
			def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hEditorLights[j] );
			if ( pE && pE->iEditorId == iVmfId )
			{
				bAlreadyAssigned = true;
				break;
			}
		}
		if ( bAlreadyAssigned )
			continue;

		float flBestDist = FLT_MAX;
		int iBest = -1;
		FOR_EACH_VEC( m_hEditorLights, i )
		{
			def_light_editor_t *pEditor = static_cast<def_light_editor_t*>( m_hEditorLights[i] );
			if ( !pEditor || pEditor->iEditorId != -1 )
				continue;

			// Use immutable original import position so lights moved before first save still match their VMF id!
			const Vector &srcPos = pEditor->bHasOriginalPos ? pEditor->vecOriginalPos : pEditor->pos;
			const float flDist = ( srcPos - vmfPos ).LengthSqr();
			if ( flDist < flBestDist )
			{
				flBestDist = flDist;
				iBest = i;
			}
		}

		if ( iBest >= 0 && flBestDist < 1.0f )
		{
			static_cast<def_light_editor_t*>( m_hEditorLights[iBest] )->iEditorId = iVmfId;
		}
	}
}

bool CLightingEditor::LoadLightsFromVmfText( const char *pText, int nLen )
{
	CUtlVector< VmfEntitySpan_t > entities;
	ScanTopLevelVmfEntities( pText, nLen, entities );

	CUtlVector< KeyValues* > hDeferredLightKVs;
	FOR_EACH_VEC( entities, e )
	{
		KeyValues *pKey = ParseEntityDepth1Keys( pText, entities[e] );
		if ( IsDeferredLightClassname( pKey->GetString( "classname" ) ) && pKey->GetInt( "id", -1 ) >= 0 )
		{
			hDeferredLightKVs.AddToTail( pKey );
		}
		else
		{
			pKey->deleteThis();
		}
	}

	if ( hDeferredLightKVs.Count() == 0 )
	{
		// Classic map or VMF with no deferred lights yet: keep existing live lights intact.
		if ( m_hEditorLights.Count() == 0 && GetLightingManager() != NULL )
		{
			ImportWorldLightsToEditor();
			if ( m_bLightsActive )
			{
				FOR_EACH_VEC( m_hEditorLights, i )
				{
					def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hEditorLights[i] );
					if ( pE && pE->pWorldLight )
						GetLightingManager()->RemoveLight( pE->pWorldLight );
				}
				ApplyEditorLightsToWorld( true );
			}
		}
		return true;
	}

	// Flush previous editor lights cleanly (freeing any owned world lights).
	FlushEditorLights( false );

	if ( m_pKVGlobalLight )
	{
		m_pKVGlobalLight->deleteThis();
		m_pKVGlobalLight = NULL;
	}
	m_bGlobalLightEdited = false;

	FOR_EACH_VEC( hDeferredLightKVs, i )
	{
		KeyValues *pKey = hDeferredLightKVs[i];
		const char *pszClass = pKey->GetString( "classname" );

		def_light_editor_t *pLight = new def_light_editor_t();
		pLight->ApplyKeyValueProperties( pKey );
		if ( !SyncCookieValidityFromKV( pLight, pKey ) )
			pLight->iFlags &= ~DEFLIGHT_COOKIE_ENABLED;
		if ( !Q_stricmp( pszClass, "light_deferred_spot" ) && pKey->FindKey( "light_type" ) == NULL )
			pLight->iLighttype = DEFLIGHTTYPE_SPOT;
		if ( pKey->FindKey( "spawnflags" ) == NULL )
			pLight->iFlags |= DEFLIGHT_ENABLED;
		if ( pLight->IsSpot() )
			EnsureValidSpotCones( pLight );
		if ( pLight->HasVolumetrics() && !( pLight->iFlags & DEFLIGHT_SHADOW_ENABLED ) )
			pLight->iFlags &= ~DEFLIGHT_VOLUMETRICS_ENABLED;
		pLight->iEditorId = pKey->GetInt( "id", -1 );
		pLight->vecOriginalPos = pLight->pos;
		pLight->bHasOriginalPos = true;
		pLight->MakeDirtyAll();

		AddEditorLight( pLight );
		pKey->deleteThis();
	}
	hDeferredLightKVs.Purge();

	if ( m_bLightsActive && GetLightingManager() != NULL )
	{
		ApplyEditorLightsToWorld( m_hEditorLights.Count() > 0 );
	}

	return true;
}

bool CLightingEditor::PatchVmfTextAndWrite( const char *pszDestPath, const char *pSourceText, int nSourceLen )
{
	const char *pszEOL = "\r\n";
	DetectLineEnding( pSourceText, nSourceLen, pszEOL );

	AssignEditorIdsFromVmfText( pSourceText, nSourceLen );

	CUtlVector< VmfEntitySpan_t > entities;
	ScanTopLevelVmfEntities( pSourceText, nSourceLen, entities );

	int nextId = FindMaxVmfIdAcrossFile( pSourceText, nSourceLen );

	CUtlVector< KeyValues* > listKeyValues;
	GetKVFromAll( listKeyValues );

	// Add classname & autoshadow keys for clean Hammer & runtime parity.
	FOR_EACH_VEC( listKeyValues, k )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hEditorLights[k] );
		KeyValues *pKV = listKeyValues[k];
		pKV->SetString( "classname", pE->IsSpot() ? "light_deferred_spot" : "light_deferred" );
		if ( !( pE->iFlags & DEFLIGHT_SHADOW_ENABLED ) )
			pKV->SetString( "autoshadow", "0" );
		else
			pKV->SetString( "autoshadow", "1" );
	}

	CUtlBuffer outBuf;
	outBuf.SetBufferType( false, false );
	outBuf.EnsureCapacity( nSourceLen + m_hEditorLights.Count() * 512 );

	int iCursor = 0;
	int nUpdated = 0;
	int nRemoved = 0;
	bool bMatchedGlobal = false;

	FOR_EACH_VEC( entities, e )
	{
		const VmfEntitySpan_t &span = entities[e];
		KeyValues *pExisting = ParseEntityDepth1Keys( pSourceText, span );
		const char *pszClass = pExisting->GetString( "classname" );

		if ( IsDeferredLightClassname( pszClass ) )
		{
			const int iTargetID = pExisting->GetInt( "id", -1 );
			const char *pszTarget = pExisting->GetString( "targetname", "" );
			const char *pszParent = pExisting->GetString( "parentname", "" );

			KeyValues *pSrcKey = NULL;
			if ( iTargetID >= 0 )
			{
				FOR_EACH_VEC( listKeyValues, k )
				{
					if ( listKeyValues[k]->GetInt( "id", -1 ) == iTargetID )
					{
						pSrcKey = listKeyValues[k];
						break;
					}
				}
			}

			// Emit untouched VMF text up to this entity block.
			if ( span.iBlockStart > iCursor )
				outBuf.Put( pSourceText + iCursor, span.iBlockStart - iCursor );

			if ( pSrcKey != NULL )
			{
				PatchEntityBlockText( pSourceText, span, pSrcKey, pszEOL, outBuf );
				++nUpdated;
			}
			else if ( pszTarget[0] == '\0' && pszParent[0] == '\0' )
			{
				// Deleted untargeted/unparented deferred light: omit block cleanly.
				++nRemoved;
			}
			else
			{
				// Keep targeted/parented light verbatim.
				outBuf.Put( pSourceText + span.iBlockStart, span.iBlockEnd - span.iBlockStart );
			}

			iCursor = span.iBlockEnd;
		}
		else if ( !Q_stricmp( pszClass, "light_deferred_global" ) && m_bGlobalLightEdited && m_pKVGlobalLight != NULL && !bMatchedGlobal )
		{
			bMatchedGlobal = true;
			if ( span.iBlockStart > iCursor )
				outBuf.Put( pSourceText + iCursor, span.iBlockStart - iCursor );
			PatchEntityBlockText( pSourceText, span, m_pKVGlobalLight, pszEOL, outBuf );
			iCursor = span.iBlockEnd;
		}

		pExisting->deleteThis();
	}

	// Emit remaining VMF text verbatim.
	if ( iCursor < nSourceLen )
		outBuf.Put( pSourceText + iCursor, nSourceLen - iCursor );

	// Ensure trailing newline before appending newly placed light entities.
	if ( outBuf.TellPut() > 0 )
	{
		const char cLast = static_cast<const char*>( outBuf.Base() )[ outBuf.TellPut() - 1 ];
		if ( cLast != '\n' )
			outBuf.Put( pszEOL, Q_strlen( pszEOL ) );
	}

	int nAdded = 0;
	FOR_EACH_VEC( m_hEditorLights, iLight )
	{
		def_light_editor_t *pLight = static_cast<def_light_editor_t*>( m_hEditorLights[iLight] );
		if ( !pLight || pLight->iEditorId != -1 )
			continue;

		++nextId;
		pLight->iEditorId = nextId;
		pLight->vecOriginalPos = pLight->pos;
		pLight->bHasOriginalPos = true;

		KeyValues *pKVNew = GetKVFromLight( pLight );
		pKVNew->SetString( "classname", pLight->IsSpot() ? "light_deferred_spot" : "light_deferred" );
		pKVNew->SetString( "autoshadow", ( pLight->iFlags & DEFLIGHT_SHADOW_ENABLED ) ? "1" : "0" );
		AppendNewLightEntityBlock( outBuf, pKVNew, pszEOL );
		pKVNew->deleteThis();
		++nAdded;
	}

	FOR_EACH_VEC( listKeyValues, k )
		listKeyValues[k]->deleteThis();

	// Best-effort .bak backup if destination already exists.
	CUtlBuffer existingDest;
	if ( ReadWholeFileBinary( pszDestPath, existingDest ) && existingDest.TellPut() > 0 )
	{
		char szBackup[MAX_PATH * 4];
		Q_snprintf( szBackup, sizeof( szBackup ), "%s.bak", pszDestPath );
		WriteWholeFileBinary( szBackup, existingDest.Base(), existingDest.TellPut() );
	}

	const bool bOk = WriteWholeFileBinary( pszDestPath, outBuf.Base(), outBuf.TellPut() );
	if ( bOk )
	{
		m_bDirtyVmf = false;
		CaptureLastSavedSnapshot();
		SetStatusMessage( "Saved VMF (%d updated, %d added, %d removed)", nUpdated, nAdded, nRemoved );
		Msg( "LightEditor: saved '%s' (%d updated, %d added, %d removed, %d bytes)\n",
			pszDestPath, nUpdated, nAdded, nRemoved, outBuf.TellPut() );
	}
	else
	{
		SetStatusMessage( "ERROR: Failed writing VMF '%s'", pszDestPath );
		Warning( "LightEditor: failed writing VMF '%s'\n", pszDestPath );
	}
	return bOk;
}

bool CLightingEditor::LoadVmf( const char *pszVmf )
{
	if ( !pszVmf || !*pszVmf )
	{
		SetStatusMessage( "ERROR: Empty VMF path" );
		return false;
	}

	char szNorm[MAX_PATH * 4];
	NormalizeVmfPath( pszVmf, szNorm, sizeof( szNorm ) );

	CUtlBuffer raw;
	if ( !ReadWholeFileBinary( szNorm, raw ) )
	{
		SetStatusMessage( "ERROR: Could not read VMF '%s'", szNorm );
		Warning( "LightEditor: could not read VMF '%s'\n", szNorm );
		return false;
	}

	Q_strncpy( m_szCurrentVmf, szNorm, sizeof( m_szCurrentVmf ) );
	m_szCurrentVmf[sizeof( m_szCurrentVmf ) - 1] = '\0';

	ClearUndoHistory();
	LoadLightsFromVmfText( static_cast<const char*>( raw.Base() ), raw.TellPut() );
	CaptureLastSavedSnapshot();
	m_bDirtyVmf = false;

	SetStatusMessage( "Loaded VMF (%d lights)", m_hEditorLights.Count() );
	Msg( "LightEditor: loaded '%s' (%d lights)\n", m_szCurrentVmf, m_hEditorLights.Count() );
	return true;
}

bool CLightingEditor::SaveToVmf( const char *pszVmf, bool bAllowCreateNew )
{
	if ( !pszVmf || !*pszVmf )
	{
		SetStatusMessage( "ERROR: Empty VMF save path" );
		return false;
	}

	char szDest[MAX_PATH * 4];
	NormalizeVmfPath( pszVmf, szDest, sizeof( szDest ) );

	CUtlBuffer sourceBuf;
	bool bHaveSource = ReadWholeFileBinary( szDest, sourceBuf );
	if ( !bHaveSource && m_szCurrentVmf[0] != '\0' && Q_stricmp( m_szCurrentVmf, szDest ) != 0 )
	{
		// Save As to a brand-new path using the currently loaded VMF as template.
		bHaveSource = ReadWholeFileBinary( m_szCurrentVmf, sourceBuf );
	}

	if ( !bHaveSource )
	{
		if ( !bAllowCreateNew )
		{
			SetStatusMessage( "ERROR: VMF not found '%s'", szDest );
			Warning( "LightEditor: could not read VMF '%s'\n", szDest );
			return false;
		}

		// Create minimal valid VMF container for standalone light export / Save As.
		static const char kMinimalVmf[] =
			"versioninfo\r\n{\r\n\t\"editorversion\" \"400\"\r\n\t\"formatversion\" \"100\"\r\n\t\"prefab\" \"0\"\r\n}\r\n"
			"world\r\n{\r\n\t\"id\" \"1\"\r\n\t\"classname\" \"worldspawn\"\r\n}\r\n";
		sourceBuf.SetBufferType( false, false );
		sourceBuf.Put( kMinimalVmf, Q_strlen( kMinimalVmf ) );
		static_cast<char*>( sourceBuf.Base() )[sourceBuf.TellPut()] = '\0';
	}

	// Only clear assigned IDs when targeting a brand-new unrelated VMF file.
	if ( m_szCurrentVmf[0] != '\0' && Q_stricmp( m_szCurrentVmf, szDest ) != 0 && !g_pFullFileSystem->FileExists( szDest ) )
	{
		// Keep IDs aligned with source template if we copied m_szCurrentVmf.
	}
	else if ( m_szCurrentVmf[0] != '\0' && Q_stricmp( m_szCurrentVmf, szDest ) != 0 )
	{
		FOR_EACH_VEC( m_hEditorLights, i )
		{
			def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hEditorLights[i] );
			if ( pE )
				pE->iEditorId = -1;
		}
	}

	if ( !PatchVmfTextAndWrite( szDest, static_cast<const char*>( sourceBuf.Base() ), sourceBuf.TellPut() ) )
		return false;

	// Only update m_szCurrentVmf after write actually succeeded!
	Q_strncpy( m_szCurrentVmf, szDest, sizeof( m_szCurrentVmf ) );
	m_szCurrentVmf[sizeof( m_szCurrentVmf ) - 1] = '\0';
	return true;
}

bool CLightingEditor::SaveCurrentVmf()
{
	if ( m_szCurrentVmf[0] == '\0' )
	{
		SetStatusMessage( "No VMF selected - use Save As" );
		return false;
	}
	return SaveToVmf( m_szCurrentVmf, true );
}

bool CLightingEditor::HasLastSavedState()
{
	return m_hLastSavedLights.Count() > 0 || m_szCurrentVmf[0] != '\0';
}

bool CLightingEditor::LoadLastSavedState()
{
	if ( m_hLastSavedLights.Count() == 0 )
	{
		if ( m_szCurrentVmf[0] != '\0' )
			return LoadVmf( m_szCurrentVmf );
		SetStatusMessage( "Nothing saved to revert to" );
		return false;
	}

	PushUndoState( "Revert to saved" );

	UndoStep_t temp;
	Q_strncpy( temp.szDesc, "Revert", sizeof( temp.szDesc ) );
	FOR_EACH_VEC( m_hLastSavedLights, i )
		temp.lights.AddToTail( m_hLastSavedLights[i]->MakeCopy() );
	RestoreSnapshot( &temp );

	m_bDirtyVmf = false;
	SetStatusMessage( "Reverted to last saved state (%d lights)", m_hEditorLights.Count() );
	return true;
}

const char *CLightingEditor::GetCurrentVmfPath()
{
	return m_szCurrentVmf;
}

void CLightingEditor::GetEditorView( Vector *origin, QAngle *angles )
{
	if ( origin != NULL )
		*origin = m_vecEditorView_Origin;
	if ( angles != NULL )
		*angles = m_angEditorView_Angles;
}

void CLightingEditor::SetEditorView( const Vector *origin, const QAngle *angles )
{
	if ( origin != NULL )
		m_vecEditorView_Origin = *origin;
	if ( angles != NULL )
		m_angEditorView_Angles = *angles;
}

Vector &CLightingEditor::GetMoveDirForModify()
{
	return m_vecMoveDir;
}

void CLightingEditor::AbortEditorMovement( bool bStompVelocity )
{
	m_vecMoveDir.Init();
	m_flMoveUp = 0.0f;
	m_bMoveBoost = false;
	if ( bStompVelocity )
		m_vecEditorView_Velocity.Init();
}

static Vector SnapVectorToGrid( const Vector &v, int iSnap )
{
	if ( iSnap <= 0 )
		return v;
	const float s = (float)iSnap;
	return Vector( floorf( v.x / s + 0.5f ) * s, floorf( v.y / s + 0.5f ) * s, floorf( v.z / s + 0.5f ) * s );
}

def_light_t *CLightingEditor::AddLightFromScreen( int x, int y, KeyValues *pData )
{
	PushUndoState( "Add light" );

	const Vector picker = GetPickingRay( x, y );
	const Vector origin = GetViewOrigin();
	trace_t tr;
	Ray_t ray;
	ray.Init( origin, origin + picker * MAX_TRACE_LENGTH, -LIGHT_BOX_VEC, LIGHT_BOX_VEC );

	UTIL_TraceRay( ray, MASK_SOLID, C_BasePlayer::GetLocalPlayer(), COLLISION_GROUP_NONE, &tr );

	Vector lightPos;
	bool bHitSurface = false;
	if ( tr.DidHit() && !( tr.surface.flags & SURF_SKY ) )
	{
		lightPos = tr.endpos + tr.plane.normal * 16.0f;
		bHitSurface = true;
	}
	else
	{
		lightPos = origin + picker * 128.0f;
	}

	if ( m_iGridSnap > 0 )
		lightPos = SnapVectorToGrid( lightPos, m_iGridSnap );

	def_light_editor_t *pLight = new def_light_editor_t();
	if ( pData != NULL )
	{
		pLight->ApplyKeyValueProperties( pData );
		SyncCookieValidityFromKV( pLight, pData );
	}

	// Ensure newly created light is enabled by default unless explicitly unchecked.
	if ( !pData || pData->FindKey( GetLightParamName( LPARAM_SPAWNFLAGS ) ) == NULL )
		pLight->iFlags |= DEFLIGHT_ENABLED;

	pLight->pos = lightPos;
	pLight->vecOriginalPos = lightPos;
	pLight->bHasOriginalPos = true;

	// For newly placed spot lights, orient away from the hit surface normal (or along camera ray) so the beam is immediately visible.
	if ( pLight->IsSpot() )
	{
		EnsureValidSpotCones( pLight );
		if ( bHitSurface && tr.plane.normal.LengthSqr() > 0.1f )
			VectorAngles( tr.plane.normal, pLight->ang );
		else
			pLight->ang = GetViewAngles();
		normalizeAngles( pLight->ang );
	}

	if ( pLight->HasVolumetrics() )
	{
		pLight->iFlags |= DEFLIGHT_SHADOW_ENABLED;
		EnsureDefaultShadowDistances( pLight );
	}
	else if ( pLight->iFlags & DEFLIGHT_SHADOW_ENABLED )
	{
		EnsureDefaultShadowDistances( pLight );
	}

#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	{
		const int iLiveCap = GetLiveVolumetricSampleCap();
		const bool bHasExplicitSamples = ( pData != NULL && pData->FindKey( GetLightParamName( LPARAM_VOLUME_SAMPLES ) ) != NULL );
		const int iSeedSamples = ( bHasExplicitSamples && pLight->iVolumeSamples > 0 ) ? pLight->iVolumeSamples : kDefaultVolumeSamples;
		pLight->iVolumeSamples = clamp( iSeedSamples, kMinVolumeSamples, iLiveCap );
	}
#endif

	pLight->MakeDirtyAll();
	AddEditorLight( pLight );

	ClearSelection();
	AddLightToSelection( pLight );
	m_bDirtyVmf = true;

	SetStatusMessage( "Placed %s light (#%d)", pLight->IsSpot() ? "Spot" : "Point", m_hEditorLights.Count() );
	return pLight;
}

def_light_t *CLightingEditor::AddLightAtCrosshair( KeyValues *pData )
{
	int sw = 0, sh = 0;
	engine->GetScreenSize( sw, sh );
	return AddLightFromScreen( sw / 2, sh / 2, pData );
}

bool CLightingEditor::SelectLight( int x, int y, bool bGroup, bool bToggle )
{
	const Vector picker = GetPickingRay( x, y );
	const Vector origin = GetViewOrigin();

	const float flMaxPickPx = 32.0f;
	def_light_t *pBestUnobstructed = NULL;
	float flBestUnobstructedScore = FLT_MAX;
	def_light_t *pBestFallback = NULL;
	float flBestFallbackScore = FLT_MAX;

	trace_t tr;
	CTraceFilterWorldOnly filter;

	FOR_EACH_VEC( m_hEditorLights, i )
	{
		def_light_t *l = m_hEditorLights[i];
		if ( !l )
			continue;

		const Vector toLight = l->pos - origin;
		const float flAlong = DotProduct( toLight, picker );
		if ( flAlong <= 0.5f )
			continue;

		int sx = 0, sy = 0;
		const bool bOnScreen = GetVectorInScreenSpace( l->pos, sx, sy );
		float flPxDist = FLT_MAX;
		if ( bOnScreen )
		{
			const float dx = (float)( sx - x );
			const float dy = (float)( sy - y );
			flPxDist = sqrtf( dx * dx + dy * dy );
		}

		const Vector vecClosest = origin + picker * flAlong;
		const float flWorldPerp = ( l->pos - vecClosest ).Length();

		if ( flPxDist > flMaxPickPx && flWorldPerp > 18.0f )
			continue;

		const float flScore = Min( flPxDist, flMaxPickPx ) + flAlong * 0.002f;

		UTIL_TraceLine( origin, l->pos, MASK_SOLID, &filter, &tr );
		const bool bClear = ( tr.fraction >= 0.90f ) || ( ( tr.endpos - l->pos ).LengthSqr() <= 28.0f * 28.0f );

		if ( bClear )
		{
			if ( flScore < flBestUnobstructedScore )
			{
				flBestUnobstructedScore = flScore;
				pBestUnobstructed = l;
			}
		}
		else
		{
			if ( flScore < flBestFallbackScore )
			{
				flBestFallbackScore = flScore;
				pBestFallback = l;
			}
		}
	}

	def_light_t *pHit = pBestUnobstructed ? pBestUnobstructed : pBestFallback;
	if ( pHit != NULL )
	{
		if ( !bGroup && !bToggle )
			ClearSelection();

		if ( bToggle && IsLightSelected( pHit ) )
			RemoveLightFromSelection( pHit );
		else
			AddLightToSelection( pHit );

		return true;
	}

	if ( !bGroup && !bToggle && m_hSelectedLights.Count() > 0 )
	{
		ClearSelection();
		return true;
	}

	return false;
}

bool CLightingEditor::SelectLights( int *pi2_BoundsMin, int *pi2_BoundsMax, bool bGroup, bool bToggle )
{
	if ( !bGroup && !bToggle )
		ClearSelection();

	bool bSelectedAny = false;
	const Vector viewOrg = GetViewOrigin();

	trace_t tr;
	CTraceFilterWorldOnly filter;

	FOR_EACH_VEC( m_hEditorLights, i )
	{
		def_light_t *pLight = m_hEditorLights[i];
		if ( !pLight )
			continue;

		const bool bSelected = IsLightSelected( pLight );
		if ( !bToggle && bSelected )
			continue;

		// Skip leaf cull when leaf list overflowed DEFLIGHT_MAX_LEAVES (512) or is uninitialized.
		const int nLeaves = pLight->GetNumLeaves();
		if ( nLeaves > 0 && nLeaves < DEFLIGHT_MAX_LEAVES &&
			!render->AreAnyLeavesVisible( pLight->GetLeaves(), nLeaves ) )
			continue;

		int iscreenPos[2];
		if ( !GetVectorInScreenSpace( pLight->pos, iscreenPos[0], iscreenPos[1] ) )
			continue;

		if ( iscreenPos[0] < pi2_BoundsMin[0] || iscreenPos[1] < pi2_BoundsMin[1] ||
			iscreenPos[0] > pi2_BoundsMax[0] || iscreenPos[1] > pi2_BoundsMax[1] )
			continue;

		UTIL_TraceLine( viewOrg, pLight->pos, MASK_SOLID, &filter, &tr );
		if ( tr.fraction < 0.90f && ( tr.endpos - pLight->pos ).LengthSqr() > 28.0f * 28.0f )
			continue;

		if ( bSelected )
			RemoveLightFromSelection( pLight );
		else
			AddLightToSelection( pLight );

		bSelectedAny = true;
	}

	return bSelectedAny;
}

void CLightingEditor::SelectAllLights()
{
	ClearSelection();
	FOR_EACH_VEC( m_hEditorLights, i )
	{
		if ( m_hEditorLights[i] )
			m_hSelectedLights.AddToTail( m_hEditorLights[i] );
	}
	SetStatusMessage( "Selected all (%d lights)", m_hSelectedLights.Count() );
}

bool CLightingEditor::SelectLightByIndex( int iIndex, bool bClearOthers )
{
	if ( iIndex < 0 || iIndex >= m_hEditorLights.Count() )
		return false;
	if ( bClearOthers )
		ClearSelection();
	AddLightToSelection( m_hEditorLights[iIndex] );
	return true;
}

bool CLightingEditor::CycleSelection( int iDelta )
{
	const int nCount = m_hEditorLights.Count();
	if ( nCount == 0 )
		return false;

	int iCur = -1;
	if ( m_hSelectedLights.Count() > 0 )
		iCur = m_hEditorLights.Find( m_hSelectedLights[0] );

	int iNext = 0;
	if ( iCur < 0 )
		iNext = ( iDelta >= 0 ) ? 0 : ( nCount - 1 );
	else
		iNext = ( ( iCur + iDelta ) % nCount + nCount ) % nCount;

	ClearSelection();
	AddLightToSelection( m_hEditorLights[iNext] );
	def_light_t *pSel = m_hEditorLights[iNext];
	SetStatusMessage( "Selected light %d/%d (%s)", iNext + 1, nCount, pSel->IsSpot() ? "Spot" : "Point" );
	return true;
}

int CLightingEditor::DuplicateSelectedLights()
{
	if ( m_hSelectedLights.Count() == 0 )
		return 0;

	PushUndoState( "Duplicate" );

	Vector viewRight( 1.0f, 0.0f, 0.0f );
	AngleVectors( GetViewAngles(), NULL, &viewRight, NULL );
	const float flOffset = ( m_iGridSnap > 0 ) ? (float)Max( m_iGridSnap, 16 ) : 24.0f;
	const Vector vecOffset = ( m_iGridSnap > 0 ) ? Vector( flOffset, 0.0f, 0.0f ) : ( viewRight * flOffset );

	CUtlVector< def_light_t* > hNewSel;
	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *pSrc = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !pSrc )
			continue;

		KeyValues *pKV = GetKVFromLight( pSrc );
		if ( !pKV )
			continue;

		def_light_editor_t *pClone = new def_light_editor_t();
		pClone->ApplyKeyValueProperties( pKV );
		SyncCookieValidityFromKV( pClone, pKV );
		pKV->deleteThis();

		pClone->pos = pSrc->pos + vecOffset;
		if ( m_iGridSnap > 0 )
			pClone->pos = SnapVectorToGrid( pClone->pos, m_iGridSnap );
		pClone->vecOriginalPos = pClone->pos;
		pClone->bHasOriginalPos = true;
		pClone->iEditorId = -1;
		pClone->iFlags = ( pSrc->iFlags & kLightConfigFlagMask );
		pClone->MakeDirtyAll();

		AddEditorLight( pClone );
		hNewSel.AddToTail( pClone );
	}

	ClearSelection();
	FOR_EACH_VEC( hNewSel, i )
		AddLightToSelection( hNewSel[i] );

	m_bDirtyVmf = true;
	SetStatusMessage( "Duplicated %d light(s)", hNewSel.Count() );
	return hNewSel.Count();
}

bool CLightingEditor::FocusCameraOnSelection()
{
	if ( !IsAnythingSelected() )
		return false;

	const Vector center = GetSelectionCenter();
	Vector fwd;
	AngleVectors( m_angEditorView_Angles, &fwd );
	const float flBack = 140.0f;
	m_vecEditorView_Origin = center - fwd * flBack;
	m_vecEditorView_Velocity.Init();
	SetStatusMessage( "Focused camera on selection" );
	return true;
}

bool CLightingEditor::AimSelectedAtCrosshair()
{
	if ( !IsAnythingSelected() )
		return false;

	int sw = 0, sh = 0;
	engine->GetScreenSize( sw, sh );
	const Vector picker = GetPickingRay( sw / 2, sh / 2 );
	const Vector viewOrg = GetViewOrigin();

	trace_t tr;
	Ray_t ray;
	ray.Init( viewOrg, viewOrg + picker * MAX_TRACE_LENGTH );
	UTIL_TraceRay( ray, MASK_SOLID, C_BasePlayer::GetLocalPlayer(), COLLISION_GROUP_NONE, &tr );

	const Vector target = ( tr.DidHit() && !( tr.surface.flags & SURF_SKY ) ) ? tr.endpos : ( viewOrg + picker * 512.0f );

	PushUndoState( "Aim at crosshair" );

	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !pE )
			continue;

		Vector dir = target - pE->pos;
		if ( dir.LengthSqr() < 1.0f )
			dir = picker;
		dir.NormalizeInPlace();

		VectorAngles( dir, pE->ang );
		normalizeAngles( pE->ang );
		pE->MakeDirtyAll();
		DeferredShadowCache_OnLightRemoved( pE );
		SyncSingleEditorLightToWorld( pE );
	}

	m_bDirtyVmf = true;
	SetStatusMessage( "Aimed %d light(s) at crosshair", m_hSelectedLights.Count() );
	return true;
}

bool CLightingEditor::MatchSelectedToCamera()
{
	if ( !IsAnythingSelected() )
		return false;

	PushUndoState( "Match camera" );

	const Vector viewOrg = GetViewOrigin();
	const QAngle viewAng = GetViewAngles();

	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !pE )
			continue;

		pE->pos = viewOrg;
		pE->ang = viewAng;
		normalizeAngles( pE->ang );
		pE->ClearReachBounds();
		DeferredShadowCache_OnLightRemoved( pE );
		pE->MakeDirtyAll();
		SyncSingleEditorLightToWorld( pE );
	}

	m_bDirtyVmf = true;
	SetStatusMessage( "Matched %d light(s) to camera pos and angles", m_hSelectedLights.Count() );
	return true;
}

int CLightingEditor::GetPresetCount()
{
	return ARRAYSIZE( g_EditorLightPresets );
}

const char *CLightingEditor::GetPresetId( int iIndex )
{
	if ( iIndex < 0 || iIndex >= ARRAYSIZE( g_EditorLightPresets ) )
		return "";
	return g_EditorLightPresets[iIndex].pszId;
}

const char *CLightingEditor::GetPresetDisplayName( int iIndex )
{
	if ( iIndex < 0 || iIndex >= ARRAYSIZE( g_EditorLightPresets ) )
		return "";
	return g_EditorLightPresets[iIndex].pszDisplayName;
}

bool CLightingEditor::ApplyPresetToSelection( const char *pszPresetName, bool bCreateIfNone )
{
	if ( !pszPresetName || !*pszPresetName )
		return false;

	const EditorLightPreset_t *pPreset = NULL;
	for ( int i = 0; i < ARRAYSIZE( g_EditorLightPresets ); ++i )
	{
		if ( !Q_stricmp( g_EditorLightPresets[i].pszId, pszPresetName ) ||
			!Q_stricmp( g_EditorLightPresets[i].pszDisplayName, pszPresetName ) )
		{
			pPreset = &g_EditorLightPresets[i];
			break;
		}
	}
	if ( !pPreset )
	{
		SetStatusMessage( "Unknown preset '%s'", pszPresetName );
		return false;
	}

	KeyValues *pKV = new KeyValues( "preset" );
	pKV->SetInt( GetLightParamName( LPARAM_LIGHTTYPE ), pPreset->iLightType );
	pKV->SetString( GetLightParamName( LPARAM_DIFFUSE ), pPreset->pszDiffuse );
	pKV->SetString( GetLightParamName( LPARAM_AMBIENT ), pPreset->pszAmbient );
	pKV->SetFloat( GetLightParamName( LPARAM_RADIUS ), pPreset->flRadius );
	pKV->SetFloat( GetLightParamName( LPARAM_POWER ), pPreset->flPower );
	pKV->SetFloat( GetLightParamName( LPARAM_SPOTCONE_INNER ), pPreset->flConeInner );
	pKV->SetFloat( GetLightParamName( LPARAM_SPOTCONE_OUTER ), pPreset->flConeOuter );
	pKV->SetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), pPreset->iSpawnFlags );
	pKV->SetInt( GetLightParamName( LPARAM_SHADOW_DIST ), pPreset->iShadowDist );
	pKV->SetInt( GetLightParamName( LPARAM_SHADOW_RANGE ), pPreset->iShadowRange );
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	pKV->SetInt( GetLightParamName( LPARAM_VOLUME_SAMPLES ), clamp( pPreset->iVolumeSamples, kMinVolumeSamples, GetLiveVolumetricSampleCap() ) );
#endif
	pKV->SetFloat( GetLightParamName( LPARAM_STYLE_AMT ), pPreset->flStyleAmt );
	pKV->SetFloat( GetLightParamName( LPARAM_STYLE_SPEED ), pPreset->flStyleSpeed );
	pKV->SetFloat( GetLightParamName( LPARAM_STYLE_SMOOTH ), pPreset->flStyleSmooth );
	pKV->SetFloat( GetLightParamName( LPARAM_STYLE_RANDOM ), pPreset->flStyleRandom );

	if ( !IsAnythingSelected() )
	{
		if ( !bCreateIfNone )
		{
			pKV->deleteThis();
			return false;
		}
		def_light_t *pNew = AddLightAtCrosshair( pKV );
		if ( pNew && pPreset->bAimDownOnCreate )
		{
			pNew->ang.Init( 80.0f, GetViewAngles().y, 0.0f );
			pNew->MakeDirtyAll();
		}
		pKV->deleteThis();
		SetStatusMessage( "Created preset: %s", pPreset->pszDisplayName );
		return true;
	}

	PushUndoState( "Apply preset" );
	ApplyKVToSelection( pKV );
	pKV->deleteThis();
	SetStatusMessage( "Applied preset: %s", pPreset->pszDisplayName );
	return true;
}

bool CLightingEditor::InspectCookieVtfHeader( const char *pszCookie, bool &bIsCubeOut )
{
	bIsCubeOut = false;
	if ( !pszCookie || !*pszCookie )
		return false;

	char szVtf[MAX_PATH];
	Q_snprintf( szVtf, sizeof( szVtf ), "materials/%s.vtf", pszCookie );
	FileHandle_t hFile = g_pFullFileSystem->Open( szVtf, "rb", "GAME" );
	if ( !hFile )
		return false;

	const unsigned int nFileSize = g_pFullFileSystem->Size( hFile );
	// Read VTF v7.x base header prefix (24 bytes: "VTF\0", ver[2], headerSize, width, height, flags)
	// directly without calling materials->FindTexture(), avoiding GPU uploads and error spam on broken VTFs.
	unsigned char hdr[24];
	const int nRead = g_pFullFileSystem->Read( hdr, sizeof( hdr ), hFile );
	g_pFullFileSystem->Close( hFile );

	if ( nRead != (int)sizeof( hdr ) )
		return false;
	if ( hdr[0] != 'V' || hdr[1] != 'T' || hdr[2] != 'F' || hdr[3] != '\0' )
		return false;

	uint32 verMajor = 0, verMinor = 0, headerSize = 0, flags = 0;
	uint16 width = 0, height = 0;
	Q_memcpy( &verMajor, hdr + 4, 4 );
	Q_memcpy( &verMinor, hdr + 8, 4 );
	Q_memcpy( &headerSize, hdr + 12, 4 );
	Q_memcpy( &width, hdr + 16, 2 );
	Q_memcpy( &height, hdr + 18, 2 );
	Q_memcpy( &flags, hdr + 20, 4 );

	if ( verMajor != 7 || verMinor > 5 || headerSize < 64 || nFileSize <= headerSize || width == 0 || height == 0 )
		return false;

	// TEXTUREFLAGS_ENVMAP = 0x00004000 (vtf.h)
	bIsCubeOut = ( flags & 0x00004000u ) != 0;
	return true;
}

bool CLightingEditor::IsCookieCubemap( const char *pszCookie )
{
	if ( !pszCookie || !*pszCookie )
		return false;

	// VGUI projectable scripts always render into 2D render targets.
	char szProj[MAX_PATH];
	Q_snprintf( szProj, sizeof( szProj ), "%s/%s.txt", PATHLOCATION_PROJECTABLE_SCRIPTS, pszCookie );
	if ( g_pFullFileSystem->FileExists( szProj, "GAME" ) )
		return false;

	bool bIsCube = false;
	if ( InspectCookieVtfHeader( pszCookie, bIsCube ) )
		return bIsCube;

	return ( V_stristr( pszCookie, "cubemap" ) != NULL );
}

KeyValues *CLightingEditor::GetKVFromLight( def_light_t *pLight )
{
	def_light_editor_t *pEditorLight = static_cast<def_light_editor_t*>( pLight );
	KeyValues *pKV = pEditorLight->AllocateAsKeyValues();
	Assert( pKV != NULL );

	pKV->SetInt( "id", pEditorLight->iEditorId );

	// INetworkStringTable assigns slot 0 to the very first added cookie, so AllocateAsKeyValues()
	// would erroneously emit slot 0's texture for lights whose cookie was cleared or never assigned!
	const char *pszCookieParam = GetLightParamName( LPARAM_COOKIETEX );
	if ( !pEditorLight->bHasValidCookie || !pEditorLight->HasCookie() )
		pKV->SetString( pszCookieParam, "" );
	else
		pKV->SetString( pszCookieParam, GetCookieNameForLight( pEditorLight ) );

	return pKV;
}

void CLightingEditor::GetKVFromAll( CUtlVector< KeyValues* > &listOut )
{
	FOR_EACH_VEC( m_hEditorLights, i )
	{
		listOut.AddToTail( GetKVFromLight( m_hEditorLights[i] ) );
	}
}

void CLightingEditor::GetKVFromSelection( CUtlVector< KeyValues* > &listOut )
{
	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		listOut.AddToTail( GetKVFromLight( m_hSelectedLights[i] ) );
	}
}

void CLightingEditor::ApplyKVToSelection( KeyValues *pKVChanges )
{
	if ( !pKVChanges || m_hSelectedLights.Count() == 0 )
		return;

	const char *pszCookieKey = GetLightParamName( LPARAM_COOKIETEX );
	KeyValues *pCookieKV = pKVChanges->FindKey( pszCookieKey );
	const bool bClearCookieRequested = ( pCookieKV != NULL && ( !pCookieKV->GetString() || pCookieKV->GetString()[0] == '\0' ) );
	const bool bSpawnflagsChanged = ( pKVChanges->FindKey( GetLightParamName( LPARAM_SPAWNFLAGS ) ) != NULL );
	const bool bTypeChangedInKV = ( pKVChanges->FindKey( GetLightParamName( LPARAM_LIGHTTYPE ) ) != NULL );

	bool bClearedIncompatCookie = false;
	bool bAutoEnabledShadows = false;
	bool bSwitchedToSpot = false;

	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !pE )
			continue;

		const uint8 iOldType = pE->iLighttype;
		const bool bHadVol = ( pE->iFlags & DEFLIGHT_VOLUMETRICS_ENABLED ) != 0;

		pE->ApplyKeyValueProperties( pKVChanges );

		if ( bClearCookieRequested )
		{
			ClearEditorLightCookie( pE, true );
		}
		else if ( pCookieKV != NULL )
		{
			if ( !SyncCookieValidityFromKV( pE, pKVChanges ) )
				pE->iFlags &= ~DEFLIGHT_COOKIE_ENABLED;
		}

		// Volumetric <-> shadow invariant enforcement.
		if ( bSpawnflagsChanged )
		{
			const bool bNowVol = ( pE->iFlags & DEFLIGHT_VOLUMETRICS_ENABLED ) != 0;
			const bool bNowShad = ( pE->iFlags & DEFLIGHT_SHADOW_ENABLED ) != 0;
			if ( bNowVol && !bNowShad )
			{
				if ( !bHadVol )
				{
					pE->iFlags |= DEFLIGHT_SHADOW_ENABLED;
					EnsureDefaultShadowDistances( pE );
					bAutoEnabledShadows = true;
				}
				else
				{
					pE->iFlags &= ~DEFLIGHT_VOLUMETRICS_ENABLED;
				}
			}
			else if ( bNowShad )
			{
				EnsureDefaultShadowDistances( pE );
			}
		}

#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
		{
			const int iLiveCap = GetLiveVolumetricSampleCap();
			const int iMaxAllowed = Max( kMaxVolumeSamples, iLiveCap );
			const int iSeedSamples = ( pE->iVolumeSamples > 0 ) ? pE->iVolumeSamples : Min( kDefaultVolumeSamples, iLiveCap );
			pE->iVolumeSamples = clamp( iSeedSamples, kMinVolumeSamples, iMaxAllowed );
		}
#endif

		// Clamp cones safely & handle point <-> spot transition.
		if ( pE->IsSpot() )
			EnsureValidSpotCones( pE );

		if ( bTypeChangedInKV && iOldType != pE->iLighttype )
		{
			pE->ClearReachBounds();
			DeferredShadowCache_OnLightRemoved( pE );

			if ( pE->IsSpot() )
			{
				EnsureValidSpotCones( pE );
				bSwitchedToSpot = true;
			}

			// Guard against incompatible 2D vs cubemap cookie texture across type switch.
			const char *pszCurCookie = GetCookieNameForLight( pE );
			if ( pszCurCookie[0] != '\0' )
			{
				const bool bIsCube = IsCookieCubemap( pszCurCookie );
				if ( ( pE->IsSpot() && bIsCube ) || ( pE->IsPoint() && !bIsCube ) )
				{
					ClearEditorLightCookie( pE, true );
					bClearedIncompatCookie = true;
				}
			}
		}

		pE->MakeDirtyAll();
		SyncSingleEditorLightToWorld( pE );
	}

	m_bDirtyVmf = true;

	if ( bClearedIncompatCookie )
		SetStatusMessage( "Switched type and cleared incompatible cookie texture" );
	else if ( bAutoEnabledShadows )
		SetStatusMessage( "Volumetrics ON: Shadows auto-enabled (required for occlusion)" );
	else if ( bSwitchedToSpot )
		SetStatusMessage( "Switched to Spot (press L to aim at crosshair)" );
}

void CLightingEditor::ApplySpawnflagBitToSelection( int iBit, bool bSet )
{
	if ( m_hSelectedLights.Count() == 0 )
		return;

	bool bAutoEnabledShadows = false;
	bool bClearedVolumetrics = false;

	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !pE )
			continue;

		if ( bSet )
			pE->iFlags |= ( iBit & kLightConfigFlagMask );
		else
			pE->iFlags &= ~( iBit & kLightConfigFlagMask );

		if ( iBit == DEFLIGHT_VOLUMETRICS_ENABLED && bSet )
		{
			if ( !( pE->iFlags & DEFLIGHT_SHADOW_ENABLED ) )
			{
				pE->iFlags |= DEFLIGHT_SHADOW_ENABLED;
				bAutoEnabledShadows = true;
			}
			EnsureDefaultShadowDistances( pE );
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
			{
				const int iLiveCap = GetLiveVolumetricSampleCap();
				const int iMaxAllowed = Max( kMaxVolumeSamples, iLiveCap );
				if ( pE->iVolumeSamples <= 0 || pE->iVolumeSamples > iMaxAllowed )
					pE->iVolumeSamples = clamp( kDefaultVolumeSamples, kMinVolumeSamples, iLiveCap );
				else
					pE->iVolumeSamples = clamp( pE->iVolumeSamples, kMinVolumeSamples, iMaxAllowed );
			}
#endif
		}
		else if ( iBit == DEFLIGHT_SHADOW_ENABLED && !bSet )
		{
			if ( pE->iFlags & DEFLIGHT_VOLUMETRICS_ENABLED )
			{
				pE->iFlags &= ~DEFLIGHT_VOLUMETRICS_ENABLED;
				bClearedVolumetrics = true;
			}
			DeferredShadowCache_OnLightRemoved( pE );
		}
		else if ( iBit == DEFLIGHT_SHADOW_ENABLED && bSet )
		{
			EnsureDefaultShadowDistances( pE );
		}

		pE->MakeDirtyAll();
		SyncSingleEditorLightToWorld( pE );
	}

	m_bDirtyVmf = true;

	if ( bAutoEnabledShadows )
		SetStatusMessage( "Volumetrics ON: Shadows auto-enabled (prevents bleed through models)" );
	else if ( bClearedVolumetrics )
		SetStatusMessage( "Shadows OFF: Volumetrics disabled (requires shadow occlusion)" );
}

void CLightingEditor::ApplyColorIntensityToSelection( LIGHT_PARAM_ID param, int iIntensity )
{
	if ( m_hSelectedLights.Count() == 0 )
		return;
	if ( param != LPARAM_DIFFUSE && param != LPARAM_AMBIENT )
		return;

	const float flTarget = Max( 0, iIntensity ) / 255.0f;

	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !pE )
			continue;

		Vector &col = ( param == LPARAM_DIFFUSE ) ? pE->col_diffuse : pE->col_ambient;
		const float flMax = Max( col.x, Max( col.y, col.z ) );
		if ( flMax > 0.0001f )
			col *= ( flTarget / flMax );
		else
			col.Init( flTarget, flTarget, flTarget );

		pE->MakeDirtyAll();
		SyncSingleEditorLightToWorld( pE );
	}

	m_bDirtyVmf = true;
}

Vector CLightingEditor::GetPickingRay( int x, int y )
{
	const CViewSetup *setup = view->GetViewSetup();
	const int w = Max( ScreenWidth(), 1 );
	const int h = Max( ScreenHeight(), 1 );
	const float flAspect = (float)w / (float)h;
	const float flFovX = setup ? setup->fov : 75.0f;
	const float flTanHalfX = tanf( DEG2RAD( flFovX * 0.5f ) );
	const float flTanHalfY = flTanHalfX / Max( flAspect, 0.01f );

	const float ndcX = ( (float)x / (float)w ) * 2.0f - 1.0f;
	const float ndcY = 1.0f - ( (float)y / (float)h ) * 2.0f;

	Vector fwd, right, up;
	AngleVectors( setup ? setup->angles : m_angEditorView_Angles, &fwd, &right, &up );

	Vector ray_out = fwd + right * ( ndcX * flTanHalfX ) + up * ( ndcY * flTanHalfY );
	ray_out.NormalizeInPlace();
	return ray_out;
}

void CLightingEditor::AddEditorLight( def_light_t *pDef )
{
	m_hEditorLights.AddToTail( pDef );
	if ( m_bLightsActive && GetLightingManager() != NULL )
	{
		GetLightingManager()->RemoveLight( pDef );
		GetLightingManager()->AddLight( pDef );
	}
}

void CLightingEditor::ClearSelection()
{
	m_hSelectedLights.Purge();
	m_iCurrentSelectedAxis = EDITORAXIS_NONE;
}

void CLightingEditor::AddLightToSelection( def_light_t *l )
{
	if ( l && !IsLightSelected( l ) )
		m_hSelectedLights.AddToTail( l );
}

void CLightingEditor::RemoveLightFromSelection( def_light_t *l )
{
	m_hSelectedLights.FindAndRemove( l );
	if ( m_hSelectedLights.Count() == 0 )
		m_iCurrentSelectedAxis = EDITORAXIS_NONE;
}

bool CLightingEditor::IsLightSelected( def_light_t *l )
{
	return m_hSelectedLights.HasElement( l );
}

void CLightingEditor::DeleteSelectedLights()
{
	if ( m_hSelectedLights.Count() == 0 )
		return;

	PushUndoState( "Delete light(s)" );
	const int nDeleted = m_hSelectedLights.Count();
	CLightingManager *pMgr = GetLightingManager();

	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *pEditorLight = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !pEditorLight )
			continue;

		m_hEditorLights.FindAndRemove( pEditorLight );
		if ( pMgr )
			pMgr->RemoveLight( pEditorLight );
		DeferredShadowCache_OnLightRemoved( pEditorLight );

		if ( pEditorLight->pWorldLight != NULL )
		{
			if ( pEditorLight->bOwnsWorldLight )
			{
				DestroyOwnedWorldLight( pEditorLight->pWorldLight );
			}
			else if ( pMgr )
			{
				pMgr->RemoveLight( pEditorLight->pWorldLight );
			}
			pEditorLight->pWorldLight = NULL;
		}
	}

	m_hSelectedLights.PurgeAndDeleteElements();
	m_iCurrentSelectedAxis = EDITORAXIS_NONE;
	m_bDirtyVmf = true;

	SetStatusMessage( "Deleted %d light(s)", nDeleted );
}

int CLightingEditor::GetNumLights() const
{
	return m_hEditorLights.Count();
}

def_light_t *CLightingEditor::GetLight( int iIndex ) const
{
	if ( iIndex < 0 || iIndex >= m_hEditorLights.Count() )
		return NULL;
	return m_hEditorLights[iIndex];
}

def_light_t *CLightingEditor::GetSelectedLight( int iIndex ) const
{
	if ( iIndex < 0 || iIndex >= m_hSelectedLights.Count() )
		return NULL;
	return m_hSelectedLights[iIndex];
}

int CLightingEditor::GetNumSelected()
{
	return m_hSelectedLights.Count();
}

bool CLightingEditor::IsAnythingSelected()
{
	return GetNumSelected() > 0;
}

Vector CLightingEditor::GetSelectionCenter()
{
	if ( !IsAnythingSelected() )
		return vec3_origin;

	if ( m_bSelectionCenterLocked )
		return m_vecSelectionCenterCache;

	CUtlVector< Vector > positions;
	positions.EnsureCapacity( m_hSelectedLights.Count() );
	FOR_EACH_VEC( m_hSelectedLights, i )
		positions.AddToTail( m_hSelectedLights[i]->pos );

	Vector min, max;
	CalcBoundaries( positions.Base(), positions.Count(), min, max );
	return min + ( max - min ) * 0.5f;
}

QAngle CLightingEditor::GetSelectionOrientation()
{
	if ( !IsAnythingSelected() || GetNumSelected() > 1 )
		return vec3_angle;

	return m_hSelectedLights[0]->ang;
}

void CLightingEditor::MoveSelectedLights( Vector delta )
{
	if ( delta.IsZero() || !IsFinite( delta.x ) || !IsFinite( delta.y ) || !IsFinite( delta.z ) )
		return;

	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *editorLight = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !editorLight )
			continue;

		editorLight->pos += delta;
		editorLight->ClearReachBounds();
		DeferredShadowCache_OnLightRemoved( editorLight );
		editorLight->MakeDirtyAll();

		if ( editorLight->pWorldLight )
		{
			editorLight->pWorldLight->pos = editorLight->pos;
			editorLight->pWorldLight->ClearReachBounds();
			DeferredShadowCache_OnLightRemoved( editorLight->pWorldLight );
			editorLight->pWorldLight->MakeDirtyAll();
		}
	}

	m_bDirtyVmf = true;
}

void CLightingEditor::RotateSelectedLights( VMatrix matRotate )
{
	FOR_EACH_VEC( m_hSelectedLights, i )
	{
		def_light_editor_t *pEditorLight = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
		if ( !pEditorLight )
			continue;

		VMatrix matCurrent, matDst;
		matCurrent.SetupMatrixOrgAngles( vec3_origin, pEditorLight->ang );
		MatrixMultiply( matRotate, matCurrent, matDst );
		MatrixToAngles( matDst, pEditorLight->ang );
		normalizeAngles( pEditorLight->ang );

		DeferredShadowCache_OnLightRemoved( pEditorLight );
		pEditorLight->MakeDirtyXForms();

		if ( pEditorLight->pWorldLight != NULL )
		{
			pEditorLight->pWorldLight->ang = pEditorLight->ang;
			DeferredShadowCache_OnLightRemoved( pEditorLight->pWorldLight );
			pEditorLight->pWorldLight->MakeDirtyXForms();
		}
	}

	if ( GetNumSelected() >= 2 )
	{
		const Vector center = GetSelectionCenter();
		FOR_EACH_VEC( m_hSelectedLights, i )
		{
			def_light_editor_t *pEditorLight = static_cast<def_light_editor_t*>( m_hSelectedLights[i] );
			if ( !pEditorLight )
				continue;

			const Vector delta = pEditorLight->pos - center;
			VMatrix matCurrent, matDst;
			matCurrent.SetupMatrixOrgAngles( delta, vec3_angle );
			MatrixMultiply( matRotate, matCurrent, matDst );

			pEditorLight->pos += ( matDst.GetTranslation() - delta );
			pEditorLight->ClearReachBounds();
			pEditorLight->MakeDirtyAll();

			if ( pEditorLight->pWorldLight != NULL )
			{
				pEditorLight->pWorldLight->pos = pEditorLight->pos;
				pEditorLight->pWorldLight->ClearReachBounds();
				pEditorLight->pWorldLight->MakeDirtyAll();
			}
		}
	}

	m_bDirtyVmf = true;
}

void CLightingEditor::ApplyLightStateToKV( lightData_Global_t state )
{
	if ( m_pKVGlobalLight == NULL )
		return;

	char tmp[256] = { 0 };

	vecToStringCol( state.diff.AsVector3D(), tmp, sizeof( tmp ) );
	m_pKVGlobalLight->SetString( GetLightParamName( LPARAM_DIFFUSE ), tmp );

	vecToStringCol( state.ambh.AsVector3D(), tmp, sizeof( tmp ) );
	m_pKVGlobalLight->SetString( GetLightParamName( LPARAM_AMBIENT_HIGH ), tmp );

	vecToStringCol( state.ambl.AsVector3D(), tmp, sizeof( tmp ) );
	m_pKVGlobalLight->SetString( GetLightParamName( LPARAM_AMBIENT_LOW ), tmp );

	QAngle ang;
	VectorAngles( -state.vecLight.AsVector3D(), ang );
	normalizeAngles( ang );
	m_pKVGlobalLight->SetString( GetLightParamName( LPARAM_ANGLES ), VarArgs( "%.2f %.2f %.2f", XYZ( ang ) ) );

	// Preserve DEFLIGHTGLOBAL_TRANSITION_FADE bit if already present on the entity KV.
	int flags = m_pKVGlobalLight->GetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), 0 ) & DEFLIGHTGLOBAL_TRANSITION_FADE;
	if ( state.bEnabled )
		flags |= DEFLIGHTGLOBAL_ENABLED;
	if ( state.bShadow )
		flags |= DEFLIGHTGLOBAL_SHADOW_ENABLED;

	m_pKVGlobalLight->SetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), flags );
}

// Owns m_pKVGlobalLight independently (NEVER injects a duplicate entity into any VMF KeyValues tree).
KeyValues *CLightingEditor::EnsureKVGlobalLight()
{
	if ( m_pKVGlobalLight != NULL )
		return m_pKVGlobalLight;

	m_pKVGlobalLight = new KeyValues( "entity" );
	m_pKVGlobalLight->SetString( "classname", "light_deferred_global" );

	// If a VMF is loaded, seed existing extra flags (such as DEFLIGHTGLOBAL_TRANSITION_FADE / fadetime).
	if ( m_szCurrentVmf[0] != '\0' )
	{
		CUtlBuffer raw;
		if ( ReadWholeFileBinary( m_szCurrentVmf, raw ) )
		{
			CUtlVector< VmfEntitySpan_t > entities;
			ScanTopLevelVmfEntities( static_cast<const char*>( raw.Base() ), raw.TellPut(), entities );
			FOR_EACH_VEC( entities, e )
			{
				KeyValues *pEnt = ParseEntityDepth1Keys( static_cast<const char*>( raw.Base() ), entities[e] );
				if ( !Q_stricmp( pEnt->GetString( "classname" ), "light_deferred_global" ) )
				{
					m_pKVGlobalLight->SetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), pEnt->GetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), 0 ) );
					const char *pszFade = pEnt->GetString( "fadetime", "" );
					if ( pszFade[0] != '\0' )
						m_pKVGlobalLight->SetString( "fadetime", pszFade );
					pEnt->deleteThis();
					break;
				}
				pEnt->deleteThis();
			}
		}
	}

	CDeferredLightGlobal *pGlobal = GetGlobalLight();
	if ( pGlobal != NULL )
		m_EditorGlobalState = pGlobal->GetState();
	else
		m_EditorGlobalState = lightData_Global_t();

	ApplyLightStateToKV( m_EditorGlobalState );
	return m_pKVGlobalLight;
}

void CLightingEditor::ApplyKVToGlobalLight( KeyValues *pKVChanges )
{
	EnsureKVGlobalLight();
	if ( m_pKVGlobalLight == NULL )
		return;

	if ( pKVChanges && pKVChanges != m_pKVGlobalLight )
	{
		for ( KeyValues *pValue = pKVChanges->GetFirstValue(); pValue; pValue = pValue->GetNextValue() )
		{
			m_pKVGlobalLight->SetString( pValue->GetName(), pValue->GetString() );
		}
	}

	m_bGlobalLightEdited = true;
	m_bDirtyVmf = true;

	// Guard against forward mode (-nodeferred) where view is NOT CDeferredViewRender!
	if ( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() && view != NULL )
	{
		CDeferredViewRender *pDefView = static_cast< CDeferredViewRender* >( view );
		pDefView->ResetCascadeDelay();
	}
	else if ( ForwardPlus_IsEnabled() )
	{
		ForwardPlus_ForceCSMRebuild();
	}

	const int iFlags = m_pKVGlobalLight->GetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), 1 );
	m_EditorGlobalState.bEnabled = ( iFlags & DEFLIGHTGLOBAL_ENABLED ) != 0;
	m_EditorGlobalState.bShadow = ( iFlags & DEFLIGHTGLOBAL_SHADOW_ENABLED ) != 0;

	QAngle lightAng;
	UTIL_StringToVector( lightAng.Base(), m_pKVGlobalLight->GetString( GetLightParamName( LPARAM_ANGLES ), "45 0 0" ) );
	lightAng.x = clamp( lightAng.x, -90.0f, 90.0f );
	AngleVectors( lightAng, &m_EditorGlobalState.vecLight.AsVector3D() );
	m_EditorGlobalState.vecLight.AsVector3D() *= -1.0f;

	m_EditorGlobalState.diff.AsVector3D() = stringColToVec( m_pKVGlobalLight->GetString( GetLightParamName( LPARAM_DIFFUSE ), "255 255 255 255" ) );
	m_EditorGlobalState.ambl.AsVector3D() = stringColToVec( m_pKVGlobalLight->GetString( GetLightParamName( LPARAM_AMBIENT_LOW ), "0 0 0 0" ) );
	m_EditorGlobalState.ambh.AsVector3D() = stringColToVec( m_pKVGlobalLight->GetString( GetLightParamName( LPARAM_AMBIENT_HIGH ), "0 0 0 0" ) );
}

void CLightingEditor::ApplySpawnflagBitToGlobalLight( int iBit, bool bSet )
{
	EnsureKVGlobalLight();
	if ( !m_pKVGlobalLight )
		return;

	int iFlags = m_pKVGlobalLight->GetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), DEFLIGHTGLOBAL_ENABLED );
	if ( bSet )
		iFlags |= iBit;
	else
		iFlags &= ~iBit;
	m_pKVGlobalLight->SetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), iFlags );
	ApplyKVToGlobalLight( NULL );
}

KeyValues *CLightingEditor::GetKVGlobalLight()
{
	return m_pKVGlobalLight;
}

const lightData_Global_t &CLightingEditor::GetGlobalState()
{
	return m_EditorGlobalState;
}

// ---------------------------------------------------------------------------
// Undo / Redo system
// ---------------------------------------------------------------------------
CLightingEditor::UndoStep_t *CLightingEditor::CaptureSnapshot( const char *pszDesc ) const
{
	UndoStep_t *pStep = new UndoStep_t();
	Q_strncpy( pStep->szDesc, pszDesc ? pszDesc : "Edit", sizeof( pStep->szDesc ) );
	pStep->szDesc[sizeof( pStep->szDesc ) - 1] = '\0';

	pStep->lights.EnsureCapacity( m_hEditorLights.Count() );
	FOR_EACH_VEC( m_hEditorLights, i )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( m_hEditorLights[i] );
		if ( !pE )
			continue;

		KeyValues *pKV = pE->AllocateAsKeyValues();
		pKV->SetInt( "id", pE->iEditorId );
		pKV->SetString( "__orig_pos", VarArgs( "%.4f %.4f %.4f", XYZ( pE->vecOriginalPos ) ) );
		pKV->SetInt( "__has_orig_pos", pE->bHasOriginalPos ? 1 : 0 );
		pKV->SetString( GetLightParamName( LPARAM_COOKIETEX ), ( pE->bHasValidCookie && pE->HasCookie() ) ? GetCookieNameForLight( pE ) : "" );
		pStep->lights.AddToTail( pKV );

		if ( m_hSelectedLights.HasElement( pE ) )
			pStep->selectedIndices.AddToTail( pStep->lights.Count() - 1 );
	}
	return pStep;
}

void CLightingEditor::RestoreSnapshot( const UndoStep_t *pStep )
{
	if ( !pStep )
		return;

	// Save existing external source/world light associations by iEditorId or original pos where possible.
	CLightingManager *pMgr = GetLightingManager();

	FlushEditorLights( false );

	FOR_EACH_VEC( pStep->lights, i )
	{
		KeyValues *pKV = pStep->lights[i];
		if ( !pKV )
			continue;

		def_light_editor_t *pLight = new def_light_editor_t();
		pLight->ApplyKeyValueProperties( pKV );
		const char *pszCookie = pKV->GetString( GetLightParamName( LPARAM_COOKIETEX ), "" );
		if ( pszCookie[0] == '\0' )
			ClearEditorLightCookie( pLight, false );
		else
			SyncCookieValidityFromKV( pLight, pKV );
		pLight->iEditorId = pKV->GetInt( "id", -1 );
		pLight->bHasOriginalPos = ( pKV->GetInt( "__has_orig_pos", 0 ) != 0 );
		if ( pLight->bHasOriginalPos )
			UTIL_StringToVector( pLight->vecOriginalPos.Base(), pKV->GetString( "__orig_pos", "0 0 0" ) );
		else
			pLight->vecOriginalPos = pLight->pos;
		pLight->ClearReachBounds();
		pLight->MakeDirtyAll();
		m_hEditorLights.AddToTail( pLight );
	}

	if ( m_bLightsActive && pMgr != NULL )
		ApplyEditorLightsToWorld( true );

	ClearSelection();
	FOR_EACH_VEC( pStep->selectedIndices, s )
	{
		const int idx = pStep->selectedIndices[s];
		if ( idx >= 0 && idx < m_hEditorLights.Count() )
			AddLightToSelection( m_hEditorLights[idx] );
	}
}

void CLightingEditor::PushUndoState( const char *pszDesc )
{
	if ( m_bInContinuousEdit )
		return;

	m_hRedoStack.PurgeAndDeleteElements();
	if ( m_hUndoStack.Count() >= DEFLIGHT_EDITOR_MAX_UNDO )
	{
		delete m_hUndoStack[0];
		m_hUndoStack.Remove( 0 );
	}
	m_hUndoStack.AddToTail( CaptureSnapshot( pszDesc ) );
}

void CLightingEditor::BeginContinuousEdit( const char *pszDesc )
{
	if ( m_bInContinuousEdit )
		return;
	PushUndoState( pszDesc );
	m_bInContinuousEdit = true;
}

void CLightingEditor::EndContinuousEdit()
{
	m_bInContinuousEdit = false;
}

bool CLightingEditor::Undo()
{
	m_bInContinuousEdit = false;
	if ( m_hUndoStack.Count() == 0 )
	{
		SetStatusMessage( "Nothing to undo" );
		return false;
	}

	UndoStep_t *pPrev = m_hUndoStack.Tail();
	m_hUndoStack.Remove( m_hUndoStack.Count() - 1 );

	m_hRedoStack.AddToTail( CaptureSnapshot( pPrev->szDesc ) );
	RestoreSnapshot( pPrev );

	SetStatusMessage( "Undo: %s (%d left)", pPrev->szDesc, m_hUndoStack.Count() );
	delete pPrev;
	m_bDirtyVmf = true;
	return true;
}

bool CLightingEditor::Redo()
{
	m_bInContinuousEdit = false;
	if ( m_hRedoStack.Count() == 0 )
	{
		SetStatusMessage( "Nothing to redo" );
		return false;
	}

	UndoStep_t *pNext = m_hRedoStack.Tail();
	m_hRedoStack.Remove( m_hRedoStack.Count() - 1 );

	m_hUndoStack.AddToTail( CaptureSnapshot( pNext->szDesc ) );
	RestoreSnapshot( pNext );

	SetStatusMessage( "Redo: %s (%d left)", pNext->szDesc, m_hRedoStack.Count() );
	delete pNext;
	m_bDirtyVmf = true;
	return true;
}

bool CLightingEditor::CancelAndRevertLastUndo()
{
	m_bInContinuousEdit = false;
	if ( m_hUndoStack.Count() == 0 )
		return false;

	UndoStep_t *pPrev = m_hUndoStack.Tail();
	m_hUndoStack.Remove( m_hUndoStack.Count() - 1 );
	RestoreSnapshot( pPrev );
	SetStatusMessage( "Cancelled: %s", pPrev->szDesc );
	delete pPrev;
	return true;
}

void CLightingEditor::ClearUndoHistory()
{
	m_bInContinuousEdit = false;
	m_hUndoStack.PurgeAndDeleteElements();
	m_hRedoStack.PurgeAndDeleteElements();
}

// ---------------------------------------------------------------------------
// Status message & diagnostic dump
// ---------------------------------------------------------------------------
void CLightingEditor::SetStatusMessage( const char *pszFmt, ... )
{
	if ( !pszFmt )
	{
		m_szStatusMsg[0] = '\0';
		return;
	}
	va_list args;
	va_start( args, pszFmt );
	Q_vsnprintf( m_szStatusMsg, sizeof( m_szStatusMsg ), pszFmt, args );
	va_end( args );
	m_szStatusMsg[sizeof( m_szStatusMsg ) - 1] = '\0';
	m_flStatusMsgTime = gpGlobals ? gpGlobals->realtime : 0.0f;
}

const char *CLightingEditor::GetStatusMessage( float *pflAgeOut ) const
{
	if ( pflAgeOut )
		*pflAgeOut = ( gpGlobals ? gpGlobals->realtime : 0.0f ) - m_flStatusMsgTime;
	return m_szStatusMsg;
}

void CLightingEditor::DumpEditorState() const
{
	Msg( "[LightEditor] active=%d lightsActive=%d total=%d selected=%d undo=%d redo=%d snap=%d angSnap=%.0f debug=%d dirty=%d vmf='%s'\n",
		m_bActive ? 1 : 0,
		m_bLightsActive ? 1 : 0,
		m_hEditorLights.Count(),
		m_hSelectedLights.Count(),
		m_hUndoStack.Count(),
		m_hRedoStack.Count(),
		m_iGridSnap,
		m_flAngleSnap,
		(int)m_iDebugMode,
		m_bDirtyVmf ? 1 : 0,
		m_szCurrentVmf );

	FOR_EACH_VEC( m_hEditorLights, i )
	{
		const def_light_editor_t *pE = static_cast<const def_light_editor_t*>( m_hEditorLights[i] );
		if ( !pE )
			continue;

		const bool bSel = m_hSelectedLights.HasElement( const_cast<def_light_editor_t*>( pE ) );
		const float flInDeg = (float)SPOT_RAD_TO_DEGREE( clamp( pE->flSpotCone_Inner, -1.0f, 1.0f ) );
		const float flOutDeg = (float)SPOT_RAD_TO_DEGREE( clamp( pE->flSpotCone_Outer, -1.0f, 1.0f ) );
		const char *pszCookie = pE->HasCookie() ? GetCookieNameForLight( pE ) : "";
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
		const int iSamples = pE->iVolumeSamples;
#else
		const int iSamples = 0;
#endif
		Msg( "  [%d]%s id=%d type=%s pos=(%.1f %.1f %.1f) ang=(%.1f %.1f %.1f) r=%.1f pwr=%.2f cone=(%.1f/%.1f) flags=0x%x(en=%d sh=%d ck=%d vol=%d st=%d) sdist=%u/%u vsamp=%d cookie='%s'\n",
			i,
			bSel ? "*" : " ",
			pE->iEditorId,
			pE->IsPoint() ? "point" : "spot",
			XYZ( pE->pos ),
			XYZ( pE->ang ),
			pE->flRadius,
			pE->flFalloffPower,
			flInDeg, flOutDeg,
			(unsigned int)( pE->iFlags & kLightConfigFlagMask ),
			( pE->iFlags & DEFLIGHT_ENABLED ) ? 1 : 0,
			( pE->iFlags & DEFLIGHT_SHADOW_ENABLED ) ? 1 : 0,
			( pE->iFlags & DEFLIGHT_COOKIE_ENABLED ) ? 1 : 0,
			( pE->iFlags & DEFLIGHT_VOLUMETRICS_ENABLED ) ? 1 : 0,
			( pE->iFlags & DEFLIGHT_LIGHTSTYLE_ENABLED ) ? 1 : 0,
			(unsigned int)pE->iShadow_Dist,
			(unsigned int)pE->iShadow_Range,
			iSamples,
			pszCookie );
	}
}
