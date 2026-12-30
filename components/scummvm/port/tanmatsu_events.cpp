// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Input for ScummVM on the badge. The games are point-and-click, and most
// players have no mouse with them, so the keyboard drives the pointer:
//
//   arrow keys        move the pointer (faster the longer they are held)
//   left space bar    left mouse button
//   right space bar   right mouse button
//   middle space bar  the space key
//   purple diamond    ScummVM's menu (save, load, options, quit)
//   red cross .. blue cloud (F1 to F5), Esc, Enter, Backspace, Tab: themselves
//   volume keys       the speaker volume
//
// Some games are played with the arrow keys themselves (kArrowKeyGames):
// there the arrows are arrow keys, and Alt with an arrow moves the pointer.
// In every other game Alt with an arrow is the arrow key.
//
// Letters, digits and punctuation come as the characters the keyboard
// makes (the BSP's keyboard events, AltGr included); the other keys come
// from the scancodes. A USB mouse (port/usb_mouse.c) works next to all
// this, and so does a USB gamepad:
//
//   left stick        moves the pointer (ScummVM's own "virtual mouse")
//   d-pad             the badge's arrow keys: the pointer, or the arrow keys
//                     in the games of kArrowKeyGames
//   Start             ScummVM's menu
//   the other buttons what the keymap of the game says; without one of its
//                     own A and B are the mouse buttons, Y is Esc, and the
//                     left shoulder button is F5

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "tanmatsu_backend.h"

#include "common/config-manager.h"

#include "audio.h"
#include "autorun.h"
#include "bsp/input.h"
#include "crashlog.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "usb_mouse.h"

static char const TAG[] = "events";

static QueueHandle_t s_input = nullptr;

static uint32 now_ms() {
    return (uint32)(esp_timer_get_time() / 1000);
}

void TanmatsuEvents::start() {
    if (bsp_input_get_queue(&s_input) != ESP_OK) {
        ESP_LOGE(TAG, "No input queue");
        s_input = nullptr;
    }
    usb_mouse_start();
    _lastPump = now_ms();
}

void TanmatsuEvents::queueKey(Common::EventType type, Common::KeyCode code, uint16 ascii) {
    Common::Event event;
    event.type        = type;
    event.kbd.keycode = code;
    event.kbd.ascii   = ascii;
    event.kbd.flags   = _modifiers;
    _queue.push(event);
}

void TanmatsuEvents::queueButton(Common::EventType type) {
    Common::Event event;
    event.type  = type;
    event.mouse = _gfx->mousePos();
    _queue.push(event);
}

void TanmatsuEvents::queuePad(uint8_t button, bool down) {
    Common::Event event;
    event.type            = down ? Common::EVENT_JOYBUTTON_DOWN : Common::EVENT_JOYBUTTON_UP;
    event.joystick.button = button;
    _queue.push(event);
}

void TanmatsuEvents::queueAxis(uint8_t axis, int position) {
    Common::Event event;
    event.type              = Common::EVENT_JOYAXIS_MOTION;
    event.joystick.axis     = axis;
    event.joystick.position = position;
    _queue.push(event);
}

// A byte of the stick, 128 in the middle, as ScummVM counts. The keymapper
// takes the two directions of an axis apart, and 0 is the end of both.
static int padAxis(uint8_t value) {
    return CLIP(((int)value - 128) * 256, -32767, 32767);
}

void TanmatsuEvents::queueMouseMove() {
    Common::Event event;
    event.type  = Common::EVENT_MOUSEMOVE;
    event.mouse = _gfx->mousePos();
    _queue.push(event);
}

// The keys that are not characters, by scancode. The arrows are not here:
// they move the pointer.
struct ScancodeKey {
    uint16_t        scancode;
    Common::KeyCode key;
    uint16          ascii;
};

