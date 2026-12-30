// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScummVM's backend for the Tanmatsu and Konsool badges: the parts that
// talk to each other. Included only by the port's C++ files, which are
// compiled with ScummVM's own include folders and config.h.

#pragma once

#include "common/scummsys.h"

#include "backends/fs/fs-factory.h"
#include "backends/graphics/graphics.h"
#include "backends/mixer/mixer.h"
#include "common/mutex.h"
#include "common/events.h"
#include "common/array.h"
#include "common/queue.h"
#include "graphics/surface.h"

#include "menu_wait.h"
#include "scummvm_tanmatsu.h"
#include "usb_mouse.h"

// ---- Files (tanmatsu_fs.cpp) ----

class TanmatsuFilesystemFactory : public FilesystemFactory {
protected:
    AbstractFSNode* makeRootFileNode() const override;
    AbstractFSNode* makeCurrentDirectoryFileNode() const override;
    AbstractFSNode* makeFileNodePath(const Common::String& path) const override;
};

// ---- Mutexes (tanmatsu_mutex.cpp) ----

Common::MutexInternal* createTanmatsuMutex();

// ---- Sound (tanmatsu_mixer.cpp) ----

class TanmatsuMixerManager : public MixerManager {
public:
    ~TanmatsuMixerManager() override;
    void init() override;
    void suspendAudio() override;
    int  resumeAudio() override;

    bool suspended() const { return _audioSuspended; }
    void mix(byte* buffer, uint bytes);
};

/// Leaves ScummVM: stops the picture and the sound, then the badge restarts
/// into its launcher.
void tanmatsu_back_to_launcher();

/// How many pictures went to the panel, and when the first one did (ms since
/// the app's start; 0 for none).
uint32_t tanmatsu_frames_total(void);
uint32_t tanmatsu_first_picture_ms(void);

/// How many pictures went to the panel since the last time this was asked.
uint32_t tanmatsu_frames_shown(void);

/// The longest mixer call since the last time this was asked, in µs.
int32_t tanmatsu_mixer_worst_us(void);
#if !defined(SCUMMVM_RELEASE) || defined(SCUMMVM_TEST)
uint32_t tanmatsu_waited_ms();  // slept in delayMillis(), since the start
#endif
#ifdef SCUMMVM_TEST
void tanmatsu_mixer_shot(bool writing);  // the test writes a picture to the card
// Since the start. "gaps": blocks that took longer than the sound that was
// ready. The blocks during a picture of the test's count apart.
void tanmatsu_mixer_run(int32_t* worst_us, uint32_t* average_us, uint32_t* gaps, int32_t* shot_worst_us);
bool tanmatsu_mixer_record(int seconds);                           // keep the mixer's output, in mono
const int16_t* tanmatsu_mixer_recorded(size_t* samples);           // what there is of it
void tanmatsu_mixer_heard(int* peak, uint32_t* ms);                // loudest sample, time that was not silent
#endif

// ---- Picture (tanmatsu_graphics.cpp) ----

class TanmatsuEvents;

class TanmatsuGraphicsManager : public GraphicsManager {
public:
    TanmatsuGraphicsManager();
    ~TanmatsuGraphicsManager() override;

    bool hasFeature(OSystem::Feature f) const override;
    void setFeatureState(OSystem::Feature f, bool enable) override;
    bool getFeatureState(OSystem::Feature f) const override;

    Graphics::PixelFormat              getScreenFormat() const override { return _screen.format; }
    Common::List<Graphics::PixelFormat> getSupportedFormats() const override;

    void initSize(uint width, uint height, const Graphics::PixelFormat* format = nullptr) override;
    int  getScreenChangeID() const override { return _screenChangeID; }

    void                       beginGFXTransaction() override {}
    OSystem::TransactionError  endGFXTransaction() override { return OSystem::kTransactionSuccess; }

    int16 getHeight() const override { return _screen.h; }
    int16 getWidth() const override { return _screen.w; }

    void setPalette(const byte* colors, uint start, uint num) override;
    void grabPalette(byte* colors, uint start, uint num) const override;

    void               copyRectToScreen(const void* buf, int pitch, int x, int y, int w, int h) override;
    Graphics::Surface* lockScreen() override {
        _changed = true;
        settleScreen();
        return &_screen;
    }
    void               unlockScreen() override {}
    void               fillScreen(uint32 col) override;
    void               fillScreen(const Common::Rect& r, uint32 col) override;
    void               updateScreen() override;
    void               setShakePos(int shakeXOffset, int shakeYOffset) override;
    void               setFocusRectangle(const Common::Rect& rect) override {}
    void               clearFocusRectangle() override {}

    void                  showOverlay(bool inGUI) override;
    void                  hideOverlay() override;
    bool                  isOverlayVisible() const override { return _overlayVisible; }
    Graphics::PixelFormat getOverlayFormat() const override { return _overlay.format; }
    void                  clearOverlay() override;
    void                  grabOverlay(Graphics::Surface& surface) const override;
    void                  copyRectToOverlay(const void* buf, int pitch, int x, int y, int w, int h) override;
    int16                 getOverlayHeight() const override { return _overlay.h; }
    int16                 getOverlayWidth() const override { return _overlay.w; }

