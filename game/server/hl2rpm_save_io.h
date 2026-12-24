#pragma once

struct RPMSaveBlock
{
	const void *data;
	unsigned bytes;
};

// The worker receives only immutable bytes from one simulation tick.
// No engine objects, search-path writes, or entity access off the main thread.
// Returns zero on success, or an OS error. Only sanitized ASCII slots are valid.
unsigned long RPMWriteSnapshot( const char *gameDir, const char *slot, bool rotate,
	const void *header, unsigned headerBytes, const RPMSaveBlock *blocks, unsigned count, bool promote );
