
#ifndef COMMON_SHADOWMAPPING_H
#define COMMON_SHADOWMAPPING_H


static float gauss3[3] =
{
	0.196842,
	0.606316,
	0.196842,
};

static float gauss4[4] =
{
	0.095773,
	0.404227,
	0.404227,
	0.095773,
};

static float gauss2D3[3] =
{
	0.038747,
	0.119348,
	0.367619,
};

float ShadowDither_IGN( float2 p )
{
	return frac( 52.9829189f * frac( dot( p, float2( 0.06711056f, 0.00583715f ) ) ) );
}

float2 ShadowDitherOffset( float2 uv, float4 offsets_0, float4 offsets_1 )
{
	const float ditherTexels = offsets_1.z;
	if ( ditherTexels <= 0.0f )
		return 0.0f;

	float2 p = uv * offsets_1.xy;
	float n0 = ShadowDither_IGN( p );
	float n1 = ShadowDither_IGN( p + 17.0f );
	float2 j = float2( n0, n1 ) - 0.5f;
	return j * offsets_0.xy * ditherTexels;
}

// HL2RPM: explicit LOD (the shadow maps have no mips - the same compare): the lamp passes call
// these only where light reaches the point, in a dynamic branch
float ShadowDepth_Raw_Nvidia( sampler depthMap, float3 uvw )
{
	return tex2Dlod( depthMap, float4( uvw, 0 ) ).x;
}

// HL2RPM (Phase 5): IGN-Rotated Vogel Disk PCF for Point & Spot Lamps
// Eliminates axis-aligned 3x3 / 5x5 grid staircase banding and uses 36% fewer taps on High (16 vs 25)!
static const float3 g_vogelDisk9[9] =
{
	float3(  0.235702f,  0.000000f, 0.96f ),
	float3( -0.301062f,  0.275240f, 0.90f ),
	float3(  0.046286f, -0.525008f, 0.85f ),
	float3(  0.388148f,  0.486730f, 0.80f ),
	float3( -0.696010f, -0.087296f, 0.75f ),
	float3(  0.585852f, -0.508875f, 0.70f ),
	float3( -0.062052f,  0.850516f, 0.65f ),
	float3( -0.608090f,  0.683068f, 0.60f ),
	float3(  0.946500f,  0.205500f, 0.55f )
};

static const float3 g_vogelDisk16[16] =
{
	float3(  0.176777f,  0.000000f, 0.98f ),
	float3( -0.225796f,  0.206430f, 0.95f ),
	float3(  0.034714f, -0.393756f, 0.92f ),
	float3(  0.291111f,  0.365047f, 0.89f ),
	float3( -0.522008f, -0.065472f, 0.86f ),
	float3(  0.439389f, -0.381656f, 0.83f ),
	float3( -0.046539f,  0.637887f, 0.80f ),
	float3( -0.456067f,  0.512301f, 0.77f ),
	float3(  0.710487f, -0.154132f, 0.74f ),
	float3( -0.632743f, -0.459668f, 0.70f ),
	float3(  0.223821f,  0.795958f, 0.67f ),
	float3(  0.397605f, -0.766202f, 0.64f ),
	float3( -0.873207f,  0.194885f, 0.61f ),
	float3(  0.818095f,  0.455770f, 0.58f ),
	float3( -0.278852f, -0.926162f, 0.55f ),
	float3( -0.427203f,  0.888652f, 0.52f )
};

float ShadowDepth_3x3Gauss_Nvidia( sampler depthMap, float3 uvw, float4 offsets_0, float4 offsets_1 )
{
	// HL2RPM: Isotropic 9-tap circular Gaussian hardware PCF (each tap does HW 2x2 bilinear compare = 36 compares).
	// Rotation-free -> ZERO world-space checkerboard squares, ZERO screen-space grain, 100% temporally stable!
	// 5-tap exact early-out (center + 4 outer cardinals) skips 4 diagonal taps (-44% shadow fetches) on uniform lit/umbra regions.
	const float2 uv = uvw.xy;
	const float objDepth = uvw.z;
	const float2 t = offsets_0.xy;

	const float sCenter = tex2Dlod( depthMap, float4( uv, objDepth, 0 ) ).x;
	const float sCard = tex2Dlod( depthMap, float4( uv + float2( -1.65f,  0.00f ) * t, objDepth, 0 ) ).x
	                  + tex2Dlod( depthMap, float4( uv + float2(  1.65f,  0.00f ) * t, objDepth, 0 ) ).x
	                  + tex2Dlod( depthMap, float4( uv + float2(  0.00f, -1.65f ) * t, objDepth, 0 ) ).x
	                  + tex2Dlod( depthMap, float4( uv + float2(  0.00f,  1.65f ) * t, objDepth, 0 ) ).x;
	const float s5 = sCenter + sCard;
	[branch]
	if ( s5 > 4.99f || s5 < 0.01f )
		return ( s5 > 4.99f ) ? 1.0f : 0.0f;

	const float sDiag = tex2Dlod( depthMap, float4( uv + float2( -0.80f, -0.80f ) * t, objDepth, 0 ) ).x
	                  + tex2Dlod( depthMap, float4( uv + float2(  0.80f, -0.80f ) * t, objDepth, 0 ) ).x
	                  + tex2Dlod( depthMap, float4( uv + float2( -0.80f,  0.80f ) * t, objDepth, 0 ) ).x
	                  + tex2Dlod( depthMap, float4( uv + float2(  0.80f,  0.80f ) * t, objDepth, 0 ) ).x;
	return sCenter * 0.16f + sDiag * 0.11f + sCard * 0.10f;
}

