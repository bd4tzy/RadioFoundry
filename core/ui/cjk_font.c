// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Lookup in the generated CJK face: a sorted array of the code points it has, and a glyph per entry, so a character
// costs a binary search and no RAM. cjk_font_data.c is built by tools/cjkfont.py from the catalogs themselves; this
// file is the search, and stays small on purpose. CONFIG_CJK_FACE_FLASH keeps the face in program flash outside the
// app image instead (a blob tools/cjkblob.py packs): the generated table is then not linked at all.
#include <stddef.h>
#include "cjk_font.h"

#if CONFIG_CJK_FACE_FLASH
#define CJK_BLOB_MAGIC		0x464B4A43u	// "CJKF", read as a little-endian u32
#define CJK_BLOB_VERSION	1u
#define CJK_BLOB_HEADER		32u

static uint32_t cjk_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// The blob's header (tools/cjkblob.py): magic, version, glyph size, count, code-point table offset, glyph bits offset,
// body length and the additive sum of the body. Validated once: a radio the blob was never written to, or a write that
// went wrong, reads as no face (boxes), not as glyphs from another layout
static int cjk_blob_valid(void)
{
	static int state;			// 0 unknown, 1 valid, -1 invalid
	const uint8_t *p = (const uint8_t *)CJK_FACE_FLASH_ADDR;
	uint32_t count, cp_off, bits_off, body_len, sum = 0;
	if (state)
		return state > 0;
	count = cjk_le32(p + 12);
	cp_off = cjk_le32(p + 16);
	bits_off = cjk_le32(p + 20);
	body_len = cjk_le32(p + 24);
	// the count bound first: it keeps the offsets and the body length below from wrapping
	if (cjk_le32(p) != CJK_BLOB_MAGIC || cjk_le32(p + 4) != CJK_BLOB_VERSION
			|| cjk_le32(p + 8) != CJK_FONT_BYTES || count == 0
			|| count > (CJK_FACE_FLASH_SIZE - CJK_BLOB_HEADER) / (CJK_FONT_BYTES + 2u)
			|| cp_off != CJK_BLOB_HEADER
			|| bits_off != ((CJK_BLOB_HEADER + 2u * count + 3u) & ~3u)
			|| body_len != bits_off - CJK_BLOB_HEADER + CJK_FONT_BYTES * count
			|| body_len + CJK_BLOB_HEADER > CJK_FACE_FLASH_SIZE)
		goto bad;
	for (uint32_t i = 0; i < body_len; i++)
		sum += p[CJK_BLOB_HEADER + i];
	if (sum != cjk_le32(p + 28))
		goto bad;
	state = 1;
	return 1;
bad:
	state = -1;
	return 0;
}
#endif

const uint8_t *cjk_font_glyph(uint32_t cp)
{
#if CONFIG_CJK_FACE_FLASH
	// the blob in program flash (board.mk CJK_FACE_FLASH_ADDR), tools/cjkblob.py
	const uint8_t *p;
	uint16_t count, lo, hi;
	if (cp > 0xFFFF || !cjk_blob_valid())
		return NULL;			// the table holds the BMP only: every CJK block is below it
	p = (const uint8_t *)CJK_FACE_FLASH_ADDR;
	count = (uint16_t)cjk_le32(p + 12);
	lo = 0;
	hi = count;
	while (lo < hi) {
		uint16_t mid = (uint16_t)((lo + hi) / 2u);
		uint16_t at = (uint16_t)(p[CJK_BLOB_HEADER + 2u * mid] | ((uint16_t)p[CJK_BLOB_HEADER + 2u * mid + 1u] << 8));
		if (at == (uint16_t)cp)
			return p + cjk_le32(p + 20) + (size_t)mid * CJK_FONT_BYTES;
		if (at < (uint16_t)cp)
			lo = (uint16_t)(mid + 1u);
		else
			hi = mid;
	}
#elif CONFIG_CJK_TEXT
	// core/ui/cjk_font_data.c, built by tools/cjkfont.py
	extern const uint16_t cjk_font_cp[];
	extern const uint8_t cjk_font_bits[];
	extern const uint16_t cjk_font_count;
	if (cp > 0xFFFF)
		return NULL;			// the table holds the BMP only: every CJK block is below it
	uint16_t lo = 0, hi = cjk_font_count;
	while (lo < hi) {
		uint16_t mid = (uint16_t)((lo + hi) / 2u);
		uint16_t at = cjk_font_cp[mid];
		if (at == (uint16_t)cp)
			return cjk_font_bits + (size_t)mid * CJK_FONT_BYTES;
		if (at < (uint16_t)cp)
			lo = (uint16_t)(mid + 1u);
		else
			hi = mid;
	}
#endif
	return NULL;			// no table built (CONFIG_CJK_TEXT off): the text layer draws a box
}
