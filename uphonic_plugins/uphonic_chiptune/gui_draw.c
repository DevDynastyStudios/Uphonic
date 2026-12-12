#define FONT_FIRST_CHAR 32
#define FONT_LAST_CHAR 126
#define FONT_COLUMNS 5
#define FONT_ROWS 8
#define FONT_ADVANCE 6

// 5x7 glyphs stored as columns, bit 0 on top. Bit 7 is the descender row.
static const uint8_t k_font[(FONT_LAST_CHAR - FONT_FIRST_CHAR + 1) * FONT_COLUMNS] =
{
	0x00, 0x00, 0x00, 0x00, 0x00, // space
	0x00, 0x00, 0x5F, 0x00, 0x00, // !
	0x00, 0x07, 0x00, 0x07, 0x00, // "
	0x14, 0x7F, 0x14, 0x7F, 0x14, // #
	0x24, 0x2A, 0x7F, 0x2A, 0x12, // $
	0x23, 0x13, 0x08, 0x64, 0x62, // %
	0x36, 0x49, 0x56, 0x20, 0x50, // &
	0x00, 0x08, 0x07, 0x03, 0x00, // '
	0x00, 0x1C, 0x22, 0x41, 0x00, // (
	0x00, 0x41, 0x22, 0x1C, 0x00, // )
	0x2A, 0x1C, 0x7F, 0x1C, 0x2A, // *
	0x08, 0x08, 0x3E, 0x08, 0x08, // +
	0x00, 0x80, 0x70, 0x30, 0x00, // ,
	0x08, 0x08, 0x08, 0x08, 0x08, // -
	0x00, 0x00, 0x60, 0x60, 0x00, // .
	0x20, 0x10, 0x08, 0x04, 0x02, // /
	0x3E, 0x51, 0x49, 0x45, 0x3E, // 0
	0x00, 0x42, 0x7F, 0x40, 0x00, // 1
	0x72, 0x49, 0x49, 0x49, 0x46, // 2
	0x21, 0x41, 0x49, 0x4D, 0x33, // 3
	0x18, 0x14, 0x12, 0x7F, 0x10, // 4
	0x27, 0x45, 0x45, 0x45, 0x39, // 5
	0x3C, 0x4A, 0x49, 0x49, 0x31, // 6
	0x41, 0x21, 0x11, 0x09, 0x07, // 7
	0x36, 0x49, 0x49, 0x49, 0x36, // 8
	0x46, 0x49, 0x49, 0x29, 0x1E, // 9
	0x00, 0x00, 0x14, 0x00, 0x00, // :
	0x00, 0x40, 0x34, 0x00, 0x00, // ;
	0x00, 0x08, 0x14, 0x22, 0x41, // <
	0x14, 0x14, 0x14, 0x14, 0x14, // =
	0x00, 0x41, 0x22, 0x14, 0x08, // >
	0x02, 0x01, 0x59, 0x09, 0x06, // ?
	0x3E, 0x41, 0x5D, 0x59, 0x4E, // @
	0x7C, 0x12, 0x11, 0x12, 0x7C, // A
	0x7F, 0x49, 0x49, 0x49, 0x36, // B
	0x3E, 0x41, 0x41, 0x41, 0x22, // C
	0x7F, 0x41, 0x41, 0x41, 0x3E, // D
	0x7F, 0x49, 0x49, 0x49, 0x41, // E
	0x7F, 0x09, 0x09, 0x09, 0x01, // F
	0x3E, 0x41, 0x41, 0x51, 0x73, // G
	0x7F, 0x08, 0x08, 0x08, 0x7F, // H
	0x00, 0x41, 0x7F, 0x41, 0x00, // I
	0x20, 0x40, 0x41, 0x3F, 0x01, // J
	0x7F, 0x08, 0x14, 0x22, 0x41, // K
	0x7F, 0x40, 0x40, 0x40, 0x40, // L
	0x7F, 0x02, 0x1C, 0x02, 0x7F, // M
	0x7F, 0x04, 0x08, 0x10, 0x7F, // N
	0x3E, 0x41, 0x41, 0x41, 0x3E, // O
	0x7F, 0x09, 0x09, 0x09, 0x06, // P
	0x3E, 0x41, 0x51, 0x21, 0x5E, // Q
	0x7F, 0x09, 0x19, 0x29, 0x46, // R
	0x26, 0x49, 0x49, 0x49, 0x32, // S
	0x03, 0x01, 0x7F, 0x01, 0x03, // T
	0x3F, 0x40, 0x40, 0x40, 0x3F, // U
	0x1F, 0x20, 0x40, 0x20, 0x1F, // V
	0x3F, 0x40, 0x38, 0x40, 0x3F, // W
	0x63, 0x14, 0x08, 0x14, 0x63, // X
	0x03, 0x04, 0x78, 0x04, 0x03, // Y
	0x61, 0x59, 0x49, 0x4D, 0x43, // Z
	0x00, 0x7F, 0x41, 0x41, 0x41, // [
	0x02, 0x04, 0x08, 0x10, 0x20, /* \ */
	0x00, 0x41, 0x41, 0x41, 0x7F, // ]
	0x04, 0x02, 0x01, 0x02, 0x04, // ^
	0x40, 0x40, 0x40, 0x40, 0x40, // _
	0x00, 0x03, 0x07, 0x08, 0x00, // `
	0x20, 0x54, 0x54, 0x78, 0x40, // a
	0x7F, 0x28, 0x44, 0x44, 0x38, // b
	0x38, 0x44, 0x44, 0x44, 0x28, // c
	0x38, 0x44, 0x44, 0x28, 0x7F, // d
	0x38, 0x54, 0x54, 0x54, 0x18, // e
	0x00, 0x08, 0x7E, 0x09, 0x02, // f
	0x18, 0xA4, 0xA4, 0x9C, 0x78, // g
	0x7F, 0x08, 0x04, 0x04, 0x78, // h
	0x00, 0x44, 0x7D, 0x40, 0x00, // i
	0x20, 0x40, 0x40, 0x3D, 0x00, // j
	0x7F, 0x10, 0x28, 0x44, 0x00, // k
	0x00, 0x41, 0x7F, 0x40, 0x00, // l
	0x7C, 0x04, 0x78, 0x04, 0x78, // m
	0x7C, 0x08, 0x04, 0x04, 0x78, // n
	0x38, 0x44, 0x44, 0x44, 0x38, // o
	0xFC, 0x18, 0x24, 0x24, 0x18, // p
	0x18, 0x24, 0x24, 0x18, 0xFC, // q
	0x7C, 0x08, 0x04, 0x04, 0x08, // r
	0x48, 0x54, 0x54, 0x54, 0x24, // s
	0x04, 0x04, 0x3F, 0x44, 0x24, // t
	0x3C, 0x40, 0x40, 0x20, 0x7C, // u
	0x1C, 0x20, 0x40, 0x20, 0x1C, // v
	0x3C, 0x40, 0x30, 0x40, 0x3C, // w
	0x44, 0x28, 0x10, 0x28, 0x44, // x
	0x4C, 0x90, 0x90, 0x90, 0x7C, // y
	0x44, 0x64, 0x54, 0x4C, 0x44, // z
	0x00, 0x08, 0x36, 0x41, 0x00, // {
	0x00, 0x00, 0x77, 0x00, 0x00, // |
	0x00, 0x41, 0x36, 0x08, 0x00, // }
	0x02, 0x01, 0x02, 0x04, 0x02, // ~
};

