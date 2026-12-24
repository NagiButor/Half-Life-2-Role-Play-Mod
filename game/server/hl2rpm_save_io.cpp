// Native file publication is isolated from Source headers and its filesystem
// locks. All files live under the active mod's SAVE directory, even if another
// mounted mod contains a save with the same name. This also allows background
// writes to finish while the main thread is loading a different map.
#include "hl2rpm_save_io.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <string.h>

namespace
{
bool ValidSlot( const char *p )
{
	if ( !p || !p[0] )
		return false;
	for ( unsigned i = 0; p[i]; ++i )
	{
		const char c = p[i];
		if ( i >= 127 || !( ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'z' ) ||
			( c >= 'A' && c <= 'Z' ) || c == '-' || c == '_' ) )
			return false;
	}
	return true;
}

bool GameRoot( const char *path, wchar_t *out, int size )
{
	if ( !path || !path[0] || !MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, size ) )
		return false;
	for ( wchar_t *p = out; *p; ++p )
		if ( *p == L'/' ) *p = L'\\';
	const size_t n = wcslen( out );
	if ( n < 4 || !( ( out[1] == L':' && out[2] == L'\\' ) ||
		( out[0] == L'\\' && out[1] == L'\\' ) ) )
		return false;
	if ( out[n-1] == L'\\' )
		out[n-1] = 0;
	return true;
}

// A unique same-directory staging file. Never truncate the active save, even
// on an interrupted write, a short write, a full volume or an open reader.
class StagedFile
{
public:
	StagedFile() : owned( false ) { path[0] = 0; }
	~StagedFile() { if ( owned ) DeleteFileW( path ); }

	DWORD Create( const wchar_t *dir )
	{
		owned = GetTempFileNameW( dir, L"rpm", 0, path ) != 0;
		return owned ? ERROR_SUCCESS : GetLastError();
	}

	// The active data file is immutable. Link its current generation
	// before replacing it, keeping the previous bytes without copying
	// a large world twice. Non-NTFS shares can fall back to CopyFile.
	bool TryLink( const wchar_t *dir, const wchar_t *src )
	{
		if ( wcslen( dir ) + 32 >= MAX_PATH )
			return false;
		const DWORD attr = GetFileAttributesW( src );
		if ( attr == INVALID_FILE_ATTRIBUTES || ( attr & ( FILE_ATTRIBUTE_REPARSE_POINT |
			FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_ENCRYPTED ) ) )
			return false;
		// CreateHardLink never replaces an existing destination. Only a
		// successful call gives this object ownership of the temporary name.
		swprintf_s( path, L"%ls\\rpm%08lx%08lx.rot", dir, GetCurrentProcessId(), GetTickCount() );
		owned = CreateHardLinkW( path, src, NULL ) != FALSE;
		return owned;
	}

	DWORD Publish( const wchar_t *dst )
	{
		if ( !MoveFileExW( path, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ) )
			return GetLastError();
		owned = false;
		return ERROR_SUCCESS;
	}

	wchar_t path[MAX_PATH];
private:
	bool owned;
};

// Check for a non-sharing reader before rotating anything. This also deals
// with an antivirus or save browser holding the active file during publication.
DWORD CheckReplaceable( const wchar_t *path, bool optional )
{
	const DWORD attrs = GetFileAttributesW( path );
	if ( attrs == INVALID_FILE_ATTRIBUTES )
	{
		const DWORD err = GetLastError();
		return ( optional && err == ERROR_FILE_NOT_FOUND ) ? ERROR_SUCCESS : err;
	}
	if ( attrs & ( FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY ) )
		return ERROR_ACCESS_DENIED;
	HANDLE f = CreateFileW( path, DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
	if ( f == INVALID_HANDLE_VALUE ) return GetLastError();
	CloseHandle( f );
	return ERROR_SUCCESS;
}

// Stage every previously active file first. Do not rotate the data slot if
// an optional sidecar could not be copied. The primary remains live throughout.
class PreviousFile
{
public:
	DWORD Stage( const wchar_t *dir, const wchar_t *stem, const wchar_t *suffix, bool optional )
	{
		wchar_t src[MAX_PATH];
		swprintf_s( src, L"%ls%ls", stem, suffix );
		swprintf_s( dst, L"%ls01%ls", stem, suffix );
		DWORD result = CheckReplaceable( dst, true );
		if ( result ) return result;
		if ( GetFileAttributesW( src ) == INVALID_FILE_ATTRIBUTES )
		{
			result = GetLastError();
			if ( result != ERROR_FILE_NOT_FOUND || !optional )
				return result;
			// Do not attach an older image or physics replay to this backup.
			missing = true;
			return ERROR_SUCCESS;
		}
		missing = false;
		// Screenshots and particle data may be written in place by the
		// client. They must have their own independent bytes.
		if ( !optional && !wcscmp( suffix, L".rpmsav" ) && copy.TryLink( dir, src ) )
			return ERROR_SUCCESS;
		result = copy.Create( dir );
		if ( result ) return result;
		if ( !CopyFileW( src, copy.path, FALSE ) ) return GetLastError();
		if ( !SetFileAttributesW( copy.path, FILE_ATTRIBUTE_NORMAL ) ) return GetLastError();
		return ERROR_SUCCESS;
	}

	DWORD Publish()
	{
		if ( !missing ) return copy.Publish( dst );
		if ( !DeleteFileW( dst ) && GetLastError() != ERROR_FILE_NOT_FOUND )
			return GetLastError();
		return ERROR_SUCCESS;
	}

private:
	StagedFile copy;
	bool missing;
	wchar_t dst[MAX_PATH];
};

DWORD WriteBlock( HANDLE file, const void *src, unsigned count )
{
	DWORD written = 0;
	if ( !WriteFile( file, src, count, &written, NULL ) )
		return GetLastError();
	return written == count ? ERROR_SUCCESS : ERROR_WRITE_FAULT;
}
}

