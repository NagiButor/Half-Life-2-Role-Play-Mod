// A full hemisphere is updated a few rows per frame with one immutable set
// of weather parameters. No screen jitter or reprojection from scene depth.
// Radiance is premultiplied, alpha is remaining sky transmittance.

const float4 g_domeShape : register( c23 ); // overcast, thermals, vertical span, regional cutoff
const float4 g_domeGrid : register( c24 ); // metres, reciprocal, fine detail gain, growth
const float4 g_domeLocal : register( c25 ); // shear, extinction, density range
const float4 g_domeLightStep : register( c26 ); // sun in noise UVW and normalized height per metre

float2 DomeRotate( float2 p )
{
	// 3:4:5 rotation. At an 8 km period a 160 km wrap is an integer tile.
	return float2( 0.8 * p.x - 0.6 * p.y, 0.6 * p.x + 0.8 * p.y );
}

float DomeEnvelope( float h, float top )
{
	// A common lifting condensation level, with tall thermals or a thinner
	// stratus deck. The threshold rises progressively towards the cloud top.
	float crown = saturate( ( h - 0.17 ) * top );
	return 0.40 * crown * crown + 0.55 * smoothstep( 0.83, 1.0, h );
}

// Extinction increases with the liquid water content above the
// condensation level. Subtracting a steep ramp from the noise threshold
// here would quantize the underside into a stack of bright shells.
float LiquidWater( float h )
{
	return smoothstep( 0.005, 0.155, h );
}

float DomeBody( float4 n )
{
	return dot( n.rga, float3( 0.66, 0.22, 0.12 ) );
}

// A precipitating layer has continuous condensate above the ragged
// lower clouds. Fill only the weak columns, leaving the first visible
// rolls intact. Use the same profile for sun paths and view paths.
float DomeLayer( float field, float height )
{
	float bank = saturate( ( 0.34 - abs( height - 0.49 ) ) * 6.6 );
	return field + max( 0.0, 0.134 - field ) * bank * smoothstep( 0.80, 0.95, g_vecCloud0.x );
}

float DomeShadow( float3 uvw, float h, float threshold, float top, float detail )
{
	float field = DomeBody( Noise3D( uvw ) ) - threshold - DomeEnvelope( h, top );
	return saturate( ( DomeLayer( field, h ) + detail ) * 4.8 ) * LiquidWater( h );
}