    bool showMouse(bool visible) override;
    void warpMouse(int x, int y) override;
    void setMouseCursor(const void* buf, uint w, uint h, int hotspotX, int hotspotY, uint32 keycolor,
                        const Graphics::PixelFormat* format, const byte* mask, frac_t scaleX,
                        frac_t scaleY) override;
    void setCursorPalette(const byte* colors, uint start, uint num) override;

#ifdef SCUMMVM_TEST
    /// Writes the last picture that was shown to a file: width and height
    /// as 16-bit words, then the RGB565 pixels.
    void saveShown(const char* path);
#endif

    /// Where warpMouse() reports the new pointer position.
    void setEvents(TanmatsuEvents* events) { _events = events; }

    /// The pointer, in the coordinates of what is shown (game or overlay).
    Common::Point mousePos() const { return Common::Point(_mouseX, _mouseY); }
    /// Moves the pointer by a step, keeps it on the picture. True when it moved.
    bool moveMouse(int dx, int dy);
    /// The size of what is shown now: the overlay or the game.
    int16 shownWidth() const { return _overlayVisible ? _overlay.w : _screen.w; }
    int16 shownHeight() const { return _overlayVisible ? _overlay.h : _screen.h; }

private:
    void     convertGame(uint16_t* out);
    void     settleScreen();
    void     drawCursor(uint16_t* out, int width, int height, bool keep);
    uint16_t cursorColor(uint32 pixel, bool* transparent) const;
    void     setPresentSize(int width, int height);

    Graphics::Surface _screen;
    Graphics::Surface _overlay;
    uint16_t          _palette565[256];
    byte              _paletteRGB[256 * 3];
    uint16_t          _cursorPalette565[256];
    bool              _cursorPaletteEnabled = false;
    bool              _overlayVisible       = false;
    bool              _overlayInGUI         = false;
    int               _screenChangeID       = 0;
    int               _shakeX = 0, _shakeY = 0;

    // The cursor, as ScummVM gave it.
    Graphics::Surface     _cursor;
    byte*                 _cursorMask = nullptr;
    uint32                _cursorKey  = 0;
    int                   _cursorHotX = 0, _cursorHotY = 0;
    bool                  _cursorVisible = false;
    int                   _mouseX = 0, _mouseY = 0;

    // Two pictures for the panel: one is drawn while the other is presented.
    uint16_t* _out[2]      = {nullptr, nullptr};
    int       _outIndex    = 0;
    int       _outWidth    = 0;
    int       _outHeight   = 0;
    uint32    _lastPresent = 0;
    // A whole RGB565 picture from the game goes straight into the picture for
    // the panel; _screen is then old. settleScreen() gets it back when
    // something needs it. -1: _screen is the game's picture. The pixels that
    // the pointer covers in that picture are kept, row by row.
    int              _direct        = -1;
    bool             _directShown   = false;
    Common::Rect     _underRect;
    Common::Array<uint16> _under;
    // Something on the panel changed since the last updateScreen(). Without
    // a change updateScreen() presents nothing: Z-Vision calls it twice in
    // each turn of its film loop, and each present waits for a panel
    // refresh.
    bool _changed = true;

    TanmatsuEvents* _events = nullptr;
};

// ---- Input (tanmatsu_events.cpp) ----

class TanmatsuEvents {
public:
    explicit TanmatsuEvents(TanmatsuGraphicsManager* gfx) : _gfx(gfx) {}
    void start();
    bool pollEvent(Common::Event& event);
    /// After warpMouse(): tell the event manager where the pointer is.
    void queueMouseMove();

private:
    void pumpKeyboard();
    void pumpPointerKeys();
    void pumpMouse();
    void pumpPad();
    void sendArrowKeys(const bool held[4]);
    void queueKey(Common::EventType type, Common::KeyCode code, uint16 ascii);
    void queueButton(Common::EventType type);
    void queuePad(uint8_t button, bool down);
    void queueAxis(uint8_t axis, int position);

    TanmatsuGraphicsManager*  _gfx;
    Common::Queue<Common::Event> _queue;
    MenuWait _menu;  // ScummVM's menu was asked for
    byte   _modifiers  = 0;
    uint32 _lastPump   = 0;
    float  _speed      = 0.0f;  // of the pointer under the arrow keys, pixels per ms
    float  _restX = 0.0f, _restY = 0.0f;  // fractions of a pixel not moved yet
    int    _mouseRestX = 0, _mouseRestY = 0;
    bool   _altHeld      = false;
    bool   _arrowSent[4] = {false, false, false, false};  // arrow keys that are down for the game
    uint8_t _mouseButtons = 0;  // of the USB mouse, at the last poll
    usb_pad_t _pad = {};              // the gamepad, at the last poll
    uint32_t  _padButtons = 0;        // its buttons that are down for the game
    int       _padX = 0, _padY = 0;   // its left stick, as it was last sent
};