static const ScancodeKey kScancodeKeys[] = {
    {BSP_INPUT_SCANCODE_ESC, Common::KEYCODE_ESCAPE, Common::ASCII_ESCAPE},
    {BSP_INPUT_SCANCODE_BACKSPACE, Common::KEYCODE_BACKSPACE, Common::ASCII_BACKSPACE},
    {BSP_INPUT_SCANCODE_TAB, Common::KEYCODE_TAB, Common::ASCII_TAB},
    {BSP_INPUT_SCANCODE_ENTER, Common::KEYCODE_RETURN, Common::ASCII_RETURN},
    {BSP_INPUT_SCANCODE_ESCAPED_KPENTER, Common::KEYCODE_KP_ENTER, Common::ASCII_RETURN},
    {BSP_INPUT_SCANCODE_F1, Common::KEYCODE_F1, Common::ASCII_F1},
    {BSP_INPUT_SCANCODE_F2, Common::KEYCODE_F2, Common::ASCII_F2},
    {BSP_INPUT_SCANCODE_F3, Common::KEYCODE_F3, Common::ASCII_F3},
    {BSP_INPUT_SCANCODE_F4, Common::KEYCODE_F4, Common::ASCII_F4},
    {BSP_INPUT_SCANCODE_F5, Common::KEYCODE_F5, Common::ASCII_F5},
    // F6 (purple diamond) opens ScummVM's menu: see below.
    {BSP_INPUT_SCANCODE_F7, Common::KEYCODE_F7, Common::ASCII_F7},
    {BSP_INPUT_SCANCODE_F8, Common::KEYCODE_F8, Common::ASCII_F8},
    {BSP_INPUT_SCANCODE_F9, Common::KEYCODE_F9, Common::ASCII_F9},
    {BSP_INPUT_SCANCODE_F10, Common::KEYCODE_F10, Common::ASCII_F10},
    {BSP_INPUT_SCANCODE_F11, Common::KEYCODE_F11, Common::ASCII_F11},
    {BSP_INPUT_SCANCODE_F12, Common::KEYCODE_F12, Common::ASCII_F12},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_DEL, Common::KEYCODE_DELETE, 0},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_HOME, Common::KEYCODE_HOME, 0},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_END, Common::KEYCODE_END, 0},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGUP, Common::KEYCODE_PAGEUP, 0},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGDN, Common::KEYCODE_PAGEDOWN, 0},
};

// Games that walk or steer with the arrow keys, by ScummVM's game id: the
// start of it, so that "ultima4" is "ultima4_enh" too.
static const char* const kArrowKeyGames[] = {"eob",           "ultima4",      "ultima6", "thesavageempire",
                                             "martiandreams", "anotherworld", "lba",     "remorse",
                                             "regret"};

// Only while the game itself is on the screen: in ScummVM's launcher and
// menus the arrows always move the pointer.
static bool game_is(const char* const* ids, int count) {
    const Common::ConfigManager::Domain* domain = ConfMan.getActiveDomain();
    if (domain == nullptr) {
        return false;
    }
    const Common::String id = domain->getValOrDefault("gameid");
    for (int i = 0; i < count; i++) {
        if (id.hasPrefix(ids[i])) {
            return true;
        }
    }
    return false;
}

// Eye of the Beholder turns with Home and Page Up, which the badge does not
// have. It has no use for F1 and F2: the red cross turns left, the orange
// triangle turns right.
static Common::KeyCode game_key(Common::KeyCode key) {
    static const char* const kEob[] = {"eob"};
    if ((key == Common::KEYCODE_F1 || key == Common::KEYCODE_F2) && game_is(kEob, 1)) {
        return key == Common::KEYCODE_F1 ? Common::KEYCODE_HOME : Common::KEYCODE_PAGEUP;
    }
    return key;
}

// Crusader takes Shift (run) and Ctrl (jump, roll, crouch) as keys of their
// own, held with an arrow. KEYCODE_INVALID for every other game.
static Common::KeyCode held_key(uint16_t scancode) {
    static const char* const kCrusader[] = {"remorse", "regret"};
    if (!game_is(kCrusader, ARRAYSIZE(kCrusader))) {
        return Common::KEYCODE_INVALID;
    }
    return scancode == BSP_INPUT_SCANCODE_LEFTCTRL ? Common::KEYCODE_LCTRL : Common::KEYCODE_LSHIFT;
}

