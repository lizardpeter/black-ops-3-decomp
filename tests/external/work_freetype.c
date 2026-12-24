/* Every font of fonts.py opened, measured, hinted and drawn in every way, then cut and damaged. */
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include FT_OUTLINE_H
#include FT_BITMAP_H
#include FT_LCD_FILTER_H
#include FT_ADVANCES_H
#include FT_TRIGONOMETRY_H
#include FT_GLYPH_H
#include FT_STROKER_H
#include FT_MULTIPLE_MASTERS_H
#include FT_TRUETYPE_IDS_H
#include FT_TRUETYPE_TABLES_H
#include FT_SFNT_NAMES_H
#include FT_BDF_H
#include FT_CID_H
#include FT_PFR_H
#include FT_WINFONTS_H
#include FT_TYPE1_TABLES_H
#include FT_XFREE86_H
#include FT_GASP_H
#include FT_AUTOHINTER_H
#include FT_CFF_DRIVER_H
#include FT_TRUETYPE_DRIVER_H
#include FT_SYNTHESIS_H
#include FT_INTERNAL_OBJECTS_H
#include FT_INTERNAL_STREAM_H
#include "work.h"
#include <setjmp.h>
extern void *malloc(size_t);
extern void *realloc(void *, size_t);
extern void free(void *);
extern void *memcpy(void *, const void *, size_t);
extern void *memset(void *, int, size_t);
static void *Get(FT_Memory m, long n) { return malloc(n); }
static void Release(FT_Memory m, void *p) { free(p); }
static void *Change(FT_Memory m, long was, long n, void *p) { return realloc(p, n); }
static struct FT_MemoryRec_ s_memory = {0, Get, Release, Change};
static FT_Library s_library;
static u32 s_sum;
static u8 s_file[400000];

static unsigned long ReadAt(FT_Stream s, unsigned long at, unsigned char *to, unsigned long n)
{
	if (at > s->size)
		return n ? 0 : 1;
	if (n > s->size - at)
		n = s->size - at;
	if (n)
		memcpy(to, (u8 *)s->descriptor.pointer + at, n);
	return n;
}
static void Close(FT_Stream s) {}

static void Sum(FT_Face f)
{
	int i;
	FT_GlyphSlot g = f->glyph;
	s_sum = s_sum * 31 + g->advance.x + g->metrics.width;
	for (i = 0; g->format == FT_GLYPH_FORMAT_BITMAP && g->bitmap.buffer && i < g->bitmap.rows * (g->bitmap.pitch < 0 ? -g->bitmap.pitch : g->bitmap.pitch); i++)
		s_sum = s_sum * 31 + g->bitmap.buffer[i];
}
static int s_move(const FT_Vector *a, void *u) { s_sum += a->x; return 0; }
static int s_cubic(const FT_Vector *a, const FT_Vector *b, const FT_Vector *c, void *u) { s_sum += a->x + b->y + c->x; return 0; }
static int s_conic(const FT_Vector *a, const FT_Vector *b, void *u) { s_sum += a->x + b->y; return 0; }

