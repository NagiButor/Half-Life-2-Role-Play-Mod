// The DX9 volume and the procedural 2-D fallback use the same seeds,
// range and RGBA channel layout. No game or platform headers required.
#pragma once
#include <math.h>

namespace MeridianNoise
{
	template <typename T>
	inline T Bound( T value, T lo, T hi )
	{
		return value < lo ? lo : value > hi ? hi : value;
	}

	inline float Mix( float u, float lo, float hi ) { return lo + u * ( hi - lo ); }

	// periodic hash / gradient noise
	// ------------------------------------------------------------------
	inline unsigned int Hash3( int x, int y, int z, unsigned int seed )
	{
		unsigned int h = seed;
		h ^= (unsigned int)x * 0x8da6b343u;
		h ^= (unsigned int)y * 0xd8163841u;
		h ^= (unsigned int)z * 0xcb1ab31fu;
		h ^= h >> 13;
		h *= 0x5bd1e995u;
		h ^= h >> 15;
		return h;
	}

	inline int WrapI( int i, int period )
	{
		i %= period;
		return i < 0 ? i + period : i;
	}

	inline float Fade( float t ) { return t * t * t * ( t * ( t * 6.0f - 15.0f ) + 10.0f ); }

	inline float Grad( unsigned int h, float x, float y, float z )
	{
		// 12 gradient directions
		switch ( h % 12 )
		{
		case 0: return  x + y;
		case 1: return -x + y;
		case 2: return  x - y;
		case 3: return -x - y;
		case 4: return  x + z;
		case 5: return -x + z;
		case 6: return  x - z;
		case 7: return -x - z;
		case 8: return  y + z;
		case 9: return -y + z;
		case 10: return y - z;
		default: return -y - z;
		}
	}

	// Perlin noise with integer period in every axis, result roughly -1..1
	inline float PerlinPeriodic( float x, float y, float z, int period, unsigned int seed )
	{
		const int xi = (int)floorf( x ), yi = (int)floorf( y ), zi = (int)floorf( z );
		const float xf = x - xi, yf = y - yi, zf = z - zi;
		const float u = Fade( xf ), v = Fade( yf ), w = Fade( zf );

		float n[8];
		for ( int c = 0; c < 8; c++ )
		{
			const int dx = c & 1, dy = ( c >> 1 ) & 1, dz = ( c >> 2 ) & 1;
			const unsigned int h = Hash3( WrapI( xi + dx, period ), WrapI( yi + dy, period ), WrapI( zi + dz, period ), seed );
			n[c] = Grad( h, xf - dx, yf - dy, zf - dz );
		}
		const float x00 = Mix( u, n[0], n[1] ), x10 = Mix( u, n[2], n[3] );
		const float x01 = Mix( u, n[4], n[5] ), x11 = Mix( u, n[6], n[7] );
		return Mix( w, Mix( v, x00, x10 ), Mix( v, x01, x11 ) );
	}

	// Worley (cellular) noise, periodic: 1 - distance to nearest feature point, 0..1
	inline float WorleyPeriodic( float x, float y, float z, int cells, unsigned int seed )
	{
		const int xi = (int)floorf( x ), yi = (int)floorf( y ), zi = (int)floorf( z );
		float flMinDist = 10.0f;
		for ( int dz = -1; dz <= 1; dz++ )
		for ( int dy = -1; dy <= 1; dy++ )
		for ( int dx = -1; dx <= 1; dx++ )
		{
			const int cx = xi + dx, cy = yi + dy, cz = zi + dz;
			const unsigned int h = Hash3( WrapI( cx, cells ), WrapI( cy, cells ), WrapI( cz, cells ), seed );
			const float px = cx + ( ( h & 0x3FF ) / 1023.0f );
			const float py = cy + ( ( ( h >> 10 ) & 0x3FF ) / 1023.0f );
			const float pz = cz + ( ( ( h >> 20 ) & 0x3FF ) / 1023.0f );
			const float d = ( px - x ) * ( px - x ) + ( py - y ) * ( py - y ) + ( pz - z ) * ( pz - z );
			flMinDist = flMinDist < d ? flMinDist : d;
		}
		return 1.0f - Bound( sqrtf( flMinDist ), 0.0f, 1.0f );
	}

	inline float Remap( float v, float a, float b, float c, float d )
	{
		return c + ( v - a ) / ( b - a ) * ( d - c );
	}

	inline unsigned char ToByte( float f )
	{
		return (unsigned char)Bound( (int)( f * 255.0f + 0.5f ), 0, 255 );
	}

	struct Voxel
	{
		unsigned char base, billow, fine, turbulence;
	};

	inline Voxel Cloud( float fx, float fy, float fz )
	{
		const float p4  = PerlinPeriodic( fx * 4,  fy * 4,  fz * 4,  4,  0x1233u );
		const float p8  = PerlinPeriodic( fx * 8,  fy * 8,  fz * 8,  8,  0x1234u );
		const float p12 = PerlinPeriodic( fx * 12, fy * 12, fz * 12, 12, 0x1235u );
		float flPerlin = ( p4 * 0.55f + p8 * 0.30f + p12 * 0.15f );
		flPerlin = Bound( flPerlin * 1.38f + 0.5f, 0.0f, 1.0f );

		const float w4  = WorleyPeriodic( fx * 4,  fy * 4,  fz * 4,  4,  0xA11u );
		const float w6  = WorleyPeriodic( fx * 6,  fy * 6,  fz * 6,  6,  0xA66u );
		const float w8  = WorleyPeriodic( fx * 8,  fy * 8,  fz * 8,  8,  0xB22u );
		const float w12 = WorleyPeriodic( fx * 12, fy * 12, fz * 12, 12, 0xB88u );

		const float flWorleyBase = w4 * 0.48f + w6 * 0.32f + w8 * 0.20f;
		const float flPwCleft    = Bound( Remap( flPerlin, ( 1.0f - flWorleyBase ) * 0.58f, 1.0f, 0.0f, 1.0f ), 0.0f, 1.0f );
		const float flShapeRaw   = flWorleyBase * 0.58f + flPwCleft * 0.42f;
		const float flShape      = Bound( ( flShapeRaw - 0.18f ) / ( 0.84f - 0.18f ), 0.0f, 1.0f );

		const float flMidRaw    = w4 * 0.52f + w8 * 0.48f;
		const float flFineRaw   = w8 * 0.45f + w12 * 0.55f;
		const float flDetailMid  = Bound( ( flMidRaw  - 0.22f ) / 0.62f, 0.0f, 1.0f );
		const float flDetailFine = Bound( ( flFineRaw - 0.24f ) / 0.60f, 0.0f, 1.0f );

		const float flWispP = PerlinPeriodic( fx * 6, fy * 6, fz * 6, 6, 0xE54u ) * 0.58f
			+ PerlinPeriodic( fx * 12, fy * 12, fz * 12, 12, 0xE56u ) * 0.42f;
		const float flDetailWisp = Bound( ( flWispP * 1.35f + 0.5f ) * 0.65f + w6 * 0.35f, 0.0f, 1.0f );

		const Voxel v = { ToByte( flShape ), ToByte( flDetailMid ), ToByte( flDetailFine ), ToByte( flDetailWisp ) };
		return v;
	}
}
