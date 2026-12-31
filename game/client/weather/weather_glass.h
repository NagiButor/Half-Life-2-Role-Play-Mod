#ifndef HL2RPM_RAIN_GLASS_H
#define HL2RPM_RAIN_GLASS_H

#include <cmath>

// Local wetness uses a second, sparse set of occluders. Keep the top
// surface in Source units. Pixel centres correspond to (i+0.5, j+0.5).
// The projection is orthographic. Linear interpolation of Z is exact
// inside a sloping triangle and independent of its winding.
namespace RainGlass
{
	struct Vertex
	{
		float x, y, z;
	};

	inline bool Rasterize( float *height, int size, Vertex a, Vertex b, Vertex c )
	{
		const float bx = b.x - a.x, by = b.y - a.y;
		const float cx = c.x - a.x, cy = c.y - a.y;
		const float det = bx * cy - cx * by;
		if ( !( fabsf( det ) > 1e-5f ) )
			return false;
		const int x0 = (int)ceilf( fmaxf( 0, fminf( a.x, fminf( b.x, c.x ) ) - 0.5f ) );
		const int y0 = (int)ceilf( fmaxf( 0, fminf( a.y, fminf( b.y, c.y ) ) - 0.5f ) );
		const int x1 = (int)floorf( fminf( (float)size - 1, fmaxf( a.x, fmaxf( b.x, c.x ) ) - 0.5f ) );
		const int y1 = (int)floorf( fminf( (float)size - 1, fmaxf( a.y, fmaxf( b.y, c.y ) ) - 0.5f ) );
		if ( x0 > x1 || y0 > y1 )
			return false;
		const float invDet = 1.0f / det;
		bool any = false;
		for ( int y = y0; y <= y1; ++y )
		{
			const float dy = y + 0.5f - a.y;
			for ( int x = x0; x <= x1; ++x )
			{
				const float dx = x + 0.5f - a.x;
				const float u = ( dx * cy - dy * cx ) * invDet;
				const float v = ( dy * bx - dx * by ) * invDet;
				if ( u < -1e-5f || v < -1e-5f || u + v > 1.00001f )
					continue;
				float &dst = height[y * size + x];
				const float z = a.z + ( b.z - a.z ) * u + ( c.z - a.z ) * v;
				if ( z > dst )
					dst = z;
				any = true;
			}
		}
		return any;
	}
}
#endif
