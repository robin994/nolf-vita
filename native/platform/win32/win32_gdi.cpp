// Il GDI dei font del motore (fntdraw.cpp): un solo DC di memoria, un DIB a
// 16 bit e testo bianco su nero, disegnato da stb_truetype con il font del
// pacchetto (app0:font.ttf) al posto di quelli di Windows.
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "win32_internal.h"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb_truetype.h"

namespace {
enum { kFont = 0x464f4e54, kDib = 0x44494230, kBrush = 0x42525348 };
struct Obj { int kind; int height; bool bold; int w, h, stride; unsigned short* bits; };
struct DC { Obj* font; Obj* dib; Obj* brush; int extra; };
Obj s_Brush = { kBrush };
std::vector<unsigned char> g_File; stbtt_fontinfo g_Info; int g_State;
bool Ready()
{
	if (!g_State)
	{
		g_State = -1;
		FILE* f = fopen("app0:font.ttf", "rb");
		if (f)
		{
			fseek(f, 0, SEEK_END); g_File.resize(ftell(f)); fseek(f, 0, SEEK_SET);
			if (fread(g_File.data(), 1, g_File.size(), f) == g_File.size() && stbtt_InitFont(&g_Info, g_File.data(), 0)) g_State = 1;
			fclose(f);
		}
		if (g_State < 0) nolf_log("GDI: app0:font.ttf non disponibile, testo di sistema vuoto");
	}
	return g_State > 0;
}
int Height(Obj* f) { int h = f && f->height ? abs(f->height) : 16; return h; }
float Scale(Obj* f) { return f && f->height < 0 ? stbtt_ScaleForMappingEmToPixels(&g_Info, Height(f)) : stbtt_ScaleForPixelHeight(&g_Info, Height(f)); }
int Advance(DC* d, float s, int c) { int a, l; stbtt_GetCodepointHMetrics(&g_Info, c, &a, &l); return (int)floorf(a * s + 0.5f) + d->extra; }
}

extern "C" {
HDC WINAPI CreateCompatibleDC(HDC) { return (HDC)calloc(1, sizeof(DC)); }
BOOL WINAPI DeleteDC(HDC d) { free(d); return TRUE; }
HDC WINAPI GetDC(HWND) { static DC s; return (HDC)&s; }
int WINAPI ReleaseDC(HWND, HDC) { return 1; }
HGDIOBJ WINAPI SelectObject(HDC h, HGDIOBJ o)
{
	DC* d = (DC*)h; Obj* n = (Obj*)o;
	if (!d || !n) return NULL;
	Obj** slot = n->kind == kFont ? &d->font : n->kind == kDib ? &d->dib : &d->brush;
	Obj* old = *slot; *slot = n; return (HGDIOBJ)old;
}
COLORREF WINAPI SetTextColor(HDC, COLORREF c) { return c; }
COLORREF WINAPI SetBkColor(HDC, COLORREF c) { return c; }
int WINAPI SetBkMode(HDC, int m) { return m; }
int WINAPI SetTextCharacterExtra(HDC h, int e) { DC* d = (DC*)h; int o = d->extra; d->extra = e; return o; }
int WINAPI GetTextCharacterExtra(HDC h) { return ((DC*)h)->extra; }
BOOL nolf_gdi_delete(HANDLE h)
{
	Obj* o = (Obj*)h; if (!o || (o->kind != kFont && o->kind != kDib)) return FALSE;
	o->kind = 0; free(o->bits); free(o); return TRUE;
}
BOOL WINAPI Rectangle(HDC h, int l, int t, int r, int b)
{
	Obj* o = ((DC*)h)->dib; if (!o) return FALSE;
	for (int y = t < 0 ? 0 : t; y < b && y < o->h; ++y) for (int x = l < 0 ? 0 : l; x < r && x < o->w; ++x) o->bits[y * o->stride + x] = 0;
	return TRUE;
}
HFONT WINAPI CreateFontA(int h, int, int, int, int weight, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCSTR)
{ Obj* o = (Obj*)calloc(1, sizeof(Obj)); o->kind = kFont; o->height = h; o->bold = weight >= FW_BOLD; return (HFONT)o; }
HBITMAP WINAPI CreateDIBSection(HDC, const BITMAPINFO* bi, UINT, void** bits, HANDLE, DWORD)
{
	const BITMAPINFOHEADER& b = bi->bmiHeader;
	if (b.biBitCount != 16) return NULL;
	Obj* o = (Obj*)calloc(1, sizeof(Obj)); o->kind = kDib; o->w = b.biWidth; o->h = labs(b.biHeight); o->stride = (o->w + 1) & ~1;
	o->bits = (unsigned short*)calloc(o->stride * o->h, 2);
	if (bits) *bits = o->bits;
	return (HBITMAP)o;
}
BOOL WINAPI GetTextExtentPoint32A(HDC h, LPCSTR s, int n, LPSIZE out)
{
	DC* d = (DC*)h; out->cx = 0; out->cy = Height(d->font);
	if (!Ready()) { out->cx = n * out->cy / 2; return TRUE; }
	float k = Scale(d->font);
	for (int i = 0; i < n; ++i) out->cx += Advance(d, k, (unsigned char)s[i]);
	return TRUE;
}
BOOL WINAPI TextOutA(HDC h, int x, int y, LPCSTR s, int n)
{
	DC* d = (DC*)h; Obj* o = d->dib;
	if (!o || !Ready()) return FALSE;
	float k = Scale(d->font); int asc, desc, gap; stbtt_GetFontVMetrics(&g_Info, &asc, &desc, &gap);
	int base = y + (int)floorf(asc * k + 0.5f);
	for (int i = 0; i < n; ++i)
	{
		int c = (unsigned char)s[i], w, hh, ox, oy;
		unsigned char* g = stbtt_GetCodepointBitmap(&g_Info, k, k, c, &w, &hh, &ox, &oy);
		for (int j = 0; g && j < hh; ++j) for (int q = 0; q < w; ++q)
		{
			int px = x + ox + q, py = base + oy + j, v = g[j * w + q] >> 3;
			if (px >= 0 && py >= 0 && px < o->w && py < o->h && v) o->bits[py * o->stride + px] = (unsigned short)(v << 10 | v << 5 | v);
		}
		stbtt_FreeBitmap(g, 0);
		x += Advance(d, k, c);
	}
	return TRUE;
}
}

// The coverage of one character of the package's font, for the letters the
// game's bitmap fonts lack (extraglyphs.h). free() it; NULL: it has none.
extern "C" unsigned char* nolf_glyph_coverage(unsigned cp, float sx, float sy, int* w, int* h, int* x0, int* y0)
{
	if (!Ready()) return NULL;
	int g = stbtt_FindGlyphIndex(&g_Info, cp), x1, y1;
	if (!g) return NULL;
	stbtt_GetGlyphBitmapBox(&g_Info, g, sx, sy, x0, y0, &x1, &y1);
	*w = x1 - *x0; *h = y1 - *y0;
	if (*w <= 0 || *h <= 0) return NULL;
	unsigned char* p = (unsigned char*)malloc(*w * *h);
	if (p) stbtt_MakeGlyphBitmap(&g_Info, p, *w, *h, *w, sx, sy, g);
	return p;
}

// The pixels of a whole engine surface: the engine sets the function, the client shell calls it
extern "C" { int (*nolf_surface_pixels_fn)(void*, unsigned*, int); }
extern "C" int nolf_surface_pixels(void* s, unsigned* p, int write) { return nolf_surface_pixels_fn ? nolf_surface_pixels_fn(s, p, write) : 0; }
