#pragma once

// Same exposure scale and ambient colours for both opaque specular paths.
void CommitDeferredEnvironment( IShaderDynamicAPI *api, bool combined, bool local );

// Identical format decode and roughness mip selection for glass and the
// opaque IBL pass. A missing second probe has zero confidence in maxs.w.
inline void CommitDeferredProbe( IShaderDynamicAPI *pShaderAPI, int first, const deferredProbeSample_t &sample, int debug )
{
	if ( sample.pA )
	{
		const ImageFormat fmt = sample.pA->GetImageFormat();
		const bool linear = fmt == IMAGE_FORMAT_RGBA16161616F || fmt == IMAGE_FORMAT_RGBA16161616
			|| fmt == IMAGE_FORMAT_RGBA32323232F;
		const float mip = clamp( logf( (float)Max( 2, sample.pA->GetActualWidth() ) ) / logf( 2.0f ) - 1.0f, 1.0f, 8.0f );
		const float options[4] = { linear ? 0.0f : 1.0f, mip, (float)debug, sample.timed ? 1.0f : 0.0f };
		pShaderAPI->SetPixelShaderConstant( first, sample.origin.Base(), 1, true );
		pShaderAPI->SetPixelShaderConstant( first + 1, sample.mins.Base(), 1, true );
		pShaderAPI->SetPixelShaderConstant( first + 3, options, 1, true );
	}
	pShaderAPI->SetPixelShaderConstant( first + 2, sample.maxs.Base(), 1, true );
}
