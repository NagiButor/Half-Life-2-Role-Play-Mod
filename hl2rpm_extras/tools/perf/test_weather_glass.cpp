#include "../../../game/client/weather/weather_glass.h"
#include <algorithm>
#include <cassert>

int main()
{
	using namespace RainGlass;
	const int n = 32;
	float h[n * n];
	const float empty = -32768;
	std::fill( h, h + n*n, empty );

	// One moving panel. Triangles with opposite windings must share
	// the diagonal without a single dry/wet pinhole.
	for ( int x = -8; x <= n; ++x )
	{
		std::fill( h, h + n*n, empty );
		const float y = static_cast<float>( x );
		Vertex a = {y, 2, 60}, b = {y+8, 2, 60}, c = {y+8, 10, 64}, d = {y, 10, 64};
		Rasterize( h, n, a, b, c );
		Rasterize( h, n, d, c, a );
		for ( int i = 0; i < n*n; ++i )
		{
			const bool hit = i%n >= x && i%n < x+8 && i/n >= 2 && i/n < 10;
			assert( h[i] == ( hit ? 60.0f + 0.5f * ( i/n - 1.5f ) : empty ) );
		}
	}
	assert( !Rasterize( h, n, {0,0,0}, {0,0,200}, {0,31,61} ) );
	assert( !Rasterize( h, n, {-12,-12,1}, {-9,-12,1}, {-8,-8,1} ) );
	assert( Rasterize( h, n, {1,1,-24}, {1,16,-24}, {16,1,-24} ) );
	assert( Rasterize( h, n, {2,2,40}, {12,2,40}, {2,12,40} ) );
	assert( Rasterize( h, n, {2,2,36}, {12,2,36}, {2,12,36} ) );
	assert( h[n+1] == -24 && h[4*n+4] == 40 && h[n*n-1] == empty );
	return 0;
}