unsigned long RPMWriteSnapshot( const char *gameDir, const char *slot, bool rotate,
	const void *header, unsigned headerBytes, const RPMSaveBlock *blocks, unsigned count, bool promote )
{
	wchar_t root[MAX_PATH], dir[MAX_PATH], stem[MAX_PATH], finalName[MAX_PATH];
	if ( !header || !blocks || !headerBytes || !count ||
		 !ValidSlot( slot ) || !GameRoot( gameDir, root, MAX_PATH ) )
		return ERROR_INVALID_PARAMETER;
	// Bound the longest filename (including a rotated shell replay). Avoid
	// triggering a CRT invalid-parameter handler with a long game path.
	for ( unsigned i = 0; i < count; ++i )
		if ( !blocks[i].data || !blocks[i].bytes ) return ERROR_INVALID_PARAMETER;
	if ( wcslen( root ) + strlen( slot ) + 24 >= MAX_PATH || ( promote && wcslen( root ) + 34 >= MAX_PATH ) )
		return ERROR_FILENAME_EXCED_RANGE;
	swprintf_s( dir, L"%ls\\SAVE", root );
	swprintf_s( stem, L"%ls\\%hs", dir, slot );
	swprintf_s( finalName, L"%ls.rpmsav", stem );

	StagedFile pending;
	DWORD result = pending.Create( dir );
	if ( result ) return result;
	HANDLE f = CreateFileW( pending.path, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING,
		FILE_ATTRIBUTE_NORMAL, NULL );
	if ( f == INVALID_HANDLE_VALUE )
		return GetLastError();
	result = WriteBlock( f, header, headerBytes );
	for ( unsigned i = 0; !result && i < count; ++i )
		result = WriteBlock( f, blocks[i].data, blocks[i].bytes );
	if ( !result && !FlushFileBuffers( f ) ) result = GetLastError();
	if ( !CloseHandle( f ) && !result ) result = GetLastError();
	if ( result ) return result;

	const DWORD attrs = GetFileAttributesW( finalName );
	if ( attrs == INVALID_FILE_ATTRIBUTES && GetLastError() != ERROR_FILE_NOT_FOUND )
		return GetLastError();
	if ( rotate && attrs != INVALID_FILE_ATTRIBUTES )
	{
		result = CheckReplaceable( finalName, false );
		PreviousFile slotBackup, image, shells;
		if ( !result ) result = slotBackup.Stage( dir, stem, L".rpmsav", false );
		if ( !result ) result = image.Stage( dir, stem, L".tga", true );
		if ( !result ) result = shells.Stage( dir, stem, L".rpmshells", true );
		if ( !result ) result = image.Publish();
		if ( !result ) result = shells.Publish();
		if ( !result ) result = slotBackup.Publish();
		if ( result ) return result;
	}
	result = pending.Publish( finalName );
	if ( !result && promote )
	{
		wchar_t old[MAX_PATH];
		swprintf_s( old, L"%ls\\autosavedangerous.rpmsav", dir );
		// Only remove the temporary checkpoint once the new file is live.
		DeleteFileW( old );
	}
	return result;
}
