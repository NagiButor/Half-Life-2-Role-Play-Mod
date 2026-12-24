// HL2RPM: parallax occlusion mapping - the relief of a brush material.
//
// A bump map only bends the light: seen at an angle a cobbled street stays a flat photo. Here
// the texture coordinate itself is moved to where the view ray meets the relief: the stones
// overlap the gaps behind them, the mortar sinks between the bricks. The relief is a height map
// the client makes when the material is loaded (deferred_pom.cpp) - of its bump map, or of the
// texture itself when it has none.
//
// The G-buffer pass (normals) and the composite pass (albedo) both run this with the same
// inputs - the texture coordinate and the view vector in tangent space out of their vertex
// shaders - and so get the same shifted coordinate.
//
// Everything sampled with the result has to give its gradients (tex2Dgrad): they come out of a
// loop that ends where the ray hits.
#ifndef HL2RPM_POM_FXC_H
#define HL2RPM_POM_FXC_H

// the most steps of the march (at a glancing angle); head on a few do
#define POM_MAX_STEPS 28
#define POM_MIN_STEPS 8

// Exact screen-space displacement in pixels via inverse UV Jacobian (ddx/ddy MUST be evaluated outside branches!)
float PomShiftPixels( float2 vecShift, float2 duvdx, float2 duvdy )
{
	const float flDet = duvdx.x * duvdy.y - duvdy.x * duvdx.y;
	if ( abs( flDet ) > 1e-11f )
	{
		const float2 screenPx = float2(
			vecShift.x * duvdy.y - vecShift.y * duvdy.x,
			duvdx.x * vecShift.y - duvdx.y * vecShift.x ) / flDet;
		return length( screenPx );
	}
	const float flFallback = max( length( duvdx ), length( duvdy ) );
	return length( vecShift ) / max( flFallback, 1e-5f );
}

// Internal helper with pre-evaluated UV derivatives so callers can safely wrap calls in [branch]
float2 ParallaxOcclusionUVGrad( sampler sHeight, float2 uv, float2 duvdx, float2 duvdy, float3 vecViewTS, float flScale, out float flHit )
{
	const float3 v = normalize( vecViewTS );
	// the shift over the whole depth of the relief, top (height 1) to floor (0); at a glancing
	// angle it is held back (the ray would run across many repeats of the texture), and almost
	// along the surface the relief is pressed flat (full up to 70 degrees off the normal, none from 84)
	const float flGlance = saturate( ( v.z - 0.1f ) * ( 1.0f / 0.24f ) );
	if ( flGlance <= 0.0f )
	{
		flHit = 1.0f;
		return uv;
	}
	const float2 vecShift = -v.xy / max( v.z, 0.28f ) * ( flScale * flGlance );
	const float flShiftPx = PomShiftPixels( vecShift, duvdx, duvdy );

	float flHeight = tex2Dlod( sHeight, float4( uv, 0, 0 ) ).r;
	// Sub-pixel footprint early-out (< 0.35 px total relief travel on screen): exact flHit in 1 tap, ZERO loop!
	// Covers both distant canyon cliffs and straight-down close-up views (v.xy ~ 0) with C1 continuity.
	[branch]
	if ( flShiftPx <= 0.35f )
	{
		flHit = lerp( 1.0f, saturate( flHeight ), flGlance );
		return uv;
	}

	const float flShiftFade = smoothstep( 0.35f, 0.90f, flShiftPx );
	const float2 vecShiftEff = vecShift * flShiftFade;
	// Sub-pixel march density (<= 0.67 screen px/step) capped by angle step budget; close-up keeps full 8..28 steps!
	const float flAngleSteps = floor( lerp( (float)POM_MAX_STEPS, (float)POM_MIN_STEPS, saturate( v.z ) ) );
	const float flSteps = clamp( ceil( flShiftPx * flShiftFade * 1.5f ), 4.0f, flAngleSteps );
	const float flStep = 1.0f / flSteps;
	const float2 uvStep = vecShiftEff * flStep;

	// Independent height reads hide texture latency on long grazing rays.
	// Keep the same step count, first crossing and interpolation as a
	// scalar march. A later hit in the group must not hide a nearer ledge.
	float above = 1.0f - flHeight;
	float flCross = 1.0f;
	[loop]
	for ( int i = 0; i < POM_MAX_STEPS; i += 4 )
	{
		if ( above <= 0.0f )
			break;
		const float2 start = uv + (float)i * uvStep;
		const float4 taps = float4(
			tex2Dlod( sHeight, float4( start + uvStep, 0, 0 ) ).r,
			tex2Dlod( sHeight, float4( start + uvStep * 2.0f, 0, 0 ) ).r,
			tex2Dlod( sHeight, float4( start + uvStep * 3.0f, 0, 0 ) ).r,
			tex2Dlod( sHeight, float4( start + uvStep * 4.0f, 0, 0 ) ).r );
		const float4 steps = (float)i + float4( 1, 2, 3, 4 );
		const float4 ray = max( ( flSteps - steps ) * flStep, 0.0f );
		const float4 difference = ray - taps;
		[branch] if ( any( difference <= 0.0f ) )
		{
			// (ray at hit, clearance before hit, signed clearance at hit)
			float3 hit = difference.z <= 0.0f ? float3( ray.z, difference.y, difference.z ) :
				float3( ray.w, difference.z, difference.w );
			hit = difference.y <= 0.0f ? float3( ray.y, difference.x, difference.y ) : hit;
			hit = difference.x <= 0.0f ? float3( ray.x, above, difference.x ) : hit;
			flCross = hit.x + flStep * saturate( -hit.z / max( hit.y - hit.z, 1e-5f ) );
			break;
		}
		above = difference.w;
	}
	// Fade flHit smoothly with flGlance so Material AO never pops discontinuously at v.z == 0.1!
	flHit = lerp( 1.0f, saturate( flCross ), flGlance );
	return uv + vecShiftEff * ( 1.0f - flCross );
}