#pragma region Private API

// Rectangle decomposition of a glyph: fewest rects from filling rows first or columns first.
static int uct__partition_glyph(const uint8_t* columns, bool rows_first, FontRect* out)
{
	bool used[FONT_ROWS][FONT_COLUMNS] = { { false } };
	int count = 0;

	for(int row = 0; row < FONT_ROWS; row++)
	{
		for(int column = 0; column < FONT_COLUMNS; column++)
		{
			if(used[row][column] || !((columns[column] >> row) & 1))
				continue;

			int width = 1;
			int height = 1;
			#define LIT(r, c) (!used[r][c] && ((columns[c] >> (r)) & 1))
			if(rows_first)
			{
				while(column + width < FONT_COLUMNS && LIT(row, column + width))
					width++;

				for(bool grow = true; grow && row + height < FONT_ROWS;)
				{
					for(int i = 0; i < width && grow; i++)
						grow = LIT(row + height, column + i);

					height += grow ? 1 : 0;
				}
			}
			else
			{
				while(row + height < FONT_ROWS && LIT(row + height, column))
					height++;

				for(bool grow = true; grow && column + width < FONT_COLUMNS;)
				{
					for(int i = 0; i < height && grow; i++)
						grow = LIT(row + i, column + width);

					width += grow ? 1 : 0;
				}
			}
			#undef LIT

			for(int r = 0; r < height; r++)
				for(int c = 0; c < width; c++)
					used[row + r][column + c] = true;

			if(count < FONT_RECTS_PER_GLYPH)
				out[count] = (FontRect){ (uint8_t)column, (uint8_t)row, (uint8_t)width, (uint8_t)height };

			count++;
		}
	}

	return count;
}