float4 main( const PS_INPUT In ) : COLOR
{
	float2 q = ( In.vScreenPos + 0.5 ) * ( 2.0 * g_vecCloud2.w ) - 1.0;
	float2 xy = float2( q.x + q.y, q.x - q.y ) * 0.5;
	float3 rd = normalize( float3( xy, 1.0 - abs( xy.x ) - abs( xy.y ) ) );
	float base = g_vecCloud1.x;
	float thick = max( g_vecCloud1.y, 100.0 );
	float start = DistToLayer( max( rd.z, 0.001 ), 2.0, base );
	float end = min( DistToLayer( max( rd.z, 0.001 ), 2.0, base + thick ), min( start + 11500.0, MAX_DIST ) );
	if ( rd.z <= 0.024 || end <= start || g_vecCloud0.x < 0.01 )
		return float4( 0, 0, 0, 1 );

	float2 offset = g_vecCamera.xy * g_vecCloud3.z + g_vecWind.xy;
	float3 L = g_vecLightDir.xyz;
	float mu = saturate( dot( rd, L ) );
	float forward = pow( mu, 16.0 ) * 0.38 + pow( mu, 75.0 ) * 1.30;
	float deck = g_domeShape.x;
	// Preserve soft gaps under broken overcast. The layer may be
	// continuous, but illumination should still reveal individual cells.
	float storm = deck * saturate( g_vecCloud0.w * 1.65 );
	float deckThreshold = g_domeShape.w;
	float dark = saturate( g_vecCloud0.w );
	float dusk = 1.0 - smoothstep( 0.01, 0.35, L.z );
	float3 sky = lerp( g_vecCloudAmbHoriz.rgb, g_vecCloudAmbZenith.rgb, 0.60 );
	// Sunlight and ambient are scene irradiance. The sky is exposed again by
	// procsky_atmo (8.4x in HDR), so convert to sky radiance here only.
	float3 sunlight = g_vecCloudSunColor.rgb * ( 0.34 - 0.17 * dusk ) * ( 1.0 - 0.65 * storm );
	float night = saturate( g_vecLightColor.w );
	sunlight = lerp( sunlight, sunlight * float3( 0.70, 0.79, 0.98 ), night );
	sunlight.gb += sunlight.r * float2( 0.17, 0.13 ) * dusk * ( 1.0 - night );
	float3 amb = ( sky * ( 0.205 - 0.025 * storm ) + float3( 0.007, 0.012, 0.021 ) * ( 1.0 - night * 0.97 ) ) * ( 1.0 - 0.52 * dark );
	if ( g_vecCloud3.w > 0.5 && g_vecCloud3.w < 1.5 )
		amb = 0; // light-only diagnostic, shared with the uncached path
	float3 radiance = 0.0;
	float T = 1.0;
	// Anchor samples to metres from the observer. If sample i follows
	// the bottom intersection, a tiny change in elevation displaces all
	// samples by a full step through the same billow. The resulting
	// aliasing looks like horizontal terraces. Keep the base smooth by
	// limiting the vertical step around a shallow condensation layer.
	float stepSize = g_domeGrid.x;
	float first = ceil( start * g_domeGrid.y ) * stepSize;
	float sigma = g_domeLocal.z;
	float hz = g_domeLightStep.w;
	float zSpan = g_domeShape.z;
	float loft = g_domeShape.y;
	float2 shear = g_domeLocal.xy;
	float phase = g_domeGrid.w;
	float3 lightStep = g_domeLightStep.xyz;
	// Keep a single increment path. In the SM3 bytecode produced by
	// ShaderCompile a 'continue' here advanced i once inside the branch
	// and again at endrep. Empty samples skipped the next, potentially
	// dense sample in a pattern of concentric bands.
	[loop]
	for ( int i = 0; i < 248; ++i )
	{
		float t = first + i * stepSize;
		if ( t >= end || T < 0.014 )
			break;
		float2 p = rd.xy * t;
		float h = ( 2.0 + rd.z * t + dot( p, p ) * ( 0.5 / EARTH_R ) - base ) * g_vecCloudDerived.w;
		p += offset;
		float4 wm = tex2Dlod( sWeather, float4( p / WEATHER_PERIOD, 0, 0 ) );
		float top = 2.0 - 0.76 * g_vecCloud0.z + 0.5 * ( wm.g - 0.5 );
		float threshold = deckThreshold - ( wm.r - 0.5 ) * ( 0.32 + 0.10 * deck );
		float3 uvw = float3( DomeRotate( p + shear * ( h - 0.17 ) ) / 8000.0, 0.34 + h * zSpan - phase );
		float4 shape = Noise3D( uvw );
		// Let the condensation level roll over the underside. Keep its
		// large-scale component shared by the view and sun paths.
		float shelf = deck * ( 0.033 + ( shape.a - 0.5 ) * 0.114 + ( wm.g - 0.5 ) * 0.069 );
		float field = DomeLayer( DomeBody( shape ) - threshold - DomeEnvelope( h - shelf, top ), h - shelf );
		[branch] if ( field >= -0.125 )
		{
			// Independent billows, vertically advected through the body.
			// Avoid sampling frequencies smaller than a ray step. The old
			// 30-50 m details repeated as rings at shallow viewing angles.
			float3 dp = float3( p / DETAIL_PERIOD, h * thick / 1800.0 - phase * 5.0 ) + ( shape.abr - 0.5 ) * 0.12;
			float4 detail = Noise3D( dp );
			float4 edge = Noise3D( dp * 3.0 + detail.agb * 0.085 );
			float filterHF = g_domeGrid.z;
			float billow = dot( detail.rgb - 0.5, float3( 0.138, 0.106, 0.027 ) );
			float erosion = billow + ( edge.r + edge.g - 0.94 ) * ( 0.091 * filterHF );
			float roll = ( detail.b - 0.5 ) * 0.092 + ( detail.a - 0.5 ) * 0.082;
			// Fade in the detail term inside the coarse rejection bound.
			// It must reach zero before the empty-space branch above.
			float density = saturate( ( field + ( erosion + deck * roll ) * smoothstep( -0.125, -0.025, field ) ) * g_domeLocal.w );
			density *= LiquidWater( h - shelf );
			[branch] if ( density >= 0.002 )
			{
				// Geometrically spaced taps along the sun ray. Short range is driven
				// by the detailed density, the distant taps only need the envelope.
				float od = 47.0 * density;
				float opticalH = h - shelf;
				od += 145.0 * DomeShadow( uvw + lightStep * 78.0, opticalH + hz * 78.0, threshold, top, erosion * 0.58 );
				od += 340.0 * DomeShadow( uvw + lightStep * 310.0, opticalH + hz * 310.0, threshold, top, 0.0 );
				od += 560.0 * DomeShadow( uvw + lightStep * 730.0, opticalH + hz * 730.0, threshold, top, 0.0 );
				// Optical depth of the local high-frequency lobe is most
				// important near an otherwise sunlit edge.
				float tau = od * sigma * ( 1.0 + 0.26 * loft );
				float direct = exp2( -tau * 1.44 );
				float scattered = exp2( -tau * ( 0.34 + storm * 0.040 ) );
				// Ambient light varies with the broad column overhead. Using the
				// density of the current marching step a second time as ambient
				// occlusion outlined each shell in clouds viewed from below.
				float column = DomeBody( shape ) - threshold;
				// The secondary deck has its own relief in weak columns,
				// lit by broad skylight instead of a flat blue patch.
				float high = 0.141 + 0.49 * ( shape.b - 0.5 );
				column = lerp( column, max( column, high ), deck * storm );
				float occlusion = smoothstep( 0.008, 0.425, column + erosion * 0.80 + roll * 0.66
					+ ( shape.b - 0.5 ) * 0.118 + ( detail.g - 0.5 ) * 0.075 );
				float up = saturate( 0.96 + h * 0.88 - 0.55 * occlusion - 0.23 * deck );
				// Dark, blue-grey indirect light on the base. Warm direct light
				// in thinner areas is attenuated by the optical path to the sun.
				float shade = saturate( 0.90 * occlusion + 0.10 * density );
				float core = saturate( 0.20 + occlusion * 1.10 - h * 0.61 );
				float3 light = amb * ( 0.47 + 0.65 * up ) * ( 1.0 - 0.40 * loft * core ) * ( 1.0 - storm * ( 0.19 + 0.46 * shade ) )
					+ sunlight * ( direct * ( 0.47 + forward + 0.48 * saturate( h * 2.0 ) ) + scattered * ( 0.11 + 0.08 * dusk ) );
				float sampleLength = min( stepSize, end - t + stepSize * 0.5 );
				float stepTrans = exp2( -density * ( sampleLength * sigma * 1.442695 ) );
				radiance += light * ( T * ( 1.0 - stepTrans ) );
				T *= stepTrans;
			}
		}
	}

	// T at early exit is the remainder of the final whole step.
	// Multiplying bright sky by this sawtooth produces visible contours
	// under dense clouds. Let the last 4% approach opacity continuously.
	float residual = T * ( 1.0 - smoothstep( 0.014, 0.046, T ) );
	radiance *= 1.0 + residual / max( 1.0 - T, 0.01 );
	T -= residual;

	// A faint broken higher layer, seen through gaps in the main deck.
	if ( g_vecCloud3.x > 0.01 && T > 0.02 )
	{
		float2 layer = rd.xy * DistToLayer( rd.z, 2.0, g_vecCloud3.y ) + offset;
		float2 uv = layer / 5000.0;
		float2 cells = Noise3D( float3( uv, 0.72 ) ).rg;
		float2 fine = Noise3D( float3( uv * float2( 3.0, 6.0 ) + cells * 0.22, 0.55 ) ).ga;
		float alt = dot( cells, float2( 0.51, 0.18 ) ) + dot( fine, float2( 0.22, 0.09 ) );
		float cover = g_vecCloud3.x * ( 1.0 - deck ) * smoothstep( 0.51, 0.82, alt );
		radiance += ( amb + 0.25 * sunlight ) * ( T * cover );
		T *= 1.0 - cover;
	}
	// Scattering into a distant rain cloud is coloured like that
	// cloud's surrounding sky. Adding unattenuated clear daylight here
	// turned the lower ten degrees white, even under a storm front.
	float fade = smoothstep( 0.024, 0.157 - 0.051 * deck, rd.z )
		* exp2( -start * ( ( 1.0 - 0.89 * deck ) / 21500.0 ) );
	if ( g_vecCloud3.w > 2.5 )
		return float4( ( ( 1.0 - T ) * 0.3 ).xxx, 0 );
	return float4( radiance * fade, 1.0 - ( 1.0 - T ) * fade );
}
