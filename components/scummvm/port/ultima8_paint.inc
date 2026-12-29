// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Faster drawing for Ultima VIII and Crusader on an RGB565 surface. Every
// pixel gets the value that upstream's code gives it. A picture of Crusader is
// 640x480, and its shapes cover that about four times over.
//
// - The shapes of the game map are collected first, and then drawn in bands of
//   rows on both cores. In a band they are drawn in the order they came, so
//   the picture is the same. A band also stays in the cache while the shapes
//   go over each other.
// - The plain shape loop looks at four pixels at a time.
// - The darkening behind menus and films, and the films, have their own loops.
//
// CMakeLists.txt puts this into a copy of
// engines/ultima/ultima8/gfx/render_surface.cpp, inside its namespaces and
// before RenderSurface::fillBlended(). PAINT_CHECK (only on a PC) draws
// everything in upstream's way too, and compares.

namespace {

// Upstream's, further down in the file.
template<typename uintX>
void paintLogic(uint8 *pixels, int32 pitch, const Common::Rect &clipWindow, const Graphics::PixelFormat &format,
				const ShapeFrame *frame, int32 x, int32 y, bool mirrored, const uint32 *map);
template<typename uintX>
void paintBlendedLogic(uint8 *pixels, int32 pitch, const Common::Rect &clipWindow, const Graphics::PixelFormat &format,
					   const ShapeFrame *frame, int32 x, int32 y, bool mirrored, bool invisible, uint32 highlight,
					   const uint32 *map, const uint32 *xform_map);

#ifdef PAINT_CHECK
struct PaintCheck {
	uint8 *_now, *_copy;
	uint32 _bytes;
	const char *_what;
	PaintCheck(const char *what, Graphics::ManagedSurface *s)
		: _now((uint8 *)s->getPixels()), _bytes(s->pitch * s->h), _what(what) {
		_copy = (uint8 *)malloc(_bytes);
		memcpy(_copy, _now, _bytes);
	}
	// A pointer into the surface, in the copy.
	uint8 *in(uint8 *p) const { return _copy + (p - _now); }
	~PaintCheck() {
		static uint32 good = 0, bad = 0;
		memcmp(_copy, _now, _bytes) ? bad++ : good++;
		if (bad ? good + bad < 1000 : good % 1000 == 0)
			printf("PAINT_CHECK %s: %u same, %u different\n", _what, good, bad), fflush(stdout);
		free(_copy);
	}
};
#endif

inline bool is565(const Graphics::PixelFormat &format) {
	return format == Graphics::PixelFormat(2, 5, 6, 5, 0, 11, 5, 0, 0);
}

// One row of 8-bit pixels through a colour table; the key colour is skipped.
inline void row16(uint16 *dst, const uint8 *src, int w, uint8 key, const uint32 *map) {
	const uint8 *end = src + w;
	const uint32 key4 = key * 0x01010101u;
	while (src < end && ((uintptr)src & 3)) {
		const uint8 color = *src++;
		if (color != key)
			*dst = (uint16)map[color];
		dst++;
	}
	while (end - src >= 4) {
		uint32 four;
		memcpy(&four, __builtin_assume_aligned(src, 4), 4);
		const uint32 x = four ^ key4;
		if (x != 0) {
			if (((x - 0x01010101u) & ~x & 0x80808080u) == 0) {
				// None of the four is the key colour.
				const uint16 a = (uint16)map[src[0]], b = (uint16)map[src[1]];
				const uint16 c = (uint16)map[src[2]], d = (uint16)map[src[3]];
				dst[0] = a;
				dst[1] = b;
				dst[2] = c;
				dst[3] = d;
			} else {
				for (int i = 0; i < 4; i++) {
					if (src[i] != key)
						dst[i] = (uint16)map[src[i]];
				}
			}
		}
		src += 4;
		dst += 4;
	}
	while (src < end) {
		const uint8 color = *src++;
		if (color != key)
			*dst = (uint16)map[color];
		dst++;
	}
}

// paintLogic<uint16>() for a shape that is not mirrored.
void paint16(uint8 *pixels, int32 pitch, const Common::Rect &clip, const ShapeFrame *frame, int32 x, int32 y,
			 const uint32 *map) {
	const Graphics::Surface &src = frame->getSurface();
	const int left = x - frame->_xoff, top = y - frame->_yoff;
	const int x0 = MAX<int>(left, clip.left), x1 = MIN<int>(left + src.w, clip.right);
	const int y0 = MAX<int>(top, clip.top), y1 = MIN<int>(top + src.h, clip.bottom);
	if (x0 >= x1)
		return;
	for (int row = y0; row < y1; row++) {
		row16((uint16 *)(pixels + row * pitch) + x0, (const uint8 *)src.getBasePtr(x0 - left, row - top), x1 - x0,
			  frame->_keycolor, map);
	}
}

struct DrawOp {
	const ShapeFrame *frame;
	const uint32 *map, *xform;
	uint32 highlight;
	int32 x, y;
	bool mirrored, blended, invisible;
};

constexpr int kOps = 256;
constexpr int kBands = 12;

// The surface that collects, or nullptr, and what it has.
const RenderSurface *s_list = nullptr;
DrawOp s_ops[kOps];
int s_opCount = 0;

struct Bands {
	uint8 *pixels;
	int32 pitch;
	const Common::Rect *clip;
	const Graphics::PixelFormat *format;
};

void drawOp(const DrawOp &op, uint8 *pixels, int32 pitch, const Common::Rect &clip,
			const Graphics::PixelFormat &format) {
	if (op.blended)
		paintBlendedLogic<uint16>(pixels, pitch, clip, format, op.frame, op.x, op.y, op.mirrored, op.invisible,
								  op.highlight, op.map, op.xform);
	else if (op.mirrored)
		paintLogic<uint16>(pixels, pitch, clip, format, op.frame, op.x, op.y, true, op.map);
	else
		paint16(pixels, pitch, clip, op.frame, op.x, op.y, op.map);
}

void drawBand(void *arg, int piece) {
	const Bands &b = *(const Bands *)arg;
	Common::Rect clip = *b.clip;
	const int h = clip.height();
	clip.bottom = clip.top + h * (piece + 1) / kBands;
	clip.top += h * piece / kBands;
	for (int i = 0; i < s_opCount; i++) {
		const DrawOp &op = s_ops[i];
		const int top = op.y - op.frame->_yoff;
		if (top < clip.bottom && top + op.frame->_height > clip.top)
			drawOp(op, b.pixels, b.pitch, clip, *b.format);
	}
}

void draw16(const RenderSurface *surface, uint8 *pixels, int32 pitch, const Common::Rect &clip,
			const Graphics::PixelFormat &format, const DrawOp &op) {
	if (s_list != surface) {
		drawOp(op, pixels, pitch, clip, format);
		return;
	}
	if (s_opCount == kOps) {
		Bands bands = {pixels, pitch, &clip, &format};
		two_cores(drawBand, &bands, kBands);
		s_opCount = 0;
	}
	s_ops[s_opCount++] = op;
}

void plain16(const RenderSurface *surface, uint8 *pixels, int32 pitch, const Common::Rect &clip,
			 const Graphics::PixelFormat &format, const ShapeFrame *frame, int32 x, int32 y, bool mirrored,
			 const uint32 *map) {
	const DrawOp op = {frame, map, nullptr, 0, x, y, mirrored, false, false};
	draw16(surface, pixels, pitch, clip, format, op);
}

void blended16(const RenderSurface *surface, uint8 *pixels, int32 pitch, const Common::Rect &clip,
			   const Graphics::PixelFormat &format, const ShapeFrame *frame, int32 x, int32 y, bool mirrored,
			   bool invisible, uint32 highlight, const uint32 *map, const uint32 *xform) {
	const DrawOp op = {frame, map, xform, highlight, x, y, mirrored, true, invisible};
	draw16(surface, pixels, pitch, clip, format, op);
}

// fillBlendedLogic<uint16>(). Half black over RGB565, the darkening behind
// menus and films, halves each part of the pixel.
void fillBlended16(uint8 *pixels, int32 pitch, uint32 rgba, const Common::Rect &rect,
				   const Graphics::PixelFormat &format) {
	if (rgba != TEX32_PACK_RGBA(0, 0, 0, 0x80) || !is565(format)) {
		fillBlendedLogic<uint16>(pixels, pitch, rgba, rect, format);
		return;
	}
	for (int y = rect.top; y < rect.bottom; y++) {
		uint16 *p = (uint16 *)(pixels + y * pitch) + rect.left;
		uint16 *end = p + rect.width();
		if (p < end && ((uintptr)p & 2)) {
			*p = (*p >> 1) & 0x7BEF;
			p++;
		}
		for (; end - p >= 2; p += 2) {
			uint32 two;
			memcpy(&two, __builtin_assume_aligned(p, 4), 4);
			two = (two >> 1) & 0x7BEF7BEFu;
			memcpy(__builtin_assume_aligned(p, 4), &two, 4);
		}
		if (p < end)
			*p = (*p >> 1) & 0x7BEF;
	}
}

// A picture with a palette and a transparent colour onto RGB565, not scaled:
// the pictures of films. False when it is something else.
bool blitPalette16(Graphics::ManagedSurface *dst, const Graphics::ManagedSurface &src, const Common::Rect &srcRect,
				   const Common::Point &at) {
	if (!is565(dst->format) || !src.format.isCLUT8() || !src.hasPalette() || !src.hasTransparentColor() ||
		src.getTransparentColor() > 0xFF || dst->hasTransparentColor() || dst->hasPalette() || srcRect.isEmpty() ||
		!Common::Rect(src.w, src.h).contains(srcRect) || at.x < 0 || at.y < 0 || at.x + srcRect.width() > dst->w ||
		at.y + srcRect.height() > dst->h)
		return false;
	uint32 map[256];
	byte colors[256 * 3];
	src.grabPalette(colors, 0, 256);
	for (int i = 0; i < 256; i++)
		map[i] = dst->format.ARGBToColor(0xFF, colors[i * 3], colors[i * 3 + 1], colors[i * 3 + 2]);
	for (int y = 0; y < srcRect.height(); y++)
		row16((uint16 *)dst->getBasePtr(at.x, at.y + y), (const uint8 *)src.getBasePtr(srcRect.left, srcRect.top + y),
			  srcRect.width(), src.getTransparentColor(), map);
	return true;
}

} // End of anonymous namespace