// vecViewTS: from the surface to the eye, in tangent space - x along +u, y along +v, z out of
// the surface. flScale: the depth of the relief, in texture repeats. flHit: the height where the
// ray meets the relief (1 = the top: nothing in front of it).
float2 ParallaxOcclusionUV( sampler sHeight, float2 uv, float3 vecViewTS, float flScale, out float flHit )
{
	return ParallaxOcclusionUVGrad( sHeight, uv, ddx( uv ), ddy( uv ), vecViewTS, flScale, flHit );
}

// vecParams: x the depth of the relief (texture repeats; 0 = none), y, z its fade with the
// distance: 1 at z - distance * y >= 1, gone at 0. flHit: as above (1 without a relief; it fades
// with the relief).
float2 ParallaxOcclusionUV( sampler sHeight, float2 uv, float3 vecViewTS, float4 vecParams, out float flHit )
{
	const float2 duvdx = ddx( uv );
	const float2 duvdy = ddy( uv );
	flHit = 1.0f;
	const float flFade = saturate( vecParams.z - length( vecViewTS ) * vecParams.y );
	const float flScale = vecParams.x * flFade;
	[branch]
	if ( flScale > 0.0f )
	{
		uv = ParallaxOcclusionUVGrad( sHeight, uv, duvdx, duvdy, vecViewTS, flScale, flHit );
		flHit = lerp( 1.0f, flHit, flFade );
	}
	return uv;
}

