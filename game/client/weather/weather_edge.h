#ifndef HL2RPM_WEATHER_EDGE_H
#define HL2RPM_WEATHER_EDGE_H

#include <cmath>

namespace PrecipEdge
{
	enum { WIDTH = 16, STEP = 4, SIDE = WIDTH / STEP, COUNT = SIDE * SIDE };
	// Spread coverage refreshes across frames without letting different
	// consumers disagree on the lifetime of the same column.
	inline bool Fresh( unsigned int h, float age, float lifetime )
	{
		const float scale = 0.75f + ( ( h * 2654435761u ) >> 24 ) * ( 0.5f / 255.0f );
		return age >= 0 && age < scale * lifetime;
	}

	// Sample both sides of a sharp change. A shallow grade does not
	// need extra columns. Do not interpolate unrelated floor levels.
	inline bool Boundary( float a, float b )
	{
		return fabsf( a - b ) > WIDTH;
	}

	inline int Subcell( float x, float y )
	{
		const unsigned int ix = (unsigned int)(int)floorf( x / STEP );
		const unsigned int iy = (unsigned int)(int)floorf( y / STEP );
		return ( ix & ( SIDE - 1 ) ) + SIDE * ( iy & ( SIDE - 1 ) );
	}

	inline float Centre( int cell, int offset )
	{
		return (float)( cell * WIDTH + offset * STEP ) + STEP * 0.5f;
	}
}

#endif
