#pragma once

#ifndef TLZO_H
#define TLZO_H

#include "tcommon.h"

#include <cstddef>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace TLzo {

//! Decompresses an LZO1X stream, as written by lzo1x_1_compress, into dst.
//! Every read and write is bounds-checked. Returns true only when the whole
//! input is consumed up to the end marker and exactly dstSize bytes are
//! written.
DVAPI bool decompress(const unsigned char *src, size_t srcSize,
                      unsigned char *dst, size_t dstSize);

}  // namespace TLzo

#endif
