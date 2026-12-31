#ifndef HL2RPM_WEATHER_IMPACTS_H
#define HL2RPM_WEATHER_IMPACTS_H

#include <algorithm>

// A brush trace stops one collision epsilon in front of its plane.
// Reject births in that skin. A moving panel can also catch a live
// particle that was inside the skin, but not one already below it.
inline bool PrecipBirthCovered( float z, float top )
{
	return z <= top;
}

inline bool PrecipStrikesCover( float fromZ, float toZ, float top, float epsilon )
{
	return toZ <= top && fromZ > toZ && fromZ >= top - epsilon;
}

// A high drop can be emitted before one that lands at our feet.
// Both operators use the parent collection clock, including paused
// frames. A missed splash expires instead of catching up in a burst.
template <typename Point, int Capacity>
class CWeatherImpacts
{
	struct Impact
	{
		float time;
		Point position;
	};
	struct Earlier
	{
		bool operator()( const Impact &a, const Impact &b ) const { return a.time > b.time; }
	};

	Impact m_Pending[Capacity];
	int m_Count;

public:
	CWeatherImpacts() : m_Count( 0 ) {}

	void Clear() { m_Count = 0; }

	bool Schedule( float time, const Point &position )
	{
		if ( m_Count == Capacity )
			return false;
		m_Pending[m_Count].time = time;
		m_Pending[m_Count].position = position;
		++m_Count;
		std::push_heap( m_Pending, m_Pending + m_Count, Earlier() );
		return true;
	}

	bool Take( float now, float maxAge, Point &position, float &age )
	{
		while ( m_Count && m_Pending[0].time <= now )
		{
			std::pop_heap( m_Pending, m_Pending + m_Count, Earlier() );
			const Impact &next = m_Pending[--m_Count];
			age = now - next.time;
			if ( age <= maxAge )
			{
				position = next.position;
				return true;
			}
		}
		return false;
	}
};

#endif