static byte modifiers_of(uint32_t bsp) {
    byte flags = 0;
    if (bsp & BSP_INPUT_MODIFIER_SHIFT) flags |= Common::KBD_SHIFT;
    if (bsp & BSP_INPUT_MODIFIER_CTRL) flags |= Common::KBD_CTRL;
    if (bsp & BSP_INPUT_MODIFIER_ALT) flags |= Common::KBD_ALT;
    if (bsp & BSP_INPUT_MODIFIER_SUPER) flags |= Common::KBD_META;
    if (bsp & BSP_INPUT_MODIFIER_CAPSLOCK) flags |= Common::KBD_CAPS;
    return flags;
}

void TanmatsuEvents::pumpKeyboard() {
    if (s_input == nullptr) {
        return;
    }
    bsp_input_event_t in;
    while (xQueueReceive(s_input, &in, 0) == pdTRUE) {
        switch (in.type) {
            case INPUT_EVENT_TYPE_KEYBOARD: {
                _modifiers = modifiers_of(in.args_keyboard.modifiers);
                // Only printable characters. Space comes from the middle
                // space bar, the control characters from the scancodes.
                const unsigned char c = (unsigned char)in.args_keyboard.utf8[0];
                if (c > ' ' && c < 0x7f && in.args_keyboard.utf8[1] == '\0') {
                    Common::KeyCode code = (Common::KeyCode)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
                    queueKey(Common::EVENT_KEYDOWN, code, c);
                    queueKey(Common::EVENT_KEYUP, code, c);
                }
                break;
            }
            case INPUT_EVENT_TYPE_SCANCODE: {
                const uint16_t raw      = (uint16_t)in.args_scancode.scancode;
                const bool     released = (raw & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) != 0;
                const uint16_t code     = raw & ~BSP_INPUT_SCANCODE_RELEASE_MODIFIER;
                if (code == BSP_INPUT_SCANCODE_F6) {
                    if (!released) {
                        _menu.press(now_ms());
                    }
                    break;
                }
                if (code == BSP_INPUT_SCANCODE_LEFTALT || code == BSP_INPUT_SCANCODE_ESCAPED_RALT) {
                    _altHeld = !released;
                    break;
                }
                if (code == BSP_INPUT_SCANCODE_LEFTSHIFT || code == BSP_INPUT_SCANCODE_RIGHTSHIFT ||
                    code == BSP_INPUT_SCANCODE_LEFTCTRL) {
                    const Common::KeyCode k = held_key(code);
                    if (k != Common::KEYCODE_INVALID) {
                        queueKey(released ? Common::EVENT_KEYUP : Common::EVENT_KEYDOWN, k, 0);
                    }
                    break;
                }
                for (const ScancodeKey& key : kScancodeKeys) {
                    if (key.scancode == code) {
                        const Common::KeyCode k = game_key(key.key);
                        queueKey(released ? Common::EVENT_KEYUP : Common::EVENT_KEYDOWN, k,
                                 k == key.key ? key.ascii : 0);
                        break;
                    }
                }
                break;
            }
            case INPUT_EVENT_TYPE_NAVIGATION: {
                const bool down = in.args_navigation.state;
                _modifiers      = modifiers_of(in.args_navigation.modifiers);
                switch (in.args_navigation.key) {
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
                        queueButton(down ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP);
                        break;
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
                        queueButton(down ? Common::EVENT_RBUTTONDOWN : Common::EVENT_RBUTTONUP);
                        break;
                    case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
                        queueKey(down ? Common::EVENT_KEYDOWN : Common::EVENT_KEYUP, Common::KEYCODE_SPACE, ' ');
                        break;
                    case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
                        if (down) audio_set_volume(audio_get_volume() + 5);
                        break;
                    case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
                        if (down) audio_set_volume(audio_get_volume() - 5);
                        break;
                    default:
                        break;
                }
                break;
            }
            case INPUT_EVENT_TYPE_ACTION:
                if (in.args_action.type == BSP_INPUT_ACTION_TYPE_AUDIO_JACK) {
                    audio_set_headphones(in.args_action.state);
                } else if (in.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && in.args_action.state) {
                    // A short press: the menu, as the purple diamond.
                    ESP_LOGI(TAG, "Power button: ScummVM's menu");
#ifdef SCUMMVM_TEST
                    autorun_trace("Power button: ScummVM's menu");
#endif
                    _menu.press(now_ms());
                }
                break;
            default:
                break;
        }
    }
}

