// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScummVM's picture on the badge's panel. The game draws into an 8-bit
// (or RGB565) surface, the launcher and the menus into an RGB565 overlay of
// 320x240. On every updateScreen() one of the two is turned into an RGB565
// picture with the pointer drawn on top, and port/display.c scales and
// rotates that onto the panel with the PPA, on core 1, while the game goes
// on with the next frame.
//
// The backend draws the pointer itself: point-and-click games need it, and
// the panel has no hardware cursor.

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "esp_timer.h"
#include "tanmatsu_backend.h"

#include <stdio.h>
#include <string.h>
#include "display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static char const TAG[] = "graphics";

// The launcher and the in-game menus. ScummVM's low resolution theme needs
// at least 320x200; 320x240 has square pixels on a 4:3 picture.
#define OVERLAY_WIDTH  320
#define OVERLAY_HEIGHT 240

static const Graphics::PixelFormat kFormat565(2, 5, 6, 5, 0, 11, 5, 0, 0);
// Games that draw in RGB555, such as Humongous's: converted to RGB565 when
// the picture is shown, instead of by ScummVM on every blit. Not first in
// getSupportedFormats(): an engine that asks for no format gets the first,
// and Z-Vision's films decode to RGB565 (TrueMotion1), so with an RGB555
// screen every film frame took ScummVM's slow per-pixel conversion.
static const Graphics::PixelFormat kFormat555(2, 5, 5, 5, 0, 10, 5, 0, 0);
// Games that draw in 32 bits, such as The Griffon Legend: converted to
// RGB565 when the picture is shown.
static const Graphics::PixelFormat kFormat8888(4, 8, 8, 8, 8, 24, 16, 8, 0);

