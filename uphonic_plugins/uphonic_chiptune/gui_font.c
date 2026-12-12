#define FONT_RECTS_PER_GLYPH 16
#define FONT_TABLE_COUNT 7
#define FONT_DIRECTORY_SIZE (12 + 16 * FONT_TABLE_COUNT)

typedef struct
{
	uint8_t x, y, w, h;
} FontRect;

typedef struct
{
	uint8_t count;
	FontRect rects[FONT_RECTS_PER_GLYPH];
} FontGlyph;

typedef struct
{
	const FontGlyph* glyphs;
	int glyph_count;
	int first_char;
	int cell_height;
	int advance;
	int notdef;
} FontSource;

typedef struct
{
	uint8_t* data;
	size_t capacity;
	size_t size;
	bool overflow;
} FontWriter;

static void uct__font_u8(FontWriter* w, uint32_t value)
{
	if(w->size + 1 > w->capacity)
	{
		w->overflow = true;
		return;
	}

	w->data[w->size++] = (uint8_t)value;
}

static void uct__font_u16(FontWriter* w, uint32_t value)
{
	uct__font_u8(w, value >> 8);
	uct__font_u8(w, value);
}

static void uct__font_u32(FontWriter* w, uint32_t value)
{
	uct__font_u16(w, value >> 16);
	uct__font_u16(w, value);
}

static void uct__font_align4(FontWriter* w)
{
	while(w->size % 4 != 0)
	{
		uct__font_u8(w, 0);
	}
}

static void uct__font_write_glyph(FontWriter* w, const FontGlyph* glyph, int cell_height)
{
	const int contours = glyph ? glyph->count : 0;
	if(contours == 0)
		return;

	int x_min = 0x7FFF, y_min = 0x7FFF, x_max = -0x7FFF, y_max = -0x7FFF;
	for(int i = 0; i < contours; i++)
	{
		const FontRect* r = &glyph->rects[i];
		const int top = cell_height - r->y;
		x_min = r->x < x_min ? r->x : x_min;
		x_max = r->x + r->w > x_max ? r->x + r->w : x_max;
		y_min = top - r->h < y_min ? top - r->h : y_min;
		y_max = top > y_max ? top : y_max;
	}

	uct__font_u16(w, (uint32_t)contours);
	uct__font_u16(w, (uint32_t)x_min);
	uct__font_u16(w, (uint32_t)y_min);
	uct__font_u16(w, (uint32_t)x_max);
	uct__font_u16(w, (uint32_t)y_max);

	for(int i = 0; i < contours; i++)
	{
		uct__font_u16(w, (uint32_t)(i * 4 + 3));
	}

	uct__font_u16(w, 0);
	for(int i = 0; i < contours * 4; i++)
	{
		uct__font_u8(w, 0x01);
	}

	int previous_x = 0;
	for(int i = 0; i < contours; i++)
	{
		const FontRect* r = &glyph->rects[i];
		const int xs[4] = { r->x, r->x, r->x + r->w, r->x + r->w };
		for(int p = 0; p < 4; p++)
		{
			uct__font_u16(w, (uint32_t)(xs[p] - previous_x));
			previous_x = xs[p];
		}
	}

	int previous_y = 0;
	for(int i = 0; i < contours; i++)
	{
		const FontRect* r = &glyph->rects[i];
		const int top = cell_height - r->y;
		const int ys[4] = { top - r->h, top, top, top - r->h };
		for(int p = 0; p < 4; p++)
		{
			uct__font_u16(w, (uint32_t)(ys[p] - previous_y));
			previous_y = ys[p];
		}
	}
}