// The arrows as arrow keys. Down and up only: ScummVM's event manager makes
// the repeats. When Alt changes what the arrows are, a key that was sent
// down is sent up, so that no game walks on by itself.
void TanmatsuEvents::sendArrowKeys(const bool held[4]) {
    static const Common::KeyCode kArrows[4] = {Common::KEYCODE_UP, Common::KEYCODE_DOWN, Common::KEYCODE_LEFT,
                                               Common::KEYCODE_RIGHT};
    const byte modifiers = _modifiers;
    _modifiers &= ~Common::KBD_ALT;
    for (int i = 0; i < 4; i++) {
        if (held[i] != _arrowSent[i]) {
            queueKey(held[i] ? Common::EVENT_KEYDOWN : Common::EVENT_KEYUP, kArrows[i], 0);
            _arrowSent[i] = held[i];
        }
    }
    _modifiers = modifiers;
}

// The arrow keys move the pointer. Polled, not taken from events: the
// speed follows how long a key is held, and a key that is held sends no
// events. Speeds are in game pixels per millisecond: a tap moves one
// pixel, a held key crosses a 320-pixel picture in about 1.5 s.
void TanmatsuEvents::pumpPointerKeys() {
    const uint32 now = now_ms();
    uint32       dt  = now - _lastPump;
    _lastPump        = now;
    if (dt > 100) {
        dt = 100;
    }
    bool up = false, down = false, left = false, right = false;
    bsp_input_read_navigation_key(BSP_INPUT_NAVIGATION_KEY_UP, &up);
    bsp_input_read_navigation_key(BSP_INPUT_NAVIGATION_KEY_DOWN, &down);
    bsp_input_read_navigation_key(BSP_INPUT_NAVIGATION_KEY_LEFT, &left);
    bsp_input_read_navigation_key(BSP_INPUT_NAVIGATION_KEY_RIGHT, &right);
    up |= _pad.up;
    down |= _pad.down;
    left |= _pad.left;
    right |= _pad.right;
    // The game id takes a lookup in the settings: only when an arrow is held.
    const bool any     = up || down || left || right;
    const bool asKeys  = any && !_gfx->isOverlayVisible() &&
                        game_is(kArrowKeyGames, ARRAYSIZE(kArrowKeyGames)) != _altHeld;
    const bool keys[4] = {asKeys && up, asKeys && down, asKeys && left, asKeys && right};
    sendArrowKeys(keys);
    if (asKeys) {
        up = down = left = right = false;
    }
    const int dirx = (right ? 1 : 0) - (left ? 1 : 0);
    const int diry = (down ? 1 : 0) - (up ? 1 : 0);
    if (dirx == 0 && diry == 0) {
        _speed = 0.0f;
        _restX = _restY = 0.0f;
        return;
    }
    if (_speed == 0.0f) {
        // First step of a press: one pixel at once, so a tap is precise.
        _speed = 0.03f;
        _restX = (float)dirx;
        _restY = (float)diry;
    } else {
        _speed += 0.0006f * dt;  // accelerate
        if (_speed > 0.25f) {
            _speed = 0.25f;
        }
        _restX += dirx * _speed * dt;
        _restY += diry * _speed * dt;
    }
    const int dx = (int)_restX;
    const int dy = (int)_restY;
    _restX -= dx;
    _restY -= dy;
    if ((dx != 0 || dy != 0) && _gfx->moveMouse(dx, dy)) {
        queueMouseMove();
    }
}

