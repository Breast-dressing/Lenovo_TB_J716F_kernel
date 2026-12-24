/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Temporary Lenovo TB-J716F bring-up diagnostic: write short boot-progress
 * markers directly into the bootloader's simple-framebuffer before any
 * DRM/fbcon driver has initialized.  Enabled only by
 * CONFIG_J716F_EARLY_DISPLAY_DIAG.
 */
#ifndef __ASM_J716F_EARLY_DISPLAY_IMPL_H
#define __ASM_J716F_EARLY_DISPLAY_IMPL_H

#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/font.h>
#include <linux/string.h>
#include <asm/cacheflush.h>

#define J716F_EARLY_FB_PHYS		0x9c000000ULL
#define J716F_EARLY_FB_WIDTH		2560U
#define J716F_EARLY_FB_HEIGHT		1600U
#define J716F_EARLY_FB_STRIDE		(J716F_EARLY_FB_WIDTH * sizeof(u32))
#define J716F_EARLY_FONT_WIDTH		8U
#define J716F_EARLY_FONT_HEIGHT		16U
#define J716F_EARLY_SCALE		3U
#define J716F_EARLY_CELL_WIDTH		(J716F_EARLY_FONT_WIDTH * J716F_EARLY_SCALE)
#define J716F_EARLY_CELL_HEIGHT		(J716F_EARLY_FONT_HEIGHT * J716F_EARLY_SCALE)
#define J716F_EARLY_BAND_ROWS		16U
#define J716F_EARLY_BAND_BYTES		(J716F_EARLY_BAND_ROWS * J716F_EARLY_FB_STRIDE)
#define J716F_EARLY_BANDS_PER_LINE	(J716F_EARLY_CELL_HEIGHT / J716F_EARLY_BAND_ROWS)
#define J716F_EARLY_FIRST_ROW		16U
#define J716F_EARLY_TEXT_X		16U
#define J716F_EARLY_BG_X		8U
#define J716F_EARLY_MAX_LINES		32U
#define J716F_EARLY_LOG_TOP		64U
#define J716F_EARLY_LOG_SCALE		2U
#define J716F_EARLY_LOG_CELL_WIDTH	(J716F_EARLY_FONT_WIDTH * J716F_EARLY_LOG_SCALE)
#define J716F_EARLY_LOG_CELL_HEIGHT	(J716F_EARLY_FONT_HEIGHT * J716F_EARLY_LOG_SCALE)
#define J716F_EARLY_LOG_COLS		(J716F_EARLY_FB_WIDTH / J716F_EARLY_LOG_CELL_WIDTH)
#define J716F_EARLY_LOG_ROWS		((J716F_EARLY_FB_HEIGHT - J716F_EARLY_LOG_TOP) / J716F_EARLY_LOG_CELL_HEIGHT)
#define J716F_EARLY_BG_COLOR		0xff000000U
#define J716F_EARLY_FG_COLOR		0xffffffffU

static unsigned int j716f_early_line __initdata;
static bool j716f_early_single_line __initdata;

static __init void j716f_early_display_line(const char *text)
{
	unsigned int len, max_chars, bg_width, band, row, ci, gx, sx;
	unsigned int stride_pixels = J716F_EARLY_FB_STRIDE / sizeof(u32);
	unsigned int line;

	if (j716f_early_single_line) {
		line = 0;
	} else {
		if (j716f_early_line >= J716F_EARLY_MAX_LINES)
			return;
		line = j716f_early_line;
	}
	if (font_vga_8x16.width != J716F_EARLY_FONT_WIDTH ||
	    font_vga_8x16.height != J716F_EARLY_FONT_HEIGHT ||
	    font_vga_8x16.charcount < 128)
		return;

	len = strlen(text);
	max_chars = (J716F_EARLY_FB_WIDTH - J716F_EARLY_TEXT_X -
		     (J716F_EARLY_TEXT_X - J716F_EARLY_BG_X)) /
		    J716F_EARLY_CELL_WIDTH;
	if (len > max_chars)
		len = max_chars;
	if (j716f_early_single_line)
		bg_width = J716F_EARLY_FB_WIDTH - J716F_EARLY_BG_X;
	else
		bg_width = (J716F_EARLY_TEXT_X - J716F_EARLY_BG_X) +
			   len * J716F_EARLY_CELL_WIDTH +
			   (J716F_EARLY_TEXT_X - J716F_EARLY_BG_X);

	for (band = 0; band < J716F_EARLY_BANDS_PER_LINE; band++) {
		unsigned int base_row = J716F_EARLY_FIRST_ROW +
			line * J716F_EARLY_CELL_HEIGHT +
			band * J716F_EARLY_BAND_ROWS;
		phys_addr_t phys = J716F_EARLY_FB_PHYS +
			(phys_addr_t)base_row * J716F_EARLY_FB_STRIDE;
		void *map = early_memremap(phys, J716F_EARLY_BAND_BYTES);
		volatile u32 *fb;

		if (!map)
			continue;
		fb = map;

		/* Opaque dark strip behind the marker text. */
		for (row = 0; row < J716F_EARLY_BAND_ROWS; row++)
			for (ci = J716F_EARLY_BG_X;
			     ci < J716F_EARLY_BG_X + bg_width; ci++)
				fb[row * stride_pixels + ci] = J716F_EARLY_BG_COLOR;

		for (ci = 0; ci < len; ci++) {
			unsigned char c = text[ci];
			const u8 *glyph;
			unsigned int x0 = J716F_EARLY_TEXT_X +
				ci * J716F_EARLY_CELL_WIDTH;

			if (c >= font_vga_8x16.charcount)
				continue;
			glyph = (const u8 *)font_vga_8x16.data +
				(size_t)c * J716F_EARLY_FONT_HEIGHT;

			for (row = 0; row < J716F_EARLY_BAND_ROWS; row++) {
				unsigned int line_row = band *
					J716F_EARLY_BAND_ROWS + row;
				unsigned int glyph_row =
					line_row / J716F_EARLY_SCALE;
				u8 bits = glyph[glyph_row];

				for (gx = 0; gx < J716F_EARLY_FONT_WIDTH; gx++) {
					if (!(bits & (0x80 >> gx)))
						continue;
					for (sx = 0; sx < J716F_EARLY_SCALE; sx++)
						fb[row * stride_pixels + x0 +
						   gx * J716F_EARLY_SCALE +
						   sx] = J716F_EARLY_FG_COLOR;
				}
			}
		}

		dcache_clean_poc((unsigned long)map,
				 (unsigned long)map + J716F_EARLY_BAND_BYTES);
		early_memunmap(map, J716F_EARLY_BAND_BYTES);
	}

	if (!j716f_early_single_line)
		j716f_early_line++;
}

static __init void j716f_early_display_status(const char *tag, int rc)
{
	char buf[48];

	if (rc)
		snprintf(buf, sizeof(buf), "%s FAIL %d", tag, rc);
	else
		snprintf(buf, sizeof(buf), "%s OK", tag);
	j716f_early_display_line(buf);
}

#endif /* __ASM_J716F_EARLY_DISPLAY_IMPL_H */