static inline uint16_t rgb565(byte r, byte g, byte b) {
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// RGB555 to RGB565: red and green one bit up, green's new low bit 0.
static inline uint16_t from555(uint16_t p) {
    return (uint16_t)(((p & 0x7fe0) << 1) | (p & 0x001f));
}

// A row of RGB555 pixels to RGB565, two at a time where both are aligned.
static void row555(uint16_t* dst, const uint16_t* src, int w) {
    int x = 0;
    if (((uintptr_t)dst & 3) == 0 && ((uintptr_t)src & 3) == 0) {
        const uint32_t* s2 = (const uint32_t*)src;
        uint32_t*       d2 = (uint32_t*)dst;
        for (; x + 1 < w; x += 2) {
            const uint32_t v = *s2++;
            *d2++            = ((v & 0x7fe07fe0u) << 1) | (v & 0x001f001fu);
        }
    }
    for (; x < w; x++) {
        dst[x] = from555(src[x]);
    }
}

// A pixel of a 32-bit game picture, in whatever order the game asked for.
static inline uint16_t color565(const Graphics::PixelFormat& format, uint32 pixel) {
    byte r, g, b;
    format.colorToRGB(pixel, r, g, b);
    return rgb565(r, g, b);
}

TanmatsuGraphicsManager::TanmatsuGraphicsManager() {
    memset(_palette565, 0, sizeof(_palette565));
    memset(_paletteRGB, 0, sizeof(_paletteRGB));
    memset(_cursorPalette565, 0, sizeof(_cursorPalette565));
    _overlay.create(OVERLAY_WIDTH, OVERLAY_HEIGHT, kFormat565);
    _screen.create(320, 200, Graphics::PixelFormat::createFormatCLUT8());
    if (display_init(OVERLAY_WIDTH, OVERLAY_HEIGHT) != ESP_OK) {
        ESP_LOGE(TAG, "display_init failed");
    }
    setPresentSize(OVERLAY_WIDTH, OVERLAY_HEIGHT);
}

TanmatsuGraphicsManager::~TanmatsuGraphicsManager() {
    display_present_wait();
    _screen.free();
    _overlay.free();
    _cursor.free();
    delete[] _cursorMask;
    heap_caps_free(_out[0]);
    heap_caps_free(_out[1]);
}

bool TanmatsuGraphicsManager::hasFeature(OSystem::Feature f) const {
    return f == OSystem::kFeatureCursorPalette || f == OSystem::kFeatureCursorMask;
}

void TanmatsuGraphicsManager::setFeatureState(OSystem::Feature f, bool enable) {
    _changed = true;
    if (f == OSystem::kFeatureCursorPalette) {
        _cursorPaletteEnabled = enable;
    }
}

bool TanmatsuGraphicsManager::getFeatureState(OSystem::Feature f) const {
    if (f == OSystem::kFeatureCursorPalette) {
        return _cursorPaletteEnabled;
    }
    return false;
}

Common::List<Graphics::PixelFormat> TanmatsuGraphicsManager::getSupportedFormats() const {
    Common::List<Graphics::PixelFormat> list;
    list.push_back(kFormat565);
    list.push_back(kFormat555);
    list.push_back(Graphics::PixelFormat::createFormatCLUT8());
    list.push_back(kFormat8888);
    return list;
}

void TanmatsuGraphicsManager::initSize(uint width, uint height, const Graphics::PixelFormat* format) {
    _changed = true;
    Graphics::PixelFormat wanted = format ? *format : Graphics::PixelFormat::createFormatCLUT8();
    if (wanted != kFormat565 && wanted != kFormat555 && wanted.bytesPerPixel != 1 && wanted.bytesPerPixel != 4) {
        ESP_LOGW(TAG, "Pixel format %s not supported, using 8-bit", wanted.toString().c_str());
        wanted = Graphics::PixelFormat::createFormatCLUT8();
    }
    ESP_LOGI(TAG, "Game picture %ux%u, %d bytes per pixel", width, height, wanted.bytesPerPixel);
    // The present task may still read the old picture's conversion.
    display_present_wait();
    _direct = -1;
    _screen.free();
    _screen.create(width, height, wanted);
    memset(_screen.getPixels(), 0, (size_t)_screen.pitch * _screen.h);
    _screenChangeID++;
    if (!_overlayVisible) {
        _mouseX = CLIP<int>(_mouseX, 0, width - 1);
        _mouseY = CLIP<int>(_mouseY, 0, height - 1);
    }
}

void TanmatsuGraphicsManager::setPalette(const byte* colors, uint start, uint num) {
    _changed = true;
    assert(start + num <= 256);
    memcpy(_paletteRGB + start * 3, colors, num * 3);
    for (uint i = 0; i < num; i++) {
        _palette565[start + i] = rgb565(colors[i * 3], colors[i * 3 + 1], colors[i * 3 + 2]);
    }
}

void TanmatsuGraphicsManager::grabPalette(byte* colors, uint start, uint num) const {
    assert(start + num <= 256);
    memcpy(colors, _paletteRGB + start * 3, num * 3);
}

void TanmatsuGraphicsManager::setCursorPalette(const byte* colors, uint start, uint num) {
    _changed = true;
    assert(start + num <= 256);
    for (uint i = 0; i < num; i++) {
        _cursorPalette565[start + i] = rgb565(colors[i * 3], colors[i * 3 + 1], colors[i * 3 + 2]);
    }
    _cursorPaletteEnabled = true;
}

void TanmatsuGraphicsManager::copyRectToScreen(const void* buf, int pitch, int x, int y, int w, int h) {
    _changed = true;
    // 640x480 of these is 614 KB, and a copy of that takes 13 ms: Ultima VIII
    // and Crusader send the whole picture each time.
    if (x == 0 && y == 0 && w == _screen.w && h == _screen.h && _screen.format == kFormat565 && !_overlayVisible &&
        w == _outWidth && h == _outHeight && _shakeX == 0 && _shakeY == 0 && _out[_outIndex] != nullptr) {
        uint16_t* out = _out[_outIndex];
        if (pitch == w * 2) {
            memcpy(out, buf, (size_t)pitch * h);
        } else {
            for (int row = 0; row < h; row++) {
                memcpy(out + row * w, (const byte*)buf + row * pitch, w * 2);
            }
        }
        _direct      = _outIndex;
        _directShown = false;
        _underRect   = Common::Rect();
        return;
    }
    settleScreen();
    _screen.copyRectToSurface(buf, pitch, x, y, w, h);
}

// Makes _screen the game's picture again.
void TanmatsuGraphicsManager::settleScreen() {
    if (_direct < 0) {
        return;
    }
    const uint16_t* from = _out[_direct];
    _direct              = -1;
    if (from == nullptr) {
        return;
    }
    for (int y = 0; y < _screen.h; y++) {
        memcpy(_screen.getBasePtr(0, y), from + y * _screen.w, _screen.w * 2);
    }
    const int w = _underRect.width();
    for (int y = 0; y < _underRect.height(); y++) {
        memcpy(_screen.getBasePtr(_underRect.left, _underRect.top + y), &_under[y * w], w * 2);
    }
}

void TanmatsuGraphicsManager::fillScreen(uint32 col) {
    _changed = true;
    settleScreen();
    _screen.fillRect(Common::Rect(_screen.w, _screen.h), col);
}

void TanmatsuGraphicsManager::fillScreen(const Common::Rect& r, uint32 col) {
    _changed = true;
    settleScreen();
    Common::Rect clipped = r;
    clipped.clip(Common::Rect(_screen.w, _screen.h));
    if (!clipped.isEmpty()) {
        _screen.fillRect(clipped, col);
    }
}

void TanmatsuGraphicsManager::setShakePos(int shakeXOffset, int shakeYOffset) {
    _changed = true;
    _shakeX = shakeXOffset;
    _shakeY = shakeYOffset;
}

// ---- Overlay ----

void TanmatsuGraphicsManager::showOverlay(bool inGUI) {
    _changed = true;
    if (_overlayVisible) {
        return;
    }
    // The pointer keeps its place on the panel.
    _mouseX         = _mouseX * _overlay.w / MAX<int>(_screen.w, 1);
    _mouseY         = _mouseY * _overlay.h / MAX<int>(_screen.h, 1);
    _overlayVisible = true;
    _overlayInGUI   = inGUI;
}

void TanmatsuGraphicsManager::hideOverlay() {
    _changed = true;
    if (!_overlayVisible) {
        return;
    }
    _mouseX         = _mouseX * _screen.w / MAX<int>(_overlay.w, 1);
    _mouseY         = _mouseY * _screen.h / MAX<int>(_overlay.h, 1);
    _overlayVisible = false;
    _overlayInGUI   = false;
}

// The GUI clears the overlay and grabs it as the background of the in-game
// menus: it must then hold the game's picture. Scaled to the overlay's
// size; 320x200 to 320x240 is also the shape the game is shown in.
void TanmatsuGraphicsManager::clearOverlay() {
    _changed = true;
    settleScreen();
    const int ow = _overlay.w, oh = _overlay.h;
    const int gw = _screen.w, gh = _screen.h;
    if (gw <= 0 || gh <= 0) {
        memset(_overlay.getPixels(), 0, (size_t)_overlay.pitch * oh);
        return;
    }
    for (int y = 0; y < oh; y++) {
        uint16_t* dst = (uint16_t*)_overlay.getBasePtr(0, y);
        const int sy  = y * gh / oh;
        if (_screen.format.bytesPerPixel == 1) {
            const byte* src = (const byte*)_screen.getBasePtr(0, sy);
            for (int x = 0; x < ow; x++) {
                dst[x] = _palette565[src[x * gw / ow]];
            }
        } else if (_screen.format.bytesPerPixel == 4) {
            const uint32* src = (const uint32*)_screen.getBasePtr(0, sy);
            for (int x = 0; x < ow; x++) {
                dst[x] = color565(_screen.format, src[x * gw / ow]);
            }
        } else {
            const uint16_t* src    = (const uint16_t*)_screen.getBasePtr(0, sy);
            const bool      is555  = _screen.format == kFormat555;
            for (int x = 0; x < ow; x++) {
                const uint16_t p = src[x * gw / ow];
                dst[x]           = is555 ? from555(p) : p;
            }
        }
    }
}

void TanmatsuGraphicsManager::grabOverlay(Graphics::Surface& surface) const {
    assert(surface.w >= _overlay.w && surface.h >= _overlay.h);
    assert(surface.format.bytesPerPixel == 2);
    surface.copyRectToSurface(_overlay, 0, 0, Common::Rect(_overlay.w, _overlay.h));
}

void TanmatsuGraphicsManager::copyRectToOverlay(const void* buf, int pitch, int x, int y, int w, int h) {
    _changed = true;
    // The GUI can hand over rectangles that stick out: clip them.
    const byte* src = (const byte*)buf;
    if (x < 0) {
        w += x;
        src -= x * 2;
        x = 0;
    }
    if (y < 0) {
        h += y;
        src -= y * pitch;
        y = 0;
    }
    w = MIN<int>(w, _overlay.w - x);
    h = MIN<int>(h, _overlay.h - y);
    if (w <= 0 || h <= 0) {
        return;
    }
    _overlay.copyRectToSurface(src, pitch, x, y, w, h);
}

// ---- Pointer ----

bool TanmatsuGraphicsManager::showMouse(bool visible) {
    _changed = true;
    bool last      = _cursorVisible;
    _cursorVisible = visible;
    return last;
}

void TanmatsuGraphicsManager::warpMouse(int x, int y) {
    _changed = true;
    _mouseX = CLIP<int>(x, 0, shownWidth() - 1);
    _mouseY = CLIP<int>(y, 0, shownHeight() - 1);
    // The event manager learns the pointer's place from events only.
    if (_events != nullptr) {
        _events->queueMouseMove();
    }
}

bool TanmatsuGraphicsManager::moveMouse(int dx, int dy) {
    int x = CLIP<int>(_mouseX + dx, 0, shownWidth() - 1);
    int y = CLIP<int>(_mouseY + dy, 0, shownHeight() - 1);
    if (x == _mouseX && y == _mouseY) {
        return false;
    }
    _mouseX  = x;
    _mouseY  = y;
    _changed = true;
    return true;
}

void TanmatsuGraphicsManager::setMouseCursor(const void* buf, uint w, uint h, int hotspotX, int hotspotY,
                                             uint32 keycolor, const Graphics::PixelFormat* format,
                                             const byte* mask, frac_t scaleX, frac_t scaleY) {
    _changed = true;
    Graphics::PixelFormat f = format ? *format : Graphics::PixelFormat::createFormatCLUT8();
    if (_cursor.w != (int16)w || _cursor.h != (int16)h || _cursor.format != f) {
        _cursor.free();
        _cursor.create(w, h, f);
    }
    if (w > 0 && h > 0) {
        _cursor.copyRectToSurface(buf, w * f.bytesPerPixel, 0, 0, w, h);
    }
    delete[] _cursorMask;
    _cursorMask = nullptr;
    if (mask != nullptr && w > 0 && h > 0) {
        _cursorMask = new byte[w * h];
        memcpy(_cursorMask, mask, w * h);
    }
    _cursorKey  = keycolor;
    _cursorHotX = hotspotX;
    _cursorHotY = hotspotY;
}

uint16_t TanmatsuGraphicsManager::cursorColor(uint32 pixel, bool* transparent) const {
    if (_cursor.format.bytesPerPixel == 1) {
        if (_cursorPaletteEnabled) {
            return _cursorPalette565[pixel & 0xff];
        }
        return _palette565[pixel & 0xff];
    }
    byte a, r, g, b;
    _cursor.format.colorToARGB(pixel, a, r, g, b);
    if (a < 0x80) {
        *transparent = true;
    }
    return rgb565(r, g, b);
}

void TanmatsuGraphicsManager::drawCursor(uint16_t* out, int width, int height, bool keep) {
    if (!_cursorVisible || _cursor.w == 0 || _cursor.h == 0) {
        return;
    }
    const int left = _mouseX - _cursorHotX;
    const int top  = _mouseY - _cursorHotY;
    if (keep) {
        const int x0 = CLIP<int>(left, 0, width), x1 = CLIP<int>(left + _cursor.w, 0, width);
        const int y0 = CLIP<int>(top, 0, height), y1 = CLIP<int>(top + _cursor.h, 0, height);
        _underRect = Common::Rect(x0, y0, x1, y1);
        _under.resize((x1 - x0) * (y1 - y0));
        for (int y = y0; y < y1 && x1 > x0; y++) {
            memcpy(&_under[(y - y0) * (x1 - x0)], out + y * width + x0, (x1 - x0) * 2);
        }
    }
    const int bpp  = _cursor.format.bytesPerPixel;
    for (int cy = 0; cy < _cursor.h; cy++) {
        const int y = top + cy;
        if (y < 0 || y >= height) {
            continue;
        }
        const byte* row = (const byte*)_cursor.getBasePtr(0, cy);
        for (int cx = 0; cx < _cursor.w; cx++) {
            const int x = left + cx;
            if (x < 0 || x >= width) {
                continue;
            }
            uint32 pixel;
            switch (bpp) {
                case 1: pixel = row[cx]; break;
                case 2: pixel = ((const uint16*)row)[cx]; break;
                case 4: pixel = ((const uint32*)row)[cx]; break;
                default: pixel = READ_UINT24(row + cx * 3); break;
            }
            if (_cursorMask != nullptr) {
                if (_cursorMask[cy * _cursor.w + cx] == kCursorMaskTransparent) {
                    continue;
                }
            } else if (pixel == _cursorKey) {
                continue;
            }
            bool     transparent = false;
            uint16_t color       = cursorColor(pixel, &transparent);
            if (!transparent) {
                out[y * width + x] = color;
            }
        }
    }
}

// ---- Presenting ----

// Pictures handed to the panel, for the heartbeat line in the log.
static volatile uint32_t s_framesShown = 0;
static uint32_t          s_firstPictureMs = 0;

void TanmatsuGraphicsManager::setPresentSize(int width, int height) {
    if (width == _outWidth && height == _outHeight) {
        return;
    }
    settleScreen();
    display_present_wait();
    heap_caps_free(_out[0]);
    heap_caps_free(_out[1]);
    _out[0] = display_alloc_buffer(width, height);
    _out[1] = display_alloc_buffer(width, height);
    if (_out[0] == nullptr || _out[1] == nullptr) {
        ESP_LOGE(TAG, "No memory for two %dx%d pictures", width, height);
    }
    _outWidth  = width;
    _outHeight = height;
    // A 320x200 game was drawn for a 4:3 monitor: its pixels are 1.2 times
    // as tall as they are wide. So are 640x400 ones.
    const bool tall = (width == 320 && height == 200) || (width == 640 && height == 400);
    display_set_pixel_aspect(tall ? 1.2f : 1.0f);
    if (display_set_picture_size(width, height) != ESP_OK) {
        // Larger than the panel: drawing it would write past the panel's
        // rows. Show nothing rather than corrupt memory.
        ESP_LOGE(TAG, "A %dx%d picture does not fit the panel", width, height);
        heap_caps_free(_out[0]);
        heap_caps_free(_out[1]);
        _out[0] = _out[1] = nullptr;
        return;
    }
    ESP_LOGI(TAG, "Presenting %dx%d", width, height);
}

void TanmatsuGraphicsManager::convertGame(uint16_t* out) {
    const int w = _screen.w;
    const int h = _screen.h;
    for (int y = 0; y < h; y++) {
        uint16_t* dst = out + y * w;
        const int sy  = y - _shakeY;
        if (sy < 0 || sy >= h) {
            memset(dst, 0, w * 2);
            continue;
        }
        if (_screen.format.bytesPerPixel == 1) {
            const byte* src = (const byte*)_screen.getBasePtr(0, sy);
            for (int x = 0; x < w; x++) {
                const int sx = x - _shakeX;
                dst[x]       = (sx < 0 || sx >= w) ? 0 : _palette565[src[sx]];
            }
        } else if (_screen.format.bytesPerPixel == 4) {
            const uint32* src = (const uint32*)_screen.getBasePtr(0, sy);
            for (int x = 0; x < w; x++) {
                const int sx = x - _shakeX;
                dst[x]       = (sx < 0 || sx >= w) ? 0 : color565(_screen.format, src[sx]);
            }
        } else if (_screen.format == kFormat555) {
            const uint16_t* src = (const uint16_t*)_screen.getBasePtr(0, sy);
            if (_shakeX == 0) {
                row555(dst, src, w);
            } else {
                for (int x = 0; x < w; x++) {
                    const int sx = x - _shakeX;
                    dst[x]       = (sx < 0 || sx >= w) ? 0 : from555(src[sx]);
                }
            }
        } else {
            const uint16_t* src = (const uint16_t*)_screen.getBasePtr(0, sy);
            if (_shakeX == 0) {
                memcpy(dst, src, w * 2);
            } else {
                for (int x = 0; x < w; x++) {
                    const int sx = x - _shakeX;
                    dst[x]       = (sx < 0 || sx >= w) ? 0 : src[sx];
                }
            }
        }
    }
}

void TanmatsuGraphicsManager::updateScreen() {
    if (!_changed) {
        return;
    }
    _changed = false;
    // The last whole picture is on the panel already, with the pointer in it.
    // The overlay does not need the game's picture, but its buffer.
    if (_direct >= 0 && (_directShown || _overlayVisible || _shakeX != 0 || _shakeY != 0)) {
        settleScreen();
    }
    const int width  = shownWidth();
    const int height = shownHeight();
    setPresentSize(width, height);
    uint16_t* out = _out[_outIndex];
    if (out == nullptr) {
        return;
    }
    if (_overlayVisible) {
        for (int y = 0; y < height; y++) {
            memcpy(out + y * width, _overlay.getBasePtr(0, y), width * 2);
        }
    } else if (_direct < 0) {
        convertGame(out);
    }
    drawCursor(out, width, height, _direct >= 0);
    _directShown = true;
    // Returns when the panel has taken the picture before this one, so the
    // other buffer is free to draw into next time.
    display_present_async(out);
    _outIndex ^= 1;
    if (s_framesShown == 0) {
        s_firstPictureMs = (uint32_t)(esp_timer_get_time() / 1000);
    }
    s_framesShown = s_framesShown + 1;
}

uint32_t tanmatsu_frames_total(void) {
    return s_framesShown;
}

uint32_t tanmatsu_first_picture_ms(void) {
    return s_firstPictureMs;
}

uint32_t tanmatsu_frames_shown(void) {
    static uint32_t last  = 0;
    const uint32_t  now   = s_framesShown;
    const uint32_t  shown = now - last;
    last                  = now;
    return shown;
}

#ifdef SCUMMVM_TEST
void TanmatsuGraphicsManager::saveShown(const char* path) {
    const uint16_t* shown = _out[_outIndex ^ 1];
    FILE*           f     = fopen(path, "wb");
    if (f == nullptr || shown == nullptr) {
        ESP_LOGE(TAG, "%s: cannot write", path);
        if (f != nullptr) {
            fclose(f);
        }
        return;
    }
    const uint16_t size[2] = {(uint16_t)_outWidth, (uint16_t)_outHeight};
    fwrite(size, sizeof(size), 1, f);
    // In pieces: one write keeps the card from every other task until it is
    // done, 0.8 s for the whole picture, and the music has to be read too.
    const size_t pixels = (size_t)_outWidth * _outHeight, piece = 4096;
    for (size_t at = 0; at < pixels; at += piece) {
        fwrite(shown + at, 2, MIN(piece, pixels - at), f);
    }
    fclose(f);
}
#endif