// A USB mouse. Its counts are in panel pixels, about two and a half to a
// game pixel: divide by 2 and keep the remainder.
void TanmatsuEvents::pumpMouse() {
    int     dx = 0, dy = 0, wheel = 0;
    uint8_t buttons = 0, changed = 0;
    if (!usb_mouse_poll(&dx, &dy, &wheel, &buttons, &changed)) {
        return;
    }
    _mouseRestX += dx;
    _mouseRestY += dy;
    const int mx = _mouseRestX / 2;
    const int my = _mouseRestY / 2;
    _mouseRestX -= mx * 2;
    _mouseRestY -= my * 2;
    if ((mx != 0 || my != 0) && _gfx->moveMouse(mx, my)) {
        queueMouseMove();
    }
    // badge_hid latches presses and releases between two polls. A button in
    // "changed" whose state is the same as last time went both ways: a
    // click (down and up) or a release and a new press.
    static const Common::EventType kDown[3] = {Common::EVENT_LBUTTONDOWN, Common::EVENT_RBUTTONDOWN,
                                               Common::EVENT_MBUTTONDOWN};
    static const Common::EventType kUp[3]   = {Common::EVENT_LBUTTONUP, Common::EVENT_RBUTTONUP,
                                               Common::EVENT_MBUTTONUP};
    for (int i = 0; i < 3; i++) {
        const uint8_t bit = 1 << i;
        if (!(changed & bit)) {
            continue;
        }
        const bool now = (buttons & bit) != 0;
        const bool was = (_mouseButtons & bit) != 0;
        if (now != was) {
            queueButton(now ? kDown[i] : kUp[i]);
        } else if (now) {
            queueButton(kUp[i]);
            queueButton(kDown[i]);
        } else {
            queueButton(kDown[i]);
            queueButton(kUp[i]);
        }
    }
    _mouseButtons = buttons;
    if (wheel > 0) queueButton(Common::EVENT_WHEELUP);
    if (wheel < 0) queueButton(Common::EVENT_WHEELDOWN);
}

// A USB gamepad, for ScummVM's keymapper: it knows which button is what in
// each game, and moves the pointer with the left stick. The d-pad goes with
// the arrow keys (pumpPointerKeys).
void TanmatsuEvents::pumpPad() {
    usb_pad_poll(&_pad);
#ifdef SCUMMVM_TEST
    autorun_pad(&_pad);
#endif
    static const struct {
        uint32_t bit;
        uint8_t  button;
    } kButtons[] = {
        {PAD_A, Common::JOYSTICK_BUTTON_A},
        {PAD_B, Common::JOYSTICK_BUTTON_B},
        {PAD_X, Common::JOYSTICK_BUTTON_X},
        {PAD_Y, Common::JOYSTICK_BUTTON_Y},
        {PAD_BACK, Common::JOYSTICK_BUTTON_BACK},
        {PAD_L1, Common::JOYSTICK_BUTTON_LEFT_SHOULDER},
        {PAD_R1, Common::JOYSTICK_BUTTON_RIGHT_SHOULDER},
        {PAD_L3, Common::JOYSTICK_BUTTON_LEFT_STICK},
        {PAD_R3, Common::JOYSTICK_BUTTON_RIGHT_STICK},
    };
    // A button that changed and is as it was before did both, as in pumpMouse().
    const uint32_t changed = _pad.changed | (_pad.buttons ^ _padButtons);
    if ((changed & PAD_START) != 0 && ((_pad.buttons & PAD_START) != 0 || (_padButtons & PAD_START) == 0)) {
        _menu.press(now_ms());
    }
    for (const auto& b : kButtons) {
        if ((changed & b.bit) == 0) {
            continue;
        }
        const bool was = (_padButtons & b.bit) != 0;
        const bool now = (_pad.buttons & b.bit) != 0;
        queuePad(b.button, !was);
        if (was == now) {
            queuePad(b.button, was);
        }
    }
    _padButtons = _pad.buttons;

    const int x = padAxis(_pad.lx), y = padAxis(_pad.ly);
    if (x != _padX) {
        queueAxis(Common::JOYSTICK_AXIS_LEFT_STICK_X, x);
    }
    if (y != _padY) {
        queueAxis(Common::JOYSTICK_AXIS_LEFT_STICK_Y, y);
    }
    _padX = x;
    _padY = y;
}

bool TanmatsuEvents::pollEvent(Common::Event& event) {
    // Every engine asks for events in its main loop: proof of life for the
    // stall watch (port/crashlog.c).
    crashlog_progress();
    if (_queue.empty()) {
        pumpKeyboard();
        pumpPad();
        pumpPointerKeys();
        pumpMouse();
#ifdef SCUMMVM_TEST
        if (autorun_poll(_gfx, _queue)) {
            tanmatsu_back_to_launcher();
        }
#endif
    }
    if (_menu.due(now_ms())) {
        event      = Common::Event();
        event.type = Common::EVENT_MAINMENU;
        return true;
    }
    if (_queue.empty()) {
        return false;
    }
    event = _queue.pop();
    return true;
}