// From here to endList() shapes are only noted, not drawn. Anything else that
// draws in between calls drawList() first.
void RenderSurface::startList() {
	if (_surface->format.bytesPerPixel == 2 && s_list == nullptr) {
		s_opCount = 0;
		s_list = this;
	}
}

void RenderSurface::drawList() {
	if (s_list != this || s_opCount == 0)
		return;
#ifdef PAINT_CHECK
	{
		PaintCheck check("list", _surface);
		for (int i = 0; i < s_opCount; i++) {
			const DrawOp &op = s_ops[i];
			if (op.blended)
				paintBlendedLogic<uint16>(check.in(_pixels), _pitch, _clipWindow, _surface->format, op.frame, op.x, op.y,
										  op.mirrored, op.invisible, op.highlight, op.map, op.xform);
			else
				paintLogic<uint16>(check.in(_pixels), _pitch, _clipWindow, _surface->format, op.frame, op.x, op.y,
								   op.mirrored, op.map);
		}
#endif
	Bands bands = {_pixels, _pitch, &_clipWindow, &_surface->format};
	two_cores(drawBand, &bands, kBands);
#ifdef PAINT_CHECK
	}
#endif
	s_opCount = 0;
}

void RenderSurface::endList() {
	drawList();
	if (s_list == this)
		s_list = nullptr;
}
