// Build with a C++17 compiler. This tool makes the native DX9 volume
// without requiring the game, Steam or any external texture tool.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../../../game/shared/weather/meridian_cloud_noise.h"

int main( int argc, char **argv )
{
	if ( argc < 2 || argc > 3 )
	{
		std::fprintf( stderr, "usage: meridian_volume <path.vtf> [64|128]\n" );
		return 2;
	}
	const unsigned int n = argc == 3 ? std::atoi( argv[2] ) : 64;
	if ( n != 64 && n != 128 )
	{
		std::fprintf( stderr, "Expected 64 or 128 voxels per axis\n" );
		return 2;
	}
	// PC VTF 7.2. Use explicit byte offsets to avoid compiler-specific
	// alignment at reflectivity and the 16-bit depth field.
	std::array<unsigned char, 80> hdr{};
	auto put = [&]( int at, unsigned int v, int bytes = 4 ) {
		for ( int i = 0; i < bytes; ++i ) hdr[at + i] = ( v >> ( 8 * i ) ) & 255u;
	};
	std::memcpy( hdr.data(), "VTF", 4 );
	put( 4, 7 );
	put( 8, 2 );
	put( 12, sizeof hdr );
	put( 16, n, 2 );
	put( 18, n, 2 );
	put( 20, 0x2300 ); // NOMIP, NOLOD, EIGHTBITALPHA
	put( 24, 1, 2 );
	put( 48, 0x3f800000 ); // bump scale
	put( 52, 12 ); // IMAGE_FORMAT_BGRA8888
	put( 56, 1, 1 );
	put( 57, 0xffffffff ); // no thumbnail
	put( 63, n, 2 );
	std::FILE *fp = std::fopen( argv[1], "wb" );
	if ( !fp )
	{
		std::perror( argv[1] );
		return 1;
	}
	bool ok = std::fwrite( hdr.data(), 1, sizeof hdr, fp ) == sizeof hdr;
	const float dv = 1.0f / n;
	unsigned char row[128 * 4];
	for ( unsigned int z = 0; ok && z < n; ++z )
		for ( unsigned int y = 0; ok && y < n; ++y )
		{
			for ( unsigned int x = 0; x < n; ++x )
			{
				const auto v = MeridianNoise::Cloud( x * dv, y * dv, z * dv );
				row[4*x+0] = v.fine;
				row[4*x+1] = v.billow;
				row[4*x+2] = v.base;
				row[4*x+3] = v.turbulence;
			}
			ok = std::fwrite( row, 4, n, fp ) == n;
		}
	if ( std::fclose( fp ) != 0 || !ok )
	{
		std::fprintf( stderr, "Write failed: %s\n", argv[1] );
		return 1;
	}
	std::printf( "Generated %u^3 BGRA8 cloud volume\n", n );
	return 0;
}