#define CHECKER_CHUNK 32
#define CHECKER_FIRST_CHAR 1
#define CHECKER_GLYPHS 64

static FontGlyph k_pixel_glyphs[FONT_LAST_CHAR - FONT_FIRST_CHAR + 1];
static FontGlyph k_checker_glyphs[CHECKER_GLYPHS];
static uint8_t k_pixel_font_data[16 * 1024];
static uint8_t k_checker_font_data[16 * 1024];

static uint32_t g_pixel_font_id;
static uint32_t g_checker_font_id;
static bool g_fonts_loaded;

static void uct__load_fonts(void)
{
	if(g_fonts_loaded)
		return;

	g_fonts_loaded = true;

	const int pixel_count = FONT_LAST_CHAR - FONT_FIRST_CHAR + 1;
	for(int glyph = 0; glyph < pixel_count; glyph++)
	{
		const uint8_t* columns = &k_font[glyph * FONT_COLUMNS];
		FontRect by_rows[FONT_RECTS_PER_GLYPH], by_columns[FONT_RECTS_PER_GLYPH];
		const int row_count = uct__partition_glyph(columns, true, by_rows);
		const int column_count = uct__partition_glyph(columns, false, by_columns);
		const int count = row_count < column_count ? row_count : column_count;

		if(count > FONT_RECTS_PER_GLYPH)
			return;

		k_pixel_glyphs[glyph].count = (uint8_t)count;
		memcpy(k_pixel_glyphs[glyph].rects, row_count < column_count ? by_rows : by_columns, (size_t)count * sizeof(FontRect));
	}

	for(int glyph = 0; glyph < CHECKER_GLYPHS; glyph++)
	{
		const int length = (glyph & (CHECKER_CHUNK - 1)) + 1;
		const int first_lit = (glyph & CHECKER_CHUNK) ? 0 : 1;
		FontGlyph* out = &k_checker_glyphs[glyph];
		for(int column = first_lit ? 0 : 1; column < length; column += 2)
			out->rects[out->count++] = (FontRect){ (uint8_t)column, 0, 1, 1 };
	}

	const FontSource pixel_source =
	{
		.glyphs = k_pixel_glyphs, .glyph_count = pixel_count, .first_char = FONT_FIRST_CHAR,
		.cell_height = FONT_ROWS, .advance = FONT_ADVANCE, .notdef = '?' - FONT_FIRST_CHAR,
	};
	const FontSource checker_source =
	{
		.glyphs = k_checker_glyphs, .glyph_count = CHECKER_GLYPHS, .first_char = CHECKER_FIRST_CHAR,
		.cell_height = 1, .advance = CHECKER_CHUNK, .notdef = -1,
	};

	const size_t pixel_size = uct__font_build(k_pixel_font_data, sizeof(k_pixel_font_data), &pixel_source);
	if(pixel_size > 0)
		g_pixel_font_id = upl_font_load(k_pixel_font_data, pixel_size);

	const size_t checker_size = uct__font_build(k_checker_font_data, sizeof(k_checker_font_data), &checker_source);
	if(checker_size > 0)
		g_checker_font_id = upl_font_load(k_checker_font_data, checker_size);
}

#pragma endregion

#pragma region Public API

Leaf_Color gui_color(uint32_t color)
{
	if(color == GUI_NO_COLOR)
		return (Leaf_Color){ 0, 0, 0, 0 };

	return leaf_hex(color);
}