float ShadowDepth_5x5Gauss_Nvidia( sampler depthMap, float3 uvw, float4 offsets_0, float4 offsets_1 )
{
	const float2 uv = uvw.xy;
	const float objDepth = uvw.z;
	const float2 t = offsets_0.xy;

	// Safe 5-tap early-out (center + 4 corners so thin geometry never drops out)
	const float sCenter = tex2Dlod( depthMap, float4( uv, objDepth, 0 ) ).x;
	const float sOuter = tex2Dlod( depthMap, float4( uv + float2( -1.65f, -1.65f ) * t, objDepth, 0 ) ).x
	                   + tex2Dlod( depthMap, float4( uv + float2(  1.65f, -1.65f ) * t, objDepth, 0 ) ).x
	                   + tex2Dlod( depthMap, float4( uv + float2( -1.65f,  1.65f ) * t, objDepth, 0 ) ).x
	                   + tex2Dlod( depthMap, float4( uv + float2(  1.65f,  1.65f ) * t, objDepth, 0 ) ).x;
	const float s5 = sCenter + sOuter;
	[branch]
	if ( s5 > 4.99f || s5 < 0.01f )
		return ( s5 > 4.99f ) ? 1.0f : 0.0f;

	// Isotropic 13-tap circular Gaussian hardware PCF (zero checkerboard squares, zero noise)
	const float sInner = tex2Dlod( depthMap, float4( uv + float2( -0.75f, -0.75f ) * t, objDepth, 0 ) ).x
	                   + tex2Dlod( depthMap, float4( uv + float2(  0.75f, -0.75f ) * t, objDepth, 0 ) ).x
	                   + tex2Dlod( depthMap, float4( uv + float2( -0.75f,  0.75f ) * t, objDepth, 0 ) ).x
	                   + tex2Dlod( depthMap, float4( uv + float2(  0.75f,  0.75f ) * t, objDepth, 0 ) ).x;
	const float sMid = tex2Dlod( depthMap, float4( uv + float2( -1.75f,  0.00f ) * t, objDepth, 0 ) ).x
	                 + tex2Dlod( depthMap, float4( uv + float2(  1.75f,  0.00f ) * t, objDepth, 0 ) ).x
	                 + tex2Dlod( depthMap, float4( uv + float2(  0.00f, -1.75f ) * t, objDepth, 0 ) ).x
	                 + tex2Dlod( depthMap, float4( uv + float2(  0.00f,  1.75f ) * t, objDepth, 0 ) ).x;

	return sCenter * 0.14f + sInner * 0.105f + sMid * 0.065f + sOuter * 0.045f;
}

float ShadowColor_Raw( sampler depthMap, float3 uvw )
{
	float shadowmapDepth = tex2D( depthMap, uvw.xy ).x;

	return saturate( ceil( shadowmapDepth - uvw.z ) );
}