static size_t uct__font_build(uint8_t* out, size_t capacity, const FontSource* source)
{
	FontWriter writer = { out, capacity, 0, false };
	FontWriter* w = &writer;
	const int glyph_count = source->glyph_count + 1;
	const int last_char = source->first_char + source->glyph_count - 1;

	size_t table_offset[FONT_TABLE_COUNT];
	size_t table_length[FONT_TABLE_COUNT];
	static const char* const tags[FONT_TABLE_COUNT] = { "cmap", "glyf", "head", "hhea", "hmtx", "loca", "maxp" };
	enum { T_CMAP, T_GLYF, T_HEAD, T_HHEA, T_HMTX, T_LOCA, T_MAXP };

	for(int i = 0; i < FONT_DIRECTORY_SIZE; i++)
	{
		uct__font_u8(w, 0);
	}

	uint32_t glyph_offsets[256 + 1];
	if(glyph_count + 1 > (int)(sizeof(glyph_offsets) / sizeof(glyph_offsets[0])))
		return 0;

	table_offset[T_GLYF] = w->size;
	for(int g = 0; g < glyph_count; g++)
	{
		glyph_offsets[g] = (uint32_t)(w->size - table_offset[T_GLYF]);
		const FontGlyph* glyph = g == 0 ? (source->notdef >= 0 ? &source->glyphs[source->notdef] : NULL) : &source->glyphs[g - 1];
		uct__font_write_glyph(w, glyph, source->cell_height);
		uct__font_align4(w);
	}
	glyph_offsets[glyph_count] = (uint32_t)(w->size - table_offset[T_GLYF]);
	table_length[T_GLYF] = w->size - table_offset[T_GLYF];

	table_offset[T_LOCA] = w->size;
	for(int g = 0; g <= glyph_count; g++)
	{
		uct__font_u32(w, glyph_offsets[g]);
	}

	table_length[T_LOCA] = w->size - table_offset[T_LOCA];

	table_offset[T_HEAD] = w->size;
	uct__font_u32(w, 0x00010000);	// version
	uct__font_u32(w, 0x00010000);	// revision
	uct__font_u32(w, 0);	// checksum adjustment
	uct__font_u32(w, 0x5F0F3CF5);	// magic
	uct__font_u16(w, 0);	// flags
	uct__font_u16(w, (uint32_t)source->cell_height);	// units per em
	for(int i = 0; i < 4; i++)
	{
		uct__font_u32(w, 0);	// created, modified
	}

	uct__font_u16(w, 0);	// x min
	uct__font_u16(w, 0);	// y min
	uct__font_u16(w, (uint32_t)source->advance * 64);	// x max
	uct__font_u16(w, (uint32_t)source->cell_height);	// y max
	uct__font_u16(w, 0);	// mac style
	uct__font_u16(w, 1);	// lowest rec ppem
	uct__font_u16(w, 2);	// direction hint
	uct__font_u16(w, 1);	// 32 bit loca offsets
	uct__font_u16(w, 0);	// glyph data format
	table_length[T_HEAD] = w->size - table_offset[T_HEAD];

	table_offset[T_HHEA] = w->size;
	uct__font_u32(w, 0x00010000);
	uct__font_u16(w, (uint32_t)source->cell_height);	// ascender
	uct__font_u16(w, 0);	// descender
	uct__font_u16(w, 0);	// line gap
	uct__font_u16(w, (uint32_t)source->advance);	// advance width max
	uct__font_u16(w, 0);	// min left side bearing
	uct__font_u16(w, 0);	// min right side bearing
	uct__font_u16(w, (uint32_t)source->advance);	// x max extent
	uct__font_u16(w, 1);	// caret slope rise
	for(int i = 0; i < 6; i++)
	{
		uct__font_u16(w, 0);	// caret slope run, caret offset, reserved
	}

	uct__font_u16(w, 0);	// metric data format
	uct__font_u16(w, (uint32_t)glyph_count);	// number of h metrics
	table_length[T_HHEA] = w->size - table_offset[T_HHEA];

	table_offset[T_HMTX] = w->size;
	for(int g = 0; g < glyph_count; g++)
	{
		uct__font_u16(w, (uint32_t)source->advance);
		uct__font_u16(w, 0);
	}
	table_length[T_HMTX] = w->size - table_offset[T_HMTX];

	table_offset[T_MAXP] = w->size;
	uct__font_u32(w, 0x00010000);
	uct__font_u16(w, (uint32_t)glyph_count);
	uct__font_u16(w, 4 * FONT_RECTS_PER_GLYPH);	// max points
	uct__font_u16(w, FONT_RECTS_PER_GLYPH);	// max contours
	for(int i = 0; i < 11; i++)
	{
		uct__font_u16(w, 0);
	}

	table_length[T_MAXP] = w->size - table_offset[T_MAXP];

	table_offset[T_CMAP] = w->size;
	uct__font_u16(w, 0);	// version
	uct__font_u16(w, 1);	// table count
	uct__font_u16(w, 3);	// platform: Windows
	uct__font_u16(w, 1);	// encoding: Unicode BMP
	uct__font_u32(w, 12);	// subtable offset
	uct__font_u16(w, 4);	// format
	uct__font_u16(w, 32);	// length: 16 + 4 arrays of 2 segments
	uct__font_u16(w, 0);	// language
	uct__font_u16(w, 4);	// segment count * 2
	uct__font_u16(w, 4);	// search range
	uct__font_u16(w, 1);	// entry selector
	uct__font_u16(w, 0);	// range shift
	uct__font_u16(w, (uint32_t)last_char);
	uct__font_u16(w, 0xFFFF);
	uct__font_u16(w, 0);	// reserved pad
	uct__font_u16(w, (uint32_t)source->first_char);
	uct__font_u16(w, 0xFFFF);
	uct__font_u16(w, (uint32_t)((1 - source->first_char) & 0xFFFF));
	uct__font_u16(w, 1);
	uct__font_u16(w, 0);
	uct__font_u16(w, 0);
	table_length[T_CMAP] = w->size - table_offset[T_CMAP];

	if(w->overflow)
		return 0;

	w->size = 0;
	uct__font_u32(w, 0x00010000);
	uct__font_u16(w, FONT_TABLE_COUNT);
	uct__font_u16(w, 64);
	uct__font_u16(w, 2);
	uct__font_u16(w, FONT_TABLE_COUNT * 16 - 64);
	for(int t = 0; t < FONT_TABLE_COUNT; t++)
	{
		for(int c = 0; c < 4; c++)
		{
			uct__font_u8(w, (uint32_t)tags[t][c]);
		}

		uct__font_u32(w, 0);
		uct__font_u32(w, (uint32_t)table_offset[t]);
		uct__font_u32(w, (uint32_t)table_length[t]);
	}

	return w->overflow ? 0 : table_offset[T_CMAP] + table_length[T_CMAP];
}