void gui_draw_fill_rect(const GuiPen* pen, int x, int y, int width, int height, uint32_t color)
{
	if(color == GUI_NO_COLOR || width <= 0 || height <= 0)
		return;

	upl_fill_rect(pen->x + x * pen->scale, pen->y + y * pen->scale, width * pen->scale, height * pen->scale, leaf_hex(color), 0.0f);
}

void gui_draw_pixel(const GuiPen* pen, int x, int y, uint32_t color)
{
	gui_draw_fill_rect(pen, x, y, 1, 1, color);
}

void gui_draw_rect(const GuiPen* pen, int x, int y, int width, int height, uint32_t color)
{
	gui_draw_hline(pen, x, y, width, color);
	gui_draw_hline(pen, x, y + height - 1, width, color);
	gui_draw_vline(pen, x, y, height, color);
	gui_draw_vline(pen, x + width - 1, y, height, color);
}

void gui_draw_hline(const GuiPen* pen, int x, int y, int length, uint32_t color)
{
	gui_draw_fill_rect(pen, x, y, length, 1, color);
}

void gui_draw_vline(const GuiPen* pen, int x, int y, int length, uint32_t color)
{
	gui_draw_fill_rect(pen, x, y, 1, length, color);
}

int gui_draw_text_width(const char* text, int scale)
{
	const int length = (int)strlen(text);
	if(length == 0)
		return 0;

	return (length * FONT_ADVANCE - 1) * scale;
}

void gui_draw_text(const GuiPen* pen, int x, int y, const char* text, uint32_t color, int scale)
{
	if(color == GUI_NO_COLOR || scale <= 0 || text[0] == '\0')
		return;

	uct__load_fonts();

	if(g_pixel_font_id != UPL_DEFAULT_FONT)
	{
		const int pixel = (int)(pen->scale * (float)scale + 0.5f);
		upl_draw_text(pen->x + x * pen->scale, pen->y + y * pen->scale, text, FONT_ROWS * pixel, g_pixel_font_id, leaf_hex(color));
		return;
	}

	// Fallback: draw each glyph as a few rectangles.
	for(; *text != '\0'; text++)
	{
		const int index = (*text < FONT_FIRST_CHAR || *text > FONT_LAST_CHAR ? '?' : *text) - FONT_FIRST_CHAR;
		const FontGlyph* glyph = &k_pixel_glyphs[index];
		for(int i = 0; i < glyph->count; i++)
		{
			const FontRect* r = &glyph->rects[i];
			gui_draw_fill_rect(pen, x + r->x * scale, y + r->y * scale, r->w * scale, r->h * scale, color);
		}

		x += FONT_ADVANCE * scale;
	}
}

void gui_draw_checker_hline(const GuiPen* pen, int x, int y, int length, bool first_lit, uint32_t color)
{
	if(color == GUI_NO_COLOR)
		return;

	uct__load_fonts();

	if(g_checker_font_id == UPL_DEFAULT_FONT)
	{
		for(int column = first_lit ? 0 : 1; column < length; column += 2)
			gui_draw_pixel(pen, x + column, y, color);

		return;
	}

	const int size = (int)(pen->scale + 0.5f);
	while(length > 0)
	{
		// Full chunks are even, so the pattern continues unbroken into the next chunk.
		const int chunk = length < CHECKER_CHUNK ? length : CHECKER_CHUNK;
		const char glyph[2] = { (char)(CHECKER_FIRST_CHAR + (chunk - 1) + (first_lit ? 0 : CHECKER_CHUNK)), '\0' };
		upl_draw_text(pen->x + x * pen->scale, pen->y + y * pen->scale, glyph, size, g_checker_font_id, leaf_hex(color));
		x += chunk;
		length -= chunk;
	}
}

void gui_draw_column_spans(const GuiPen* pen, int x, const int* lows, const int* highs, int count, uint32_t color)
{
	int start = 0;
	for(int column = 1; column <= count; column++)
	{
		if(column < count && lows[column] == lows[start] && highs[column] == highs[start])
			continue;

		gui_draw_fill_rect(pen, x + start, lows[start], column - start, highs[start] - lows[start] + 1, color);
		start = column;
	}
}

void gui_draw_text_centered(const GuiPen* pen, int center_x, int y, const char* text, uint32_t color, int scale)
{
	gui_draw_text(pen, center_x - gui_draw_text_width(text, scale) / 2, y, text, color, scale);
}

#pragma endregion
