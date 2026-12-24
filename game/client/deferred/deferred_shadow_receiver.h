#pragma once

// A directional shadow can be visible even when its caster is behind the
// camera. Reject it only if no ray from its bounds, travelling away from
// the light, can reach the receiver frustum. The planes are the main
// camera's, never those of a reflected view or the orthographic shadow.
class CDeferredShadowReceivers
{
public:
	void Setup( const Vector &origin, const Vector &forward, const Vector &right, const Vector &up,
		const Vector &toLight, float tanX, float tanY, float guardDegrees, float padding )
	{
		m_vecOrigin = origin;
		m_flPadding = padding;
		const float x = tanf( Min( atanf( tanX ) + DEG2RAD( guardDegrees ), DEG2RAD( 89.0f ) ) );
		const float y = tanf( Min( atanf( tanY ) + DEG2RAD( guardDegrees ), DEG2RAD( 89.0f ) ) );
		InitPlane( 0, forward, toLight );
		InitPlane( 1, forward * x + right, toLight );
		InitPlane( 2, forward * x - right, toLight );
		InitPlane( 3, forward * y + up, toLight );
		InitPlane( 4, forward * y - up, toLight );
	}

	bool Cull( const Vector &mins, const Vector &maxs ) const
	{
		const Vector center = ( mins + maxs ) * 0.5f - m_vecOrigin;
		const Vector half = ( maxs - mins ) * 0.5f;
		// Each half-space conservatively widens by the AABB's support
		// radius plus a guard for the shadow filter and staggered updates.
		float enter = 0.0f;
		float leave = FLT_MAX;
		for ( int i = 0; i < ARRAYSIZE( m_planes ); ++i )
		{
			const Plane_t &p = m_planes[i];
			const float d = DotProduct( p.n, center ) + DotProduct( p.absN, half ) + m_flPadding;
			if ( p.invSlope > 0.0f )
				leave = Min( leave, d * p.invSlope );
			else if ( p.invSlope < 0.0f )
				enter = Max( enter, d * p.invSlope );
			else if ( d < 0.0f )
				return true;
			if ( leave < enter )
				return true;
		}
		return false;
	}

private:
	struct Plane_t
	{
		Vector n, absN;
		float invSlope;
	};
	Vector m_vecOrigin;
	float m_flPadding;
	Plane_t m_planes[5];

	void InitPlane( int i, const Vector &n, const Vector &toLight )
	{
		Plane_t &p = m_planes[i];
		p.n = n;
		VectorNormalize( p.n );
		p.absN.Init( fabsf( p.n.x ), fabsf( p.n.y ), fabsf( p.n.z ) );
		const float slope = DotProduct( p.n, toLight );
		p.invSlope = fabsf( slope ) > 1e-6f ? 1.0f / slope : 0.0f;
	}
};