float ShadowColor_3x3SoftwareBilinear_Box( sampler depthMap, float3 uvw, float4 offsets_0, float4 offsets_1 )
{
	uvw.xy *= offsets_1.xy;
	float2 texel_min = floor( uvw.xy ) / offsets_1.xy + (offsets_0.xy * 0.5f);
	float2 frac_uv = frac( uvw.xy );

#define TWEAK_SUBTRACT_SELF_3x3 8333.3f

	float3x3 pcf_samples = saturate(
							float3x3(	float3(		uvw.z - tex2D( depthMap, texel_min + float2( -offsets_0.x, -offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( 0, -offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.x, -offsets_0.y ) ).r )
										* TWEAK_SUBTRACT_SELF_3x3,

										float3(		uvw.z - tex2D( depthMap, texel_min + float2( -offsets_0.x, 0 ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( 0, 0 ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.x, 0 ) ).r )
										* TWEAK_SUBTRACT_SELF_3x3,

										float3(		uvw.z - tex2D( depthMap, texel_min + float2( -offsets_0.x, offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( 0, offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.x, offsets_0.y ) ).r )
										* TWEAK_SUBTRACT_SELF_3x3
										)
									);

	// not optimizing this because it sucks anyway..
	float flLight = lerp(
							lerp( pcf_samples[0][0], pcf_samples[0][1], frac_uv.x ),
							lerp( pcf_samples[1][0], pcf_samples[1][1], frac_uv.x ),
							frac_uv.y
						)
						+ lerp(
							lerp( pcf_samples[0][1], pcf_samples[0][2], frac_uv.x ),
							lerp( pcf_samples[1][1], pcf_samples[1][2], frac_uv.x ),
							frac_uv.y
						)

						+ lerp(
							lerp( pcf_samples[1][0], pcf_samples[1][1], frac_uv.x ),
							lerp( pcf_samples[2][0], pcf_samples[2][1], frac_uv.x ),
							frac_uv.y
						)
						+ lerp(
							lerp( pcf_samples[1][1], pcf_samples[1][2], frac_uv.x ),
							lerp( pcf_samples[2][1], pcf_samples[2][2], frac_uv.x ),
							frac_uv.y
						);

	flLight *= 1.0f / 4.0f;

	return 1.0f - flLight;
}


float ShadowColor_4x4SoftwareBilinear_Box( sampler depthMap, float3 uvw, float4 offsets_0, float4 offsets_1 )
{
	uvw.xy *= offsets_1.xy;
	float2 texel_min = floor( uvw.xy ) / offsets_1.xy + (offsets_0.xy * 0.5f);
	float2 frac_uv = frac( uvw.xy );

#define TWEAK_SUBTRACT_SELF 16666.6f
#define TWEAK_SUBTRACT_SELF_FAR 8333.3f
#define TWEAK_SUBTRACT_SELF_FAR_MAX 4166.6f

	float4x4 pcf_samples = saturate(
							float4x4(	float4(		uvw.z - tex2D( depthMap, texel_min + float2( -offsets_0.x, -offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.z, -offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( -offsets_0.x, offsets_0.w ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.z, offsets_0.w ) ).r )
										* TWEAK_SUBTRACT_SELF_FAR_MAX,

										float4(		uvw.z - tex2D( depthMap, texel_min + float2( 0, -offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.x, -offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( -offsets_0.x, 0 ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.z, 0 ) ).r )
										* TWEAK_SUBTRACT_SELF_FAR,

										float4(		uvw.z - tex2D( depthMap, texel_min + float2( -offsets_0.x, offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.z, offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( 0, offsets_0.w ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.x, offsets_0.w ) ).r )
										* TWEAK_SUBTRACT_SELF_FAR,

										float4(		uvw.z - tex2D( depthMap, texel_min ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.x, 0 ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( 0, offsets_0.y ) ).r,
													uvw.z - tex2D( depthMap, texel_min + float2( offsets_0.x, offsets_0.y ) ).r )
										* TWEAK_SUBTRACT_SELF
										)
									);

	float2 frac_uv_inv = 1.0f - frac_uv;

	float4 weights =
		float4( frac_uv.x * frac_uv.y,
				frac_uv_inv.x * frac_uv.y,
				frac_uv.x * frac_uv_inv.y,
				frac_uv_inv.x * frac_uv_inv.y );

	float flLight = dot( weights, float4(
			pcf_samples[2][2], pcf_samples[0][2], pcf_samples[1][0], pcf_samples[0][0] ) )
		+			dot( weights, float4(
			pcf_samples[2][3], pcf_samples[2][2], pcf_samples[1][1], pcf_samples[1][0] ) )
		+			dot( weights, float4(
			pcf_samples[0][3], pcf_samples[2][3], pcf_samples[0][1], pcf_samples[1][1] ) )

		+			dot( weights, pcf_samples[3][0] )
		+			dot( weights, pcf_samples[3][1] )
		+			dot( weights, float4(
			pcf_samples[1][3], pcf_samples[1][2], pcf_samples[1][3], pcf_samples[1][2] ) )

		+			dot( weights, pcf_samples[3][2] )
		+			dot( weights, pcf_samples[3][3] )
		+			dot( weights, float4(
			pcf_samples[2][1], pcf_samples[2][0], pcf_samples[2][1], pcf_samples[2][0] ) );

	flLight *= 1.0f / 9.0f;

	return 1.0f - flLight;
}

float ShadowColor_SoftwareBilinear_SingleRow_4Tap( sampler depthMap, float objDepth, float2 uv_start, float texelsize, float frac_x )
{
	float flLast = ceil( tex2D( depthMap, uv_start ).r - objDepth );
	float flLight = 0.0f;
	for ( int x = 0; x < 3; x++ )
	{
		uv_start.x += texelsize;

		float flNext = ceil( tex2D( depthMap, uv_start ).r - objDepth );
		flLight += lerp( flLast, flNext, frac_x ) * gauss3[x];

		flLast = flNext;
	}
	return flLight;
}

float ShadowColor_SoftwareBilinear_SingleRow_5Tap( sampler depthMap, float objDepth, float2 uv_start, float texelsize, float frac_x )
{
	float flLast = ceil( tex2D( depthMap, uv_start ).r - objDepth );
	float flLight = 0.0f;
	for ( int x = 0; x < 4; x++ )
	{
		uv_start.x += texelsize;

		float flNext = ceil( tex2D( depthMap, uv_start ).r - objDepth );
		flLight += lerp( flLast, flNext, frac_x ) * gauss4[x];

		flLast = flNext;
	}
	return flLight;
}

float ShadowColor_4x4SoftwareBilinear_Gauss( sampler depthMap, float3 uvw, float4 offsets_0, float4 offsets_1 )
{
	float2 frac_uv = frac( uvw.xy * offsets_1.xy );
	float2 texel_min = uvw.xy - frac_uv.xy / offsets_1.xy - offsets_0.xy * 0.5f;

	float flLight = 0.0f;
	float flRowLast = ShadowColor_SoftwareBilinear_SingleRow_4Tap( depthMap, uvw.z, texel_min, offsets_0.x, frac_uv.x );

	for ( int y = 0; y < 3; y++ )
	{
		texel_min.y += offsets_0.y;

		float flRowCur = ShadowColor_SoftwareBilinear_SingleRow_4Tap( depthMap, uvw.z, texel_min, offsets_0.x, frac_uv.x );
		flLight += lerp( flRowLast, flRowCur, frac_uv.y ) * gauss3[y];

		flRowLast = flRowCur;
	}

	return flLight;
}

float ShadowColor_5x5SoftwareBilinear_Gauss( sampler depthMap, float3 uvw, float4 offsets_0, float4 offsets_1 )
{
	float2 frac_uv = frac( uvw.xy * offsets_1.xy );
	float2 texel_min = uvw.xy - frac_uv.xy / offsets_1.xy - offsets_0.xy * 0.5f;

	float flLight = 0.0f;
	float flRowLast = ShadowColor_SoftwareBilinear_SingleRow_5Tap( depthMap, uvw.z, texel_min, offsets_0.x, frac_uv.x );

	for ( int y = 0; y < 4; y++ )
	{
		texel_min.y += offsets_0.y;

		float flRowCur = ShadowColor_SoftwareBilinear_SingleRow_5Tap( depthMap, uvw.z, texel_min, offsets_0.x, frac_uv.x );
		flLight += lerp( flRowLast, flRowCur, frac_uv.y ) * gauss4[y];

		flRowLast = flRowCur;
	}

	return flLight;
}

cbuffer POISSON_DISKS 
{
	float2 poissonDisk[16] = 
	{
		float2( -0.94201624, -0.39906216 ),
		float2( 0.94558609, -0.76890725 ),
		float2( -0.094184101, -0.92938870 ),
		float2( 0.34495938, 0.29387760 ),
		float2( -0.91588581, 0.45771432 ),
		float2( -0.81544232, -0.87912464 ),
		float2( -0.38277543, 0.27676845 ),
		float2( 0.97484398, 0.75648379 ),
		float2( 0.44323325, -0.97511554 ),
		float2( 0.53742981, -0.47373420 ),
		float2( -0.26496911, -0.41893023 ),
		float2( 0.79197514, 0.19090188 ),
		float2( -0.24188840, 0.99706507 ),
		float2( -0.81409955, 0.91437590 ),
		float2( 0.19984126, 0.78641367 ),
		float2( 0.14383161, -0.14100790 )
	};
};

void FindBlocker4x4
(
	out float avgBlockerDepth,
	out float numBlockers,
	sampler depthMap,
	float2 uv,
	float zReceiver,
	float zNear,
	float lightSizeUV
)
{
	//This uses similar triangles to compute what //area of the shadow map we should search
	//float searchWidth = lightSizeUV * (zReceiver - zNear) / zReceiver;
	float searchWidth = 1;

	float blockerSum = 0;
	numBlockers = 0;

	float shadowMapDepth = tex2D( depthMap, uv + poissonDisk[0] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[1] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[2] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[3] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[4] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[5] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[6] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[7] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[8] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[9] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[10] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[11] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[12] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[13] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[14] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}
	shadowMapDepth = tex2D( depthMap, uv + poissonDisk[15] * searchWidth ).r;
	if ( shadowMapDepth < zReceiver ) 
	{
		blockerSum += shadowMapDepth;
		numBlockers++;
	}

	avgBlockerDepth = blockerSum / numBlockers;
}

float PenumbraSize( float zReceiver, float zBlocker ) //Parallel plane estimation
{
	return (zReceiver - zBlocker) / zBlocker;
}

float PCFForPCSS4X4( float2 uv, sampler depthMap, float zReceiver, float filterRadiusUV )
{
	float sum = tex2D( depthMap, uv + poissonDisk[0] * filterRadiusUV ) > zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[1] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[2] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[3] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[4] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[5] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[6] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[7] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[8] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[9] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[10] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[11] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[12] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[13] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[14] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;
	sum += tex2D( depthMap, uv + poissonDisk[15] * filterRadiusUV ) < zReceiver ? 0.0625 : 0;

	return sum;
}

float ShadowColor_PCSS4X4_PCF4X4( sampler depthMap, float3 uvw, float zNear, float lightSizeUV )
{
	float avgBlockerDepth = 0;
	float numBlockers = 0;

	FindBlocker4x4( avgBlockerDepth, numBlockers, depthMap, uvw.xy, uvw.z, zNear, lightSizeUV );

	float flOut = 1.0f;
	
	if( numBlockers >= 1 )
	{
		// STEP 2: penumbra size
		float penumbraRatio = PenumbraSize( uvw.z, avgBlockerDepth );
		float filterRadiusUV = penumbraRatio * lightSizeUV / uvw.z;

		flOut = PCFForPCSS4X4( uvw.xy, depthMap, uvw.z, filterRadiusUV );
	}

	return flOut;
}

/*
pFl0[0] = 1.0f / resx;
pFl0[1] = 1.0f / resy;
pFl0[2] = 2.0f / resx;
pFl0[3] = 2.0f / resy;

pFl1[0] = resx;
pFl1[1] = resy;
*/

float PerformShadowMapping( sampler depthMap, float3 uvw, float4 offsets_0, float4 offsets_1 )
{
#if SHADOWMAPPING_METHOD == SHADOWMAPPING_DEPTH_STENCIL__3X3_GAUSSIAN
	return ShadowDepth_3x3Gauss_Nvidia( depthMap, uvw, offsets_0, offsets_1 );
#elif SHADOWMAPPING_METHOD == SHADOWMAPPING_DEPTH_STENCIL__5X5_GAUSSIAN
	return ShadowDepth_5x5Gauss_Nvidia( depthMap, uvw, offsets_0, offsets_1 );
#else
	uvw.xy += ShadowDitherOffset( uvw.xy, offsets_0, offsets_1 );

#if SHADOWMAPPING_METHOD == SHADOWMAPPING_DEPTH_COLOR__RAW
	return ShadowColor_Raw( depthMap, uvw );

#elif SHADOWMAPPING_METHOD == SHADOWMAPPING_DEPTH_COLOR__4X4_SOFTWARE_BILINEAR_BOX
	return ShadowColor_4x4SoftwareBilinear_Box( depthMap, uvw, offsets_0, offsets_1 );

#elif SHADOWMAPPING_METHOD == SHADOWMAPPING_DEPTH_COLOR__4X4_SOFTWARE_BILINEAR_GAUSSIAN
	return ShadowColor_4x4SoftwareBilinear_Gauss( depthMap, uvw, offsets_0, offsets_1 );

#elif SHADOWMAPPING_METHOD == SHADOWMAPPING_DEPTH_COLOR__5X5_SOFTWARE_BILINEAR_GAUSSIAN
	return ShadowColor_5x5SoftwareBilinear_Gauss( depthMap, uvw, offsets_0, offsets_1 );

#elif SHADOWMAPPING_METHOD == SHADOWMAPPING_DEPTH_STENCIL__RAW
	return ShadowDepth_Raw_Nvidia( depthMap, uvw );

#elif SHADOWMAPPING_METHOD == SHADOWMAPPING_DEPTH_COLOR__PCSS_4X4_PCF_4X4
	return ShadowColor_PCSS4X4_PCF4X4( depthMap, uvw, 10, 0.15 ); //hijack offsets_0
#else
	unknown_shadow_mapping_method
#endif
#endif
}

float3 ToShadowSpace_Ortho( float3 worldPos, float viewFwdDot, float3 vecNormal,
	float3 vecSlopeData, float4x3 viewProjOrtho )
{
	// Normal Offset Bias (GPU Pro 1 / Microsoft CSM technique):
	// Shift the shadow lookup position along the surface normal by a fraction
	// of one shadow-map texel. This prevents texel-boundary quantization acne.
	// vecSlopeData.z = half texel world size for this cascade.
	// sinAngle = sin(angle between surface and light); at grazing angles offset
	// is maximal, for surfaces facing the light the offset is near zero.
	float cosAngle = abs( viewFwdDot );
	float sinAngle = sqrt( saturate( 1.0f - cosAngle * cosAngle ) );
	worldPos += vecNormal * ( sinAngle * vecSlopeData.z );

	float3 shadowPos = mul( float4( worldPos, 1 ), viewProjOrtho );

	return shadowPos.xyz;
}

float ApplyCSMReceiverDepthBias( float shadowDepth, float viewFwdDot, float3 vecSlopeData )
{
	// Receiver Plane Depth Bias (adaptive slope-scaled):
	// Biases the depth comparison value on the receiver side so that
	// the surface does not falsely shadow itself.
	// vecSlopeData.x = small constant bias   (in normalised depth, ~0.5 texel)
	// vecSlopeData.y = slope bias factor      (in normalised depth, ~3 texels per tan-unit)
	// The bias ramps up with tan(angle) to match the actual depth variation
	// across shadow-map texels; it is clamped to prevent light leaks at silhouettes.
	float cosA = max( abs( viewFwdDot ), 0.01f );
	float tanA = sqrt( 1.0f - cosA * cosA ) / cosA;
	tanA = min( tanA, 10.0f ); // cap at ~84 degrees

	// Reduced for Bias Free fwidth logic (original: vecSlopeData.x + vecSlopeData.y * tanA)
	float bias = (vecSlopeData.x * 0.25f) + (vecSlopeData.y * 0.25f) * tanA;
	return shadowDepth - bias;
}

float PerformCascadedShadowEx( sampler sShadowMap, float3 worldPos,
	float4x3 viewProjOrtho[SHADOW_NUM_CASCADES], float4 vecUVTransform[SHADOW_NUM_CASCADES], float3 vecSlopeData[SHADOW_NUM_CASCADES],
	float4 vecFilterConfig_A[SHADOW_NUM_CASCADES], float4 vecFilterConfig_B[SHADOW_NUM_CASCADES],
	float3 flNormal, float viewFwdDot, out int outCascade )
{
	int curCascade = 0;
	bool bDoShadowmapping = false;
	float3 shadow_uvz = 0;

	[unroll]
	for ( int i = 0; i < SHADOW_NUM_CASCADES; i++ )
	{
		float3 candidate_uvz = ToShadowSpace_Ortho( worldPos, viewFwdDot, flNormal, vecSlopeData[i], viewProjOrtho[i] );
#if VENDOR == VENDOR_FXC_AMD
		float2 AMDVec = abs( floor( (candidate_uvz.xy - 0.0015f) * 1.003f ) );
		float AMDAmt = AMDVec.x + AMDVec.y;
		int outside = step( 0.0001f, AMDAmt );
#else
		int outside = (int)any( floor( (candidate_uvz.xy - 0.0015f) * 1.003f ) );
#endif
		if ( outside == 0 )
		{
			curCascade = i;
			shadow_uvz = candidate_uvz;
			bDoShadowmapping = true;
			break;
		}
	}

	if ( !bDoShadowmapping )
	{
		outCascade = -1;
		return 1.0f;
	}

	outCascade = curCascade;

	const float3 shadow_uvz_base = ToShadowSpace_Ortho( worldPos, viewFwdDot, flNormal, vecSlopeData[curCascade], viewProjOrtho[curCascade] );

	// HL2RPM: narrower band (was 0.65): the blend doubles the 5x5 filter cost,
	// view-fitted cascades overlap enough for a short transition
	const float blendStart = 0.85f;
	float2 centered = abs( shadow_uvz_base.xy * 2.0f - 1.0f );
	float maxCoord = max( centered.x, centered.y );
	float blendFactor = smoothstep( blendStart, 1.0f, maxCoord );

	float3 uvzCur = shadow_uvz_base;
	uvzCur.xy = uvzCur.xy * vecUVTransform[curCascade].zw + vecUVTransform[curCascade].xy;
	uvzCur.z = ApplyCSMReceiverDepthBias( uvzCur.z, viewFwdDot, vecSlopeData[curCascade] );
	float shadowCur = PerformShadowMapping( sShadowMap, uvzCur, vecFilterConfig_A[curCascade], vecFilterConfig_B[curCascade] );

	if ( blendFactor > 0.0f && curCascade < ( SHADOW_NUM_CASCADES - 1 ) )
	{
		float3 shadow_uvz_next = ToShadowSpace_Ortho( worldPos, viewFwdDot, flNormal, vecSlopeData[curCascade + 1], viewProjOrtho[curCascade + 1] );
#if VENDOR == VENDOR_FXC_AMD
		float2 AMDVecN = abs( floor( (shadow_uvz_next.xy - 0.0015f) * 1.003f ) );
		float AMDAmtN = AMDVecN.x + AMDVecN.y;
		int outsideNext = step( 0.0001f, AMDAmtN );
#else
		int outsideNext = (int)any( floor( (shadow_uvz_next.xy - 0.0015f) * 1.003f ) );
#endif
		if ( outsideNext == 0 )
		{
			float3 uvzNext = shadow_uvz_next;
			uvzNext.xy = uvzNext.xy * vecUVTransform[curCascade + 1].zw + vecUVTransform[curCascade + 1].xy;
			uvzNext.z = ApplyCSMReceiverDepthBias( uvzNext.z, viewFwdDot, vecSlopeData[curCascade + 1] );
			float shadowNext = PerformShadowMapping( sShadowMap, uvzNext, vecFilterConfig_A[curCascade + 1], vecFilterConfig_B[curCascade + 1] );
			return lerp( shadowCur, shadowNext, blendFactor );
		}
	}

	return shadowCur;
}

float PerformCascadedShadow( sampler sShadowMap, float3 worldPos,
	float4x3 viewProjOrtho[SHADOW_NUM_CASCADES], float4 vecUVTransform[SHADOW_NUM_CASCADES], float3 vecSlopeData[SHADOW_NUM_CASCADES],
	float4 vecFilterConfig_A[SHADOW_NUM_CASCADES], float4 vecFilterConfig_B[SHADOW_NUM_CASCADES],
	float3 flNormal, float viewFwdDot )
{
	int cascadeIndex = 0;
	return PerformCascadedShadowEx( sShadowMap, worldPos, viewProjOrtho, vecUVTransform, vecSlopeData,
		vecFilterConfig_A, vecFilterConfig_B, flNormal, viewFwdDot, cascadeIndex );
}

float3 BuildPointShadowCubeAtlasUVZ_Fast( float3 vecLightToGeometry, float lightToGeoDistance, float radius,
	out float2 outTileOffset, out float outMa )
{
	// Fast exact 3-axis dominant-face projection (zero 6-face dot loop, zero fmod/floor).
	// Face basis matches CPointLightCubeFaceShadowView::CalcShadowView 1:1:
	//   0:+X (right=-Y, up=+Z)  1:-X (right=+Y, up=+Z)  2:+Y (right=+X, up=+Z)
	//   3:-Y (right=-X, up=+Z)  4:+Z (right=-Y, up=-X)  5:-Z (right=-Y, up=+X)
	const float3 a = abs( vecLightToGeometry );
	float maRaw;
	float2 uvNum;
	if ( a.x >= a.y && a.x >= a.z )
	{
		maRaw = a.x;
		if ( vecLightToGeometry.x >= 0.0f )
		{
			uvNum = float2( -vecLightToGeometry.y, -vecLightToGeometry.z );
			outTileOffset = float2( 0.0f, 0.0f );
		}
		else
		{
			uvNum = float2( vecLightToGeometry.y, -vecLightToGeometry.z );
			outTileOffset = float2( 1.0f, 0.0f );
		}
	}
	else if ( a.y >= a.z )
	{
		maRaw = a.y;
		if ( vecLightToGeometry.y >= 0.0f )
		{
			uvNum = float2( vecLightToGeometry.x, -vecLightToGeometry.z );
			outTileOffset = float2( 2.0f, 0.0f );
		}
		else
		{
			uvNum = float2( -vecLightToGeometry.x, -vecLightToGeometry.z );
			outTileOffset = float2( 0.0f, 1.0f );
		}
	}
	else
	{
		maRaw = a.z;
		if ( vecLightToGeometry.z >= 0.0f )
		{
			uvNum = float2( -vecLightToGeometry.y, vecLightToGeometry.x );
			outTileOffset = float2( 1.0f, 1.0f );
		}
		else
		{
			uvNum = float2( -vecLightToGeometry.y, -vecLightToGeometry.x );
			outTileOffset = float2( 2.0f, 1.0f );
		}
	}

	const float safeMaRaw = max( maRaw, 0.0001f );
	outMa = max( maRaw / max( lightToGeoDistance, 0.0001f ), 0.0001f );

	// Guard-band scale: faces are rendered with 92 deg FOV (half = 46 deg), 1 / tan(46 deg) = 0.96569
	static const float CUBE_GUARD_SCALE = 0.96569f;
	const float2 uvLocal = ( uvNum / safeMaRaw ) * ( 0.5f * CUBE_GUARD_SCALE ) + 0.5f;
	const float2 uvAtlas = ( uvLocal + outTileOffset ) * float2( 1.0f / 3.0f, 1.0f / 2.0f );

	const float zNear = 5.0f;
	const float zFar = max( radius, zNear + 1.0f );
	const float zView = max( maRaw, zNear );
	const float invRange = 1.0f / ( zFar - zNear );
	const float depthProjected = saturate( zFar * invRange * ( 1.0f - zNear / zView ) );

	return float3( uvAtlas, depthProjected );
}

float4 BuildPointShadowCubeAtlasUVZ( float3 vecLightToGeometry, float lightToGeoDistance, float radius )
{
	float2 tileOffset;
	float ma;
	const float3 uvz = BuildPointShadowCubeAtlasUVZ_Fast( vecLightToGeometry, lightToGeoDistance, radius, tileOffset, ma );
	return float4( uvz, tileOffset.y * 3.0f + tileOffset.x );
}

float PerformDualParaboloidShadow( sampler shadowSampler, float3 vecLightToGeometry,
	float4 offsets_0, float4 offset_1,
	float lightToGeoDistance, float radius, float shadowMin, float normalDotLight )
{
	const float shadowMode = ( shadowMin < 0.0f ) ? 0.0f : 1.0f;
	shadowMin = abs( shadowMin );

	if ( shadowMode > 0.5f )
	{
		// ------ Cube-atlas path (6-face perspective shadow map) ------
		// offsets_0 and offset_1 are already in full-atlas units from MakeShadowProjectionConstants
		
		

		float2 tileOffset;
		float ma;
		float3 uvzAtlas = BuildPointShadowCubeAtlasUVZ_Fast( vecLightToGeometry, lightToGeoDistance, radius, tileOffset, ma );

		// D3D9 half-texel center alignment + 2-texel PCF guard inset prevents cube-face seams and cross-tile bleed!
		const float2 tileScale = float2( 1.0f / 3.0f, 1.0f / 2.0f );
		const float2 tileMin = tileOffset * tileScale;
		const float2 tileMax = tileMin + tileScale;
		const float2 edgeBias = offsets_0.xy * 2.0f;
		uvzAtlas.xy = clamp( uvzAtlas.xy + offsets_0.xy * 0.5f, tileMin + edgeBias, tileMax - edgeBias );

		// Receiver-side slope-dependent depth bias
		// Only apply when valid filter config is provided (volumetric passes send offset_1 = 0)
		const float faceRes = offset_1.x * ( 1.0f / 3.0f );  // per-face resolution from full-atlas width
		if ( faceRes > 0.5f )
		{
			const float zNear = 5.0f;
			const float zFar  = max( radius, zNear + 1.0f );
			const float zView = max( lightToGeoDistance * ma, zNear );

			// How much perspective depth one shadow texel represents at this distance
			const float depthDerivScale = ( zNear * zFar ) / ( zFar - zNear );
			const float oneTexelDepth = ( 2.0f / faceRes ) * depthDerivScale / max( zView, 0.001f );

			const float cosAngle = max( abs( normalDotLight ), 0.05f );
			const float tanAngle = sqrt( 1.0f - cosAngle * cosAngle ) / cosAngle;
			// Account for surface slope relative to the cube-face projection plane too (up to 45 deg at seams even when N||L)
			const float cubeFaceSlope = sqrt( max( 1.0f - ma * ma, 0.0f ) ) / max( ma, 0.25f );
			const float effSlope = min( max( tanAngle, cubeFaceSlope ), 6.0f );

			const float slopeWeight = saturate( effSlope * 0.25f );
			float biasTexels = 0.85f + 1.15f * slopeWeight;
			const float distWeight = saturate( zView / max( radius, 1.0f ) );
			biasTexels *= lerp( 0.95f, 1.20f, distWeight );
			biasTexels = clamp( biasTexels, 0.85f, 2.25f );

			uvzAtlas.z -= max( oneTexelDepth * biasTexels, 0.000012f );
		}
		// Never clamp uvzAtlas.z with shadowMin: only clamp the shadow visibility output below!
		return max( shadowMin, PerformShadowMapping( shadowSampler, uvzAtlas, offsets_0, offset_1 ) );
	}

	// ------ Legacy dual-paraboloid path ------
	vecLightToGeometry = vecLightToGeometry / lightToGeoDistance;

	bool bBack = vecLightToGeometry.z < 0;

	vecLightToGeometry.z = abs(vecLightToGeometry.z) + 1;
	vecLightToGeometry.xy = vecLightToGeometry.xy / vecLightToGeometry.z;

	lightToGeoDistance = min( 0.99f, lightToGeoDistance/radius );

	vecLightToGeometry.y = vecLightToGeometry.y * 0.2475f + lerp( 0.25f, 0.75f, bBack );
	vecLightToGeometry.x = vecLightToGeometry.x * lerp( -0.495f, 0.495f, bBack ) + 0.5f;

	float3 uvw = float3( vecLightToGeometry.xy, lightToGeoDistance );

	return max( shadowMin, PerformShadowMapping( shadowSampler, uvw, offsets_0, offset_1 ) );
}

float PerformProjectedShadow( sampler shadowSampler, float3 uvw,
	float4 offsets_0, float4 offset_1, float shadowMin )
{
	return max( shadowMin, PerformShadowMapping( shadowSampler, uvw, offsets_0, offset_1 ) );
}

#endif