/* One glyph, by one of the ways there are. */
static void Glyph(FT_Face f, u32 glyph, int way)
{
	static const int flags[] = {FT_LOAD_DEFAULT, FT_LOAD_NO_HINTING, FT_LOAD_FORCE_AUTOHINT, FT_LOAD_TARGET_MONO, FT_LOAD_TARGET_LIGHT, FT_LOAD_TARGET_LCD, FT_LOAD_TARGET_LCD_V, FT_LOAD_NO_SCALE,
		FT_LOAD_NO_BITMAP, FT_LOAD_VERTICAL_LAYOUT, FT_LOAD_FORCE_AUTOHINT | FT_LOAD_TARGET_LCD, FT_LOAD_FORCE_AUTOHINT | FT_LOAD_TARGET_MONO, FT_LOAD_NO_RECURSE, FT_LOAD_PEDANTIC,
		FT_LOAD_IGNORE_TRANSFORM, FT_LOAD_LINEAR_DESIGN, FT_LOAD_FORCE_AUTOHINT | FT_LOAD_TARGET_LCD_V, FT_LOAD_ADVANCE_ONLY, FT_LOAD_SBITS_ONLY, FT_LOAD_NO_AUTOHINT, FT_LOAD_CROP_BITMAP, FT_LOAD_FORCE_AUTOHINT | FT_LOAD_VERTICAL_LAYOUT};
	static const int modes[] = {FT_RENDER_MODE_NORMAL, FT_RENDER_MODE_MONO, FT_RENDER_MODE_LCD, FT_RENDER_MODE_LCD_V, FT_RENDER_MODE_LIGHT};
	FT_GlyphSlot g = f->glyph;
	if (FT_Load_Glyph(f, glyph, flags[way % 22] | (way % 3 == 0 && way % 22 != 7 && way % 22 != 12 ? FT_LOAD_RENDER : 0)))
		return;
	Sum(f);
	if (g->format == FT_GLYPH_FORMAT_OUTLINE) {
		FT_Outline_Funcs ways = {s_move, s_move, s_conic, s_cubic, way % 5, way % 7};
		FT_BBox box;
		FT_Outline_Check(&g->outline), FT_Outline_Get_CBox(&g->outline, &box), FT_Outline_Get_Orientation(&g->outline);
		if (way % 4 == 1) FT_Outline_Decompose(&g->outline, &ways, 0);
		if (way % 9 == 1) FT_Outline_Embolden(&g->outline, 40);
		if (way % 11 == 2) g->outline.flags ^= FT_OUTLINE_EVEN_ODD_FILL;
		if (way % 13 == 3) g->outline.flags |= FT_OUTLINE_IGNORE_DROPOUTS;
		if (way % 13 == 4) g->outline.flags |= FT_OUTLINE_SMART_DROPOUTS | FT_OUTLINE_INCLUDE_STUBS;
		if (way % 13 == 5) g->outline.flags |= FT_OUTLINE_HIGH_PRECISION;
		if (way % 22 != 7 && way % 22 != 12 && !FT_Render_Glyph(g, modes[(way / 22 + way) % 5]))
			Sum(f);
	} else if (g->format == FT_GLYPH_FORMAT_BITMAP) {
		FT_Bitmap b;
		FT_Bitmap_New(&b);
		if (!FT_Bitmap_Convert(s_library, &g->bitmap, &b, 1 + way % 4)) FT_Bitmap_Convert(s_library, &g->bitmap, &b, 1);
		FT_Bitmap_Done(s_library, &b);
	}
}
static void Tables(FT_Face f)
{
	FT_ULong c;
	FT_UInt glyph;
	FT_Vector k;
	FT_Fixed advances[8];
	char name[60];
	const char *text, *other;
	int i, j, n;
	for (i = 0; i < f->num_charmaps; i++) {
		if (FT_Set_Charmap(f, f->charmaps[i]))
			continue;
		for (n = 0, c = FT_Get_First_Char(f, &glyph); glyph && n < 260; n++)
			s_sum = s_sum * 31 + c + glyph, c = FT_Get_Next_Char(f, c, &glyph);
		for (j = 0; j < 40; j++)
			s_sum += FT_Get_Char_Index(f, j < 20 ? j * 13 : j < 30 ? 0x8140 + Random(600) : Random(0x20000));
		FT_Get_CMap_Format(f->charmaps[i]), FT_Get_CMap_Language_ID(f->charmaps[i]);
	}
	FT_Select_Charmap(f, FT_ENCODING_UNICODE), FT_Select_Charmap(f, FT_ENCODING_ADOBE_CUSTOM), FT_Select_Charmap(f, FT_ENCODING_MS_SYMBOL), FT_Select_Charmap(f, FT_ENCODING_UNICODE);
	FT_Face_GetCharVariantIndex(f, 65, 0xFE00), FT_Face_GetCharVariantIndex(f, 0x4E10, 0xE0100), FT_Face_GetCharVariantIsDefault(f, 0x2030, 0xFE00), FT_Face_GetVariantSelectors(f), FT_Face_GetVariantsOfChar(f, 65), FT_Face_GetCharsOfVariant(f, 0xFE00), FT_Face_GetCharsOfVariant(f, 0xE0100);
	for (i = 0; i < 12; i++)
		FT_Get_Kerning(f, i, i + 1, i % 3, &k);
	FT_Get_Kerning(f, FT_Get_Char_Index(f, 'A'), FT_Get_Char_Index(f, 'V'), 0, &k);
	FT_Get_Advances(f, 0, f->num_glyphs < 8 ? f->num_glyphs : 8, FT_LOAD_NO_SCALE, advances), FT_Get_Advances(f, 0, f->num_glyphs < 8 ? f->num_glyphs : 8, FT_ADVANCE_FLAG_FAST_ONLY | FT_LOAD_VERTICAL_LAYOUT, advances), FT_Get_Advance(f, 1, FT_LOAD_NO_HINTING, advances);
	for (i = 0; i < f->num_glyphs; i += 1 + f->num_glyphs / 20)
		if (!FT_Get_Glyph_Name(f, i, name, i % 5 ? 60 : 4)) FT_Get_Name_Index(f, name);
	FT_Get_Name_Index(f, "nothing"), FT_Get_Postscript_Name(f), FT_Get_X11_Font_Format(f), FT_Get_Gasp(f, 12);
	for (i = 0; i < 8; i++)
		FT_Get_Sfnt_Table(f, i);
	{
		FT_SfntName one;
		FT_ULong size = 60, tag;
		FT_WinFNT_HeaderRec h;
		PS_FontInfoRec info;
		PS_PrivateRec secret;
		BDF_PropertyRec property;
		FT_Int supplement;
		FT_Bool keyed;
		FT_UInt cid;
		for (i = 0; i < (int)FT_Get_Sfnt_Name_Count(f) && i < 9; i++) FT_Get_Sfnt_Name(f, i, &one);
		FT_Load_Sfnt_Table(f, FT_MAKE_TAG('h', 'e', 'a', 'd'), 4, (FT_Byte *)name, &size), size = 0, FT_Load_Sfnt_Table(f, 0, 0, 0, &size), FT_Sfnt_Table_Info(f, 3, &tag, &size);
		FT_Get_WinFNT_Header(f, &h), FT_Get_PS_Font_Info(f, &info), FT_Get_PS_Font_Private(f, &secret), FT_Has_PS_Glyph_Names(f);
		for (i = 0; i < 20; i++) FT_Get_PS_Font_Value(f, i, i, name, i % 3 ? 50 : 2);
		FT_Get_BDF_Charset_ID(f, &text, &other), FT_Get_BDF_Property(f, "PIXEL_SIZE", &property), FT_Get_BDF_Property(f, "FAMILY_NAME", &property), FT_Get_BDF_Property(f, "NOTHING", &property);
		FT_Get_CID_Registry_Ordering_Supplement(f, &text, &other, &supplement), FT_Get_CID_Is_Internally_CID_Keyed(f, &keyed), FT_Get_CID_From_Glyph_Index(f, 5, &cid);
	}
}
static void Variations(FT_Face f, int i)
{
	FT_MM_Var *v = 0;
	FT_Multi_Master m;
	FT_Fixed to[4] = {0x10000 * (100 + 200 * (i % 5)), 0x10000 * (50 + 30 * (i % 6)), 0, 0}, mixed[4] = {(i % 5 - 2) * 0x8000, (i % 3 - 1) * 0x10000, 0, 0};
	if (FT_Get_MM_Var(f, &v) == 0) {
		FT_Set_Var_Design_Coordinates(f, 2, to);
		if (i % 2) FT_Set_Var_Blend_Coordinates(f, 2, mixed);
		s_memory.free(&s_memory, v);
	}
	FT_Get_Multi_Master(f, &m), FT_Set_MM_Design_Coordinates(f, 2, (FT_Long *)to), FT_Set_MM_Blend_Coordinates(f, 2, mixed);
}
static void Font(const u8 *data, u32 size, int i, int many)
{
	static const int sizes[] = {12, 16, 9, 24, 40, 14, 18, 7, 70, 200};
	FT_Open_Args a;
	FT_StreamRec stream;
	FT_Face f;
	FT_Matrix turn = {0xF000, 0x3000, -0x3000, 0xF000};
	FT_Vector move = {30, -20};
	int k, step, s;
	memset(&a, 0, sizeof a), memset(&stream, 0, sizeof stream);
	if (i % 3 == 2) {
		stream.size = size, stream.descriptor.pointer = (void *)data, stream.read = ReadAt, stream.close = Close;
		a.flags = FT_OPEN_STREAM, a.stream = &stream;
	} else
		a.flags = FT_OPEN_MEMORY, a.memory_base = data, a.memory_size = size;
	if (!FT_Open_Face(s_library, &a, -1, &f)) FT_Done_Face(f);
	if (i % 3 == 2) memset(&stream, 0, sizeof stream), stream.size = size, stream.descriptor.pointer = (void *)data, stream.read = ReadAt, stream.close = Close;
	if (FT_Open_Face(s_library, &a, i % 7 == 6, &f))
		return;
	Tables(f);
	for (s = 0; s < (many ? 5 : 2); s++) {
		int px = sizes[(i + s) % 10];
		FT_Size_RequestRec r = {s % 5, px * 64, i % 2 ? px * 80 : 0, s % 2 ? 72 : 0, s % 2 ? 96 : 0};
		if (f->num_fixed_sizes && s % 2 == 0)
			FT_Select_Size(f, s / 2 % f->num_fixed_sizes);
		else if (s == 3)
			FT_Request_Size(f, &r);
		else
			FT_Set_Pixel_Sizes(f, i % 4 == 1 ? px + 5 : 0, px);
		if (s == 2) FT_Set_Char_Size(f, 0, px * 64, 90, 72);
		if (s == 4) FT_Set_Transform(f, &turn, &move);
		if (FT_HAS_MULTIPLE_MASTERS(f)) Variations(f, i + s);
		step = 1 + f->num_glyphs / (many ? 45 : 12);
		for (k = Random(step); k < f->num_glyphs; k += step)
			Glyph(f, k, i * 5 + s * 7 + k);
		for (k = 0; k < 3; k++)
			Glyph(f, FT_Get_Char_Index(f, "Aox"[k]), i + s + k * 5);
	}
	{
		FT_Size other;
		if (!FT_New_Size(f, &other)) FT_Activate_Size(other), FT_Set_Pixel_Sizes(f, 0, 20), Glyph(f, 1, i), FT_Done_Size(other);
	}
	if (i % 5 < 3) { /* the metrics, or for i % 5 of 2 the font itself, which isn't any */
		u32 count, length = 0;
		for (count = 0; Input(count, &length); count++)
			;
		if (i % 5 < 2) a.flags = FT_OPEN_MEMORY, a.memory_base = Input(count - 1 - i % 5, &length), a.memory_size = length;
		FT_Attach_Stream(f, &a);
		for (k = 0; k < 30; k++) FT_Get_Kerning(f, FT_Get_Char_Index(f, 65 + k), FT_Get_Char_Index(f, 97 + k), k % 3, &move);
		FT_Get_Track_Kerning(f, 0x100000, -1 - i % 4, (FT_Fixed *)&k), FT_Get_Track_Kerning(f, 0x10000, -2, (FT_Fixed *)&k), FT_Get_Track_Kerning(f, 0x1000000, -2, (FT_Fixed *)&k);
	}
	FT_Reference_Face(f), FT_Done_Face(f);
	FT_Done_Face(f);
}
static void Numbers(int i)
{
	FT_Long a = Random(0) >> i % 31, b = Random(0) >> i % 29, c = Random(0) >> i % 23;
	FT_Vector v = {a >> 8, b >> 8};
	FT_Matrix m = {a >> 6, b >> 9, c >> 9, (b >> 5) + 1};
	FT_Fixed length;
	FT_Angle angle;
	if (i & 1) a = -a;
	if (i & 2) b = -b;
	FT_MulDiv(a, b, c), FT_MulDiv(a, b, 0), FT_MulDiv(i % 100, i % 90, 1 + i % 7), FT_MulDiv_No_Round(a, b, c | 1), FT_MulFix(a, b), FT_DivFix(a, b), FT_DivFix(a, 0), FT_RoundFix(a), FT_CeilFix(a), FT_FloorFix(b), FT_Hypot(a >> 4, b >> 4), FT_MSB(c | 1);
	FT_Matrix_Invert(&m), FT_Vector_Transform(&v, &m), FT_Vector_Polarize(&v, &length, &angle), FT_Sin(a), FT_Cos(b), FT_Tan(a), FT_Atan2(a, b), FT_Vector_Unit(&v, angle), FT_Vector_Rotate(&v, angle), FT_Vector_Length(&v), FT_Vector_From_Polar(&v, length, angle), FT_Angle_Diff(a, b);
	ft_corner_orientation(a >> 12, b >> 12, c >> 12, a >> 14), ft_corner_is_flat(a >> 18, b >> 18, c >> 18, a >> 19), ft_corner_is_flat(100, 100, 100 + i % 9, 101);
}
static jmp_buf s_back;
static int s_crashes;
static void Library(void)
{
	FT_New_Library(&s_memory, &s_library), FT_Add_Default_Modules(s_library), FT_Library_SetLcdFilter(s_library, FT_LCD_FILTER_LIGHT);
}
/* 2.5.0 crashes on some damaged fonts: then with a new library. */
static void Try(const u8 *data, u32 size, int i, int many)
{
	if (setjmp(s_back)) {
		FailAllocation(0), s_crashes++, Library();
		return;
	}
	Font(data, size, i, many);
}
__declspec(dllexport) int Work(void)
{
	int i, k, n = 0;
	u32 size;
	const u8 *data;
	for (n = 0; Input(n, &size); n++)
		;
	n -= 2; /* metrics */
	for (i = 0; i < 600; i++)
		Numbers(i);
	Library(), Guard(s_back);
	for (i = 0; i < 3 * n; i++) {
		Processor(i);
		data = Input(i % n, &size), Try(data, size, i, 1);
		if (size > sizeof s_file)
			continue;
		for (k = 0; k < 6; k++) { /* damaged, mostly at the front, where the tables are; and cut */
			int t;
			memcpy(s_file, data, size);
			for (t = 0; t < 1 + k; t++)
				s_file[data[14] == ' ' && data[10] == '-' ? size * 3 / 5 + Random(size * 2 / 5) : Random(k % 2 ? size : size < 700 ? size : 700)] ^= 1 << Random(8); /* not a CID font's text: with a bad FontMatrix 2.5.0 takes what's on the stack */
			Try(s_file, k == 5 ? Random(size) : size, i + k, 0);
		}
		FailAllocation(1 + Random(120)), Try(data, size, i, 0), FailAllocation(0);
	}
	FT_Done_Library(s_library), Guard(0);
	return s_crashes;
}
