//========= HL2RPM (Phase 3) ==================================================//
//
// Unified Hierarchical Depth-Pyramid Screen-Space Reflections (hl2rpm_ssr_fxc.h)
// Shared by Unified 2-Tier IBL+SSR (hl2rpm_mirror_ps30) and DEFERRED_GLASS (deferred_glass_ps30).
//
// Depth Pyramid Atlas layout (_rt_hl2rpm_depth_mip, R32F conservative min non-sky depth):
//   atlasInfo = (wHalf, hHalf, atlasW, atlasH) where atlasW = wHalf + wQuarter, atlasH = hHalf
//   Mip 1 (W/2 x H/2): [0,       0,       wHalf,     hHalf    ]
//   Mip 2 (W/4 x H/4): [wHalf,   0,       wHalf/2,   hHalf/2  ]
//   Mip 3 (W/8 x H/8): [wHalf,   hHalf/2, wHalf/4,   hHalf/4  ]
//
//=============================================================================//

#ifndef HL2RPM_SSR_FXC_H
#define HL2RPM_SSR_FXC_H

// Fast Interleaved Gradient Noise (Jorge Jimenez 2014) - stable without TAA!
float SSR_IGN( float2 screenPx )
{
	return frac( 52.9829189f * frac( dot( screenPx, float2( 0.06711056f, 0.00583715f ) ) ) );
}

// Sample conservative min non-sky depth from the Depth Pyramid atlas (level 1 = half, 2 = quarter, 3 = eighth)
float SampleDepthPyramid( sampler sDepthMip, float2 uv, int level, float4 atlasInfo )
{
	const float wH = atlasInfo.x;
	const float hH = atlasInfo.y;
	const float invAW = 1.0f / max( atlasInfo.z, 1.0f );
	const float invAH = 1.0f / max( atlasInfo.w, 1.0f );
	const float wQ = floor( wH * 0.5f );
	const float hQ = floor( hH * 0.5f );

	float2 originPx, sizePx;
	if ( level <= 1 )
	{
		originPx = float2( 0.0f, 0.0f );
		sizePx = float2( wH, hH );
	}
	else if ( level == 2 )
	{
		originPx = float2( wH, 0.0f );
		sizePx = float2( wQ, hQ );
	}
	else
	{
		originPx = float2( wH, hQ );
		sizePx = float2( max( floor( wQ * 0.5f ), 1.0f ), max( floor( hQ * 0.5f ), 1.0f ) );
	}

	const float2 px = originPx + 0.5f + saturate( uv ) * ( sizePx - 1.0f );
	return tex2Dlod( sDepthMip, float4( px.x * invAW, px.y * invAH, 0.0f, 0.0f ) ).x;
}

