// Standalone Win32 smoke test. Build outside the game with the command in MERIDIAN.md.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "hl2rpm_save_io.h"
#include <cstdlib>
#define CHECK(x) do { if ( !(x) ) { printf("FAIL line %d: %s\n", __LINE__, #x); return __LINE__; } } while (0)
#include <cstdio>
#include <string>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

static std::string Contents( const fs::path &file )
{
	std::ifstream input( file, std::ios::binary );
	return { std::istreambuf_iterator<char>( input ), std::istreambuf_iterator<char>() };
}

int main()
{
	wchar_t base[MAX_PATH], tmp[MAX_PATH];
	CHECK( GetTempPathW( MAX_PATH, base ) );
	CHECK( GetTempFileNameW( base, L"rpm", 0, tmp ) );
	CHECK( DeleteFileW( tmp ) && CreateDirectoryW( tmp, nullptr ) );
	const fs::path root( tmp );
	const fs::path folder = root / L"Meridian \u0418\u0433\u0440\u0430";
	const fs::path dir = folder / "SAVE";
	fs::create_directories( dir );
	const std::string path = folder.u8string();
	auto save = [&]( const char *slot, const char *bytes, bool promote = false )
	{
		const RPMSaveBlock block = { bytes, (unsigned)strlen( bytes ) };
		return RPMWriteSnapshot( path.c_str(), slot, true, "test", 4, &block, 1, promote );
	};
	const fs::path active = dir / "autosave.rpmsav", backup = dir / "autosave01.rpmsav";
	const fs::path unsafe = dir / "autosavedangerous.rpmsav";
	for ( auto bad : { "", "../escape", "c:\\file", "foo.bar", "qu?ick", "path/quick" } )
		CHECK( save( bad, "invalid" ) == ERROR_INVALID_PARAMETER );
	CHECK( save( std::string( 128, 's' ).c_str(), "invalid" ) != 0 );
	const RPMSaveBlock byte = { ".", 1 };
	CHECK( RPMWriteSnapshot( "relative", "ok", true, ".", 1, &byte, 1, false ) != 0 );
	CHECK( save( "autosave", "first" ) == 0 );
	CHECK( !fs::exists( backup ) );
	std::ofstream( dir / "autosave.tga" ) << "screenshot";
	std::ofstream( dir / "autosave.rpmshells" ) << "casings";
	CHECK( save( "autosave", "second" ) == 0 );
	CHECK( Contents( active ) == "testsecond" && Contents( backup ) == "testfirst" );
	CHECK( Contents( dir / "autosave01.tga" ) == "screenshot" );
	CHECK( Contents( dir / "autosave01.rpmshells" ) == "casings" );
	CHECK( save( "autosavedangerous", "third" ) == 0 );
	for ( DWORD sharing : { 0UL, (DWORD)FILE_SHARE_READ } )
	{
		HANDLE busy = CreateFileW( active.c_str(), GENERIC_READ, sharing, nullptr, OPEN_EXISTING, 0, nullptr );
		CHECK( busy != INVALID_HANDLE_VALUE );
		DWORD result = save( "autosave", "third", true );
		CloseHandle( busy );
		CHECK( result && Contents( active ) == "testsecond" && Contents( unsafe ) == "testthird" );
		CHECK( Contents( backup ) == "testfirst" );
	}
	fs::remove( dir / "autosave.tga" );
	fs::remove( dir / "autosave.rpmshells" );
	CHECK( save( "autosave", "third", true ) == 0 );
	CHECK( Contents( active ) == "testthird" && Contents( backup ) == "testsecond" );
	CHECK( !fs::exists( unsafe ) && !fs::exists( dir / "autosave01.rpmshells" ) && !fs::exists( dir / "autosave01.tga" ) );
	for ( const auto &entry : fs::directory_iterator( dir ) )
		CHECK( entry.path() == active || entry.path() == backup );
	const RPMSaveBlock slices[] = { { "abcd", 2 }, { "\0x", 2 }, { "efg", 3 } };
	auto stream = [&]( const RPMSaveBlock *items, unsigned n ) {
		return RPMWriteSnapshot( path.c_str(), "autosave", true, "test", 4, items, n, false );
	};
	CHECK( stream( slices, 3 ) == 0 );
	CHECK( Contents( active ) == std::string( "testab\0xefg", 11 ) && Contents( backup ) == "testthird" );
	const RPMSaveBlock invalid[] = { slices[0], { nullptr, 3 } };
	CHECK( stream( invalid, 2 ) && stream( nullptr, 0 ) );
	CHECK( Contents( active ) == std::string( "testab\0xefg", 11 ) && Contents( backup ) == "testthird" );
	// Publication must have split the previous data from the live name.
	CHECK( !fs::equivalent( active, backup ) );
	std::ofstream( active, std::ios::binary | std::ios::trunc ) << "changed";
	CHECK( Contents( active ) == "changed" && Contents( backup ) == "testthird" );
	for ( const auto &entry : fs::directory_iterator( dir ) )
		CHECK( entry.path() == active || entry.path() == backup );
	fs::remove( active );
	fs::remove( backup );
	fs::remove( dir );
	fs::remove( folder );
	fs::remove( root );
	printf( "PASS: isolated UTF-8 game, streaming, rotation, sidecars, locked files, promotion, staging cleanup\n" );
}