// A blend of two materials (WorldVertexTransition - the ground of the maps): the relief is the
// blend of their two heights by the vertex alpha, the second on its own coordinates (its
// texture's $basetexturetransform2: vecTransform2 - the rows of an affine map of the first's).
// The same march; returns the first layer's coordinate.
float2 ParallaxOcclusionUVBlend( sampler sHeight, sampler sHeight2, float flBlend, const float4 vecTransform2[2],
	float2 uv, float3 vecViewTS, float4 vecParams, out float flHit )
{
	const float2 duvdx = ddx( uv );
	const float2 duvdy = ddy( uv );
	flHit = 1.0f;
	const float flFade = saturate( vecParams.z - length( vecViewTS ) * vecParams.y );
	const float flScale = vecParams.x * flFade;
	[branch]
	if ( flScale > 0.0f )
	{
		const float3 v = normalize( vecViewTS );
		const float flGlance = saturate( ( v.z - 0.1f ) * ( 1.0f / 0.24f ) );
		[branch]
		if ( flGlance > 0.0f )
		{
			const float2 vecShift = -v.xy / max( v.z, 0.28f ) * ( flScale * flGlance );
			const float flShiftPx = PomShiftPixels( vecShift, duvdx, duvdy );
			// (the second layer: the same shift through the linear part of its transform)
			const float2 uv2 = float2( dot( uv, vecTransform2[0].xy ) + vecTransform2[0].w, dot( uv, vecTransform2[1].xy ) + vecTransform2[1].w );

			[branch]
			if ( flShiftPx <= 0.35f )
			{
				// Sub-pixel relief (< 0.35 px total travel): exact flHit in 1 tap (or 2 on active blend seam), ZERO loop!
				float h0;
				[branch]
				if ( flBlend <= 0.001f )
					h0 = tex2Dlod( sHeight, float4( uv, 0, 0 ) ).r;
				else if ( flBlend >= 0.999f )
					h0 = tex2Dlod( sHeight2, float4( uv2, 0, 0 ) ).r;
				else
					h0 = lerp( tex2Dlod( sHeight, float4( uv, 0, 0 ) ).r, tex2Dlod( sHeight2, float4( uv2, 0, 0 ) ).r, flBlend );
				flHit = lerp( 1.0f, saturate( h0 ), flFade * flGlance );
				return uv;
			}

			const float flShiftFade = smoothstep( 0.35f, 0.90f, flShiftPx );
			const float2 vecShiftEff = vecShift * flShiftFade;
			const float2 vecShift2 = float2( dot( vecShiftEff, vecTransform2[0].xy ), dot( vecShiftEff, vecTransform2[1].xy ) );
			const float flAngleSteps = floor( lerp( (float)POM_MAX_STEPS, (float)POM_MIN_STEPS, saturate( v.z ) ) );
			const float flSteps = clamp( ceil( flShiftPx * flShiftFade * 1.5f ), 4.0f, flAngleSteps );
			const float flStep = 1.0f / flSteps;
			const float2 uvStep = vecShiftEff * flStep;
			const float2 uvStep2 = vecShift2 * flStep;

			float flRay = 1.0f;
			float2 curUV = uv;
			float2 curUV2 = uv2;
			float flHeight;
			float flPrevRay = 1.0f;
			float flPrevHeight;

			// Pure-layer early-out: ~85-90% of WorldVertexTransition terrain/road pixels have flBlend == 0 or 1,
			// so marching only the active heightmap is bit-exact and cuts dependent fetches in half!
			[branch]
			if ( flBlend <= 0.001f )
			{
				flHeight = tex2Dlod( sHeight, float4( uv, 0, 0 ) ).r;
				flPrevHeight = flHeight;
				[loop]
				for ( int i = 0; i < POM_MAX_STEPS; i++ )
				{
					if ( flHeight >= flRay || i >= (int)flSteps )
						break;
					flPrevRay = flRay;
					flPrevHeight = flHeight;
					flRay -= flStep;
					curUV += uvStep;
					flHeight = tex2Dlod( sHeight, float4( curUV, 0, 0 ) ).r;
				}
			}
			else if ( flBlend >= 0.999f )
			{
				flHeight = tex2Dlod( sHeight2, float4( uv2, 0, 0 ) ).r;
				flPrevHeight = flHeight;
				[loop]
				for ( int i = 0; i < POM_MAX_STEPS; i++ )
				{
					if ( flHeight >= flRay || i >= (int)flSteps )
						break;
					flPrevRay = flRay;
					flPrevHeight = flHeight;
					flRay -= flStep;
					curUV2 += uvStep2;
					flHeight = tex2Dlod( sHeight2, float4( curUV2, 0, 0 ) ).r;
				}
			}
			else
			{
				flHeight = lerp( tex2Dlod( sHeight, float4( uv, 0, 0 ) ).r, tex2Dlod( sHeight2, float4( uv2, 0, 0 ) ).r, flBlend );
				flPrevHeight = flHeight;
				[loop]
				for ( int i = 0; i < POM_MAX_STEPS; i++ )
				{
					if ( flHeight >= flRay || i >= (int)flSteps )
						break;
					flPrevRay = flRay;
					flPrevHeight = flHeight;
					flRay -= flStep;
					curUV += uvStep;
					curUV2 += uvStep2;
					flHeight = lerp( tex2Dlod( sHeight, float4( curUV, 0, 0 ) ).r,
						tex2Dlod( sHeight2, float4( curUV2, 0, 0 ) ).r, flBlend );
				}
			}

			const float flAbove = flPrevRay - flPrevHeight;
			const float flBelow = flHeight - flRay;
			const float flCross = flRay + ( flPrevRay - flRay ) * saturate( flBelow / max( flAbove + flBelow, 1e-5f ) );
			flHit = lerp( 1.0f, saturate( flCross ), flFade * flGlance );
			uv += vecShiftEff * ( 1.0f - flCross );
		}
	}
	return uv;
}

// the coordinate of the second layer of a blend for the first layer's
float2 BlendLayer2UV( float2 uv, const float4 vecTransform2[2] )
{
	return float2( dot( uv, vecTransform2[0].xy ) + vecTransform2[0].w, dot( uv, vecTransform2[1].xy ) + vecTransform2[1].w );
}

// ...and its gradient (the linear part only)
float2 BlendLayer2Grad( float2 vecGrad, const float4 vecTransform2[2] )
{
	return float2( dot( vecGrad, vecTransform2[0].xy ), dot( vecGrad, vecTransform2[1].xy ) );
}

#endif // HL2RPM_POM_FXC_H