// Hierarchical Depth-Pyramid SSR Marcher (zero sqrt per step! Uses exact view-forward linear Z!)
// Parameters:
//   P, R             : world start position (slightly offset along N) & unit reflection direction
//   V                : unit vector from surface toward camera (for camera-facing ray fade)
//   camPos, camFwd   : main camera origin & unit forward axis (exact WriteDepth basis)
//   matWorldToScreen : main view world -> screen UVW projection matrix (rows 0, 1, 3)
//   atlasInfo        : (wHalf, hHalf, atlasW, atlasH) of sDepthMip
//   screenPx         : pixel coordinate for IGN jitter
//   maxSteps         : iteration budget (e.g. 20 half-res glossy, 28 full-res mirror)
//   baseStep         : initial world stride (e.g. 3.5..6.0 units)
//   thicknessScale   : surface thickness tolerance multiplier (1.0 default)
//   flMaxHDR         : firefly clamp on sampled FP16 HDR radiance (e.g. 12.0)
float3 TraceSSR_DepthPyramid(
	sampler sDepthFull, sampler sDepthMip, sampler sScene,
	float3 P, float3 R, float3 V,
	float3 camPos, float3 camFwd,
	float4 matW2S_0, float4 matW2S_1, float4 matW2S_3,
	float4 atlasInfo, float2 screenPx,
	int maxSteps, float baseStep, float thicknessScale, float flMaxHDR,
	out float outConf )
{
	outConf = 0.0f;

	// Fade out ONLY rays reflecting back toward the camera (dot(R, V) -> +1; hidden back-faces cause stretching).
	// Forward-reflecting floor/puddle rays have dot(R, V) < 0 -> flCamFace = 0 -> flDirFade = 1!
	const float flCamFace = saturate( ( dot( R, V ) - 0.35f ) * ( 1.0f / 0.50f ) );
	const float flDirFade = 1.0f - flCamFace;
	if ( flDirFade < 0.01f )
		return 0.0f;

	const float4 P4 = float4( P, 1.0f );
	const float3 clipP = float3( dot( matW2S_0, P4 ), dot( matW2S_1, P4 ), dot( matW2S_3, P4 ) );
	const float3 clipR = float3( dot( matW2S_0.xyz, R ), dot( matW2S_1.xyz, R ), dot( matW2S_3.xyz, R ) );

	// Exact view-forward linear depth along ray: rayZ(t) = zP + zR * t (matches _rt_defProjDepth!)
	const float zP = dot( P - camPos, camFwd );
	const float zR = dot( R, camFwd );

	const float flJitter = SSR_IGN( screenPx );
	float tPrev = 0.0f;
	float stepSize = baseStep;
	float t = baseStep * ( 0.35f + 0.65f * flJitter );
	int mipLevel = 0;
	int maxMip = 3;

	[loop]
	for ( int i = 0; i < 32; i++ )
	{
		if ( i >= maxSteps )
			break;

		const float3 clip = clipP + clipR * t;
		if ( clip.z < 1.0f )
			break;

		const float2 uv = clip.xy / clip.z;
		if ( any( uv < 0.0f ) || any( uv > 1.0f ) )
			break;

		const float rayZ = zP + zR * t;
		const float mipD = ( mipLevel <= 0 )
			? tex2Dlod( sDepthFull, float4( uv, 0.0f, 0.0f ) ).x
			: SampleDepthPyramid( sDepthMip, uv, mipLevel, atlasInfo );

		// Exclude sky (<=0.1) and first-person viewmodel (<2.5)
		const bool bValidOcc = ( mipD > 2.5f );
		const float behind = rayZ - mipD;

		if ( bValidOcc && behind > 0.0f )
		{
			if ( mipLevel > 0 )
			{
				// Conservative Hi-Z candidate hit: step back & refine at finer mip without re-climbing oscillation!
				t = tPrev + ( t - tPrev ) * 0.5f;
				stepSize = max( stepSize * 0.5f, baseStep * 0.75f );
				mipLevel = ( mipLevel > 1 ) ? ( mipLevel - 1 ) : 0;
				maxMip = min( maxMip, mipLevel + 1 );
				continue;
			}

			// Full-res hit check with adaptive thickness tolerance (accommodates facades, curbs & poles)
			const float maxThick = ( 14.0f + ( t - tPrev ) * 1.85f + rayZ * 0.022f ) * thicknessScale;
			if ( behind < maxThick )
			{
				// 4-step binary refinement on Full-Res _rt_defProjDepth for sub-pixel crisp reflections
				float a = tPrev;
				float b = t;
				float2 uvHit = uv;
				[unroll]
				for ( int k = 0; k < 4; k++ )
				{
					const float m = ( a + b ) * 0.5f;
					const float3 cm = clipP + clipR * m;
					const float2 uvm = cm.xy / max( cm.z, 1.0f );
					const float dm = tex2Dlod( sDepthFull, float4( uvm, 0.0f, 0.0f ) ).x;
					if ( dm > 2.5f && ( zP + zR * m - dm ) > 0.0f )
					{
						b = m;
						uvHit = uvm;
					}
					else
					{
						a = m;
					}
				}

				// Final thickness verify at refined hit point (kills edge bleed on thin poles)
				const float dFinal = tex2Dlod( sDepthFull, float4( uvHit, 0.0f, 0.0f ) ).x;
				const float behindFinal = ( zP + zR * b ) - dFinal;
				if ( dFinal > 2.5f && behindFinal > -3.0f && behindFinal < maxThick )
				{
					const float2 edge = min( uvHit, 1.0f - uvHit );
					const float edgeFade = smoothstep( 0.0f, 0.06f, min( edge.x, edge.y ) );
					const float distFade = saturate( 1.0f - (float)i / max( (float)maxSteps, 1.0f ) * 0.32f );
					outConf = edgeFade * distFade * flDirFade;
					const float3 hitCol = tex2Dlod( sScene, float4( uvHit, 0.0f, 0.0f ) ).rgb;
					return min( max( hitCol, 0.0f ), flMaxHDR.xxx );
				}
			}

			// Passed behind foreground object: step forward cleanly
			tPrev = t;
			stepSize = min( stepSize * 1.28f + 2.5f, 180.0f );
			t += stepSize;
			mipLevel = min( 1, maxMip );
		}
		else
		{
			// Open space! Accelerate stride & climb depth pyramid (bounded by maxMip to avoid ping-pong)
			tPrev = t;
			stepSize = min( stepSize * 1.40f + 3.5f, 280.0f );
			t += stepSize;
			if ( mipLevel < maxMip && i >= 2 )
				mipLevel++;
		}
	}

	return 0.0f;
}

#endif // HL2RPM_SSR_FXC_H
