// Offline regression for x64 CPU skinning. This exercises the actual
// SDK builder, including the pointer advance between the two groups.
#include "materialsystem/imesh.h"
#include <stdio.h>
#include <string.h>

int main()
{
	static_assert( sizeof( ModelVertexDX7_t ) == 48, "Unexpected model vertex format" );
	ModelVertexDX7_t src[8];
	for ( int i = 0; i < 8; ++i )
	{
		src[i].m_vecPosition.Init( i + 1.0f, i * 0.25f, -0.5f );
		src[i].m_flBoneWeights.Init( 0.7f, 0.3f );
		src[i].m_nBoneIndices = 0x00140102;
		src[i].m_vecNormal.Init( 1, 0, 0 );
		src[i].m_nColor = 0xFF00A500u + i;
		src[i].m_vecTexCoord.Init( i * 0.125f, 0.5f );
	}

	// Use a generous guard to test legacy copies without leaving storage.
	alignas(16) unsigned char dst[20 * sizeof( src[0] )];
	memset( dst, 0xA5, sizeof( dst ) );
	MeshDesc_t desc = {};
	desc.m_pPosition = reinterpret_cast<float *>( dst );
	desc.m_ActualVertexSize = desc.m_VertexSize_Position = sizeof( src[0] );
	desc.m_CompressionType = VERTEX_COMPRESSION_NONE;
	CVertexBuilder builder;
	builder.AttachBegin( NULL, 8, desc );
	builder.Reset();
	for ( int i = 0; i < 8; i += 4 )
	{
		builder.Fast4VerticesSSE( src+i, src+i+1, src+i+2, src+i+3 );
		builder.FastAdvanceNVertices( 4 );
	}
	bool countOK = builder.VertexCount() == 8;
	builder.AttachEnd();
	if ( !countOK || memcmp( dst, src, sizeof( src ) ) != 0 )
	{
		fputs( "Model vertex order or count mismatch\n", stderr );
		return 1;
	}
	for ( size_t i = sizeof( src ); i < sizeof( dst ); ++i )
	{
		if ( dst[i] != 0xA5 )
		{
			fputs( "Unexpected write beyond the eighth vertex\n", stderr );
			return 2;
		}
	}
	puts( "OK: eight ordered vertices, 384 payload bytes, 576 guard bytes unchanged" );
	return 0;
}
