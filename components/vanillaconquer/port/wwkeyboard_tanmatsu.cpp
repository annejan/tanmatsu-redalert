// SPDX-FileCopyrightText: 2020 Electronic Arts Inc.
// SPDX-FileCopyrightText: Vanilla Conquer contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later AND LicenseRef-EA-GPL-Section-7
//
// Keyboard and mouse input for the Tanmatsu, in place of upstream's
// common/wwkeyboard_sdl2.cpp.
//
// The engine numbers keys with SDL2 scancodes, which are USB HID usage IDs.
// The BSP reports PC set 1 scancodes; the table below translates them.
//
// Red Alert wants a mouse. Without one plugged in, the badge's own keys stand
// in for it:
//   arrow keys     move the cursor (faster the longer they are held);
//                  pushing it against a screen edge scrolls the map
//   left space     left mouse button
//   right space    right mouse button
//   middle space   the space bar
// A USB mouse feeds in through vc_input_mouse_*() and works at the same time.

#include "audio.h"
#include "vc_tanmatsu.h"

#include "macros.h"
#include "settings.h"
#include "video.h"
#include "wwkeyboard.h"
#include "sdl_keymap.h"

#include "bsp/input.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#include <cmath>

void Focus_Loss();
void Focus_Restore();

namespace {

struct ScancodeMap
{
    uint16_t pc;
    uint16_t hid;
};

// PC set 1 (BSP) to USB HID / SDL scancode.
const ScancodeMap scancode_map[] = {
    {BSP_INPUT_SCANCODE_ESC, SDL_SCANCODE_ESCAPE},
    {BSP_INPUT_SCANCODE_1, SDL_SCANCODE_1},
    {BSP_INPUT_SCANCODE_2, SDL_SCANCODE_2},
    {BSP_INPUT_SCANCODE_3, SDL_SCANCODE_3},
    {BSP_INPUT_SCANCODE_4, SDL_SCANCODE_4},
    {BSP_INPUT_SCANCODE_5, SDL_SCANCODE_5},
    {BSP_INPUT_SCANCODE_6, SDL_SCANCODE_6},
    {BSP_INPUT_SCANCODE_7, SDL_SCANCODE_7},
    {BSP_INPUT_SCANCODE_8, SDL_SCANCODE_8},
    {BSP_INPUT_SCANCODE_9, SDL_SCANCODE_9},
    {BSP_INPUT_SCANCODE_0, SDL_SCANCODE_0},
    {BSP_INPUT_SCANCODE_MINUS, SDL_SCANCODE_MINUS},
    {BSP_INPUT_SCANCODE_EQUAL, SDL_SCANCODE_EQUALS},
    {BSP_INPUT_SCANCODE_BACKSPACE, SDL_SCANCODE_BACKSPACE},
    {BSP_INPUT_SCANCODE_TAB, SDL_SCANCODE_TAB},
    {BSP_INPUT_SCANCODE_Q, SDL_SCANCODE_Q},
    {BSP_INPUT_SCANCODE_W, SDL_SCANCODE_W},
    {BSP_INPUT_SCANCODE_E, SDL_SCANCODE_E},
    {BSP_INPUT_SCANCODE_R, SDL_SCANCODE_R},
    {BSP_INPUT_SCANCODE_T, SDL_SCANCODE_T},
    {BSP_INPUT_SCANCODE_Y, SDL_SCANCODE_Y},
    {BSP_INPUT_SCANCODE_U, SDL_SCANCODE_U},
    {BSP_INPUT_SCANCODE_I, SDL_SCANCODE_I},
    {BSP_INPUT_SCANCODE_O, SDL_SCANCODE_O},
    {BSP_INPUT_SCANCODE_P, SDL_SCANCODE_P},
    {BSP_INPUT_SCANCODE_LEFTBRACE, SDL_SCANCODE_LEFTBRACKET},
    {BSP_INPUT_SCANCODE_RIGHTBRACE, SDL_SCANCODE_RIGHTBRACKET},
    {BSP_INPUT_SCANCODE_ENTER, SDL_SCANCODE_RETURN},
    {BSP_INPUT_SCANCODE_LEFTCTRL, SDL_SCANCODE_LCTRL},
    {BSP_INPUT_SCANCODE_A, SDL_SCANCODE_A},
    {BSP_INPUT_SCANCODE_S, SDL_SCANCODE_S},
    {BSP_INPUT_SCANCODE_D, SDL_SCANCODE_D},
    {BSP_INPUT_SCANCODE_F, SDL_SCANCODE_F},
    {BSP_INPUT_SCANCODE_G, SDL_SCANCODE_G},
    {BSP_INPUT_SCANCODE_H, SDL_SCANCODE_H},
    {BSP_INPUT_SCANCODE_J, SDL_SCANCODE_J},
    {BSP_INPUT_SCANCODE_K, SDL_SCANCODE_K},
    {BSP_INPUT_SCANCODE_L, SDL_SCANCODE_L},
    {BSP_INPUT_SCANCODE_SEMICOLON, SDL_SCANCODE_SEMICOLON},
    {BSP_INPUT_SCANCODE_APOSTROPHE, SDL_SCANCODE_APOSTROPHE},
    {BSP_INPUT_SCANCODE_GRAVE, SDL_SCANCODE_GRAVE},
    {BSP_INPUT_SCANCODE_LEFTSHIFT, SDL_SCANCODE_LSHIFT},
    {BSP_INPUT_SCANCODE_BACKSLASH, SDL_SCANCODE_BACKSLASH},
    {BSP_INPUT_SCANCODE_Z, SDL_SCANCODE_Z},
    {BSP_INPUT_SCANCODE_X, SDL_SCANCODE_X},
    {BSP_INPUT_SCANCODE_C, SDL_SCANCODE_C},
    {BSP_INPUT_SCANCODE_V, SDL_SCANCODE_V},
    {BSP_INPUT_SCANCODE_B, SDL_SCANCODE_B},
    {BSP_INPUT_SCANCODE_N, SDL_SCANCODE_N},
    {BSP_INPUT_SCANCODE_M, SDL_SCANCODE_M},
    {BSP_INPUT_SCANCODE_COMMA, SDL_SCANCODE_COMMA},
    {BSP_INPUT_SCANCODE_DOT, SDL_SCANCODE_PERIOD},
    {BSP_INPUT_SCANCODE_SLASH, SDL_SCANCODE_SLASH},
    {BSP_INPUT_SCANCODE_RIGHTSHIFT, SDL_SCANCODE_RSHIFT},
    {BSP_INPUT_SCANCODE_KPASTERISK, SDL_SCANCODE_KP_MULTIPLY},
    {BSP_INPUT_SCANCODE_LEFTALT, SDL_SCANCODE_LALT},
    {BSP_INPUT_SCANCODE_CAPSLOCK, SDL_SCANCODE_CAPSLOCK},
    {BSP_INPUT_SCANCODE_F1, SDL_SCANCODE_F1},
    {BSP_INPUT_SCANCODE_F2, SDL_SCANCODE_F2},
    {BSP_INPUT_SCANCODE_F3, SDL_SCANCODE_F3},
    {BSP_INPUT_SCANCODE_F4, SDL_SCANCODE_F4},
    {BSP_INPUT_SCANCODE_F5, SDL_SCANCODE_F5},
    {BSP_INPUT_SCANCODE_F6, SDL_SCANCODE_F6},
    {BSP_INPUT_SCANCODE_F7, SDL_SCANCODE_F7},
    {BSP_INPUT_SCANCODE_F8, SDL_SCANCODE_F8},
    {BSP_INPUT_SCANCODE_F9, SDL_SCANCODE_F9},
    {BSP_INPUT_SCANCODE_F10, SDL_SCANCODE_F10},
    {BSP_INPUT_SCANCODE_NUMLOCK, SDL_SCANCODE_NUMLOCKCLEAR},
    {BSP_INPUT_SCANCODE_SCROLLLOCK, SDL_SCANCODE_SCROLLLOCK},
    {BSP_INPUT_SCANCODE_KP7, SDL_SCANCODE_KP_7},
    {BSP_INPUT_SCANCODE_KP8, SDL_SCANCODE_KP_8},
    {BSP_INPUT_SCANCODE_KP9, SDL_SCANCODE_KP_9},
    {BSP_INPUT_SCANCODE_KPMINUS, SDL_SCANCODE_KP_MINUS},
    {BSP_INPUT_SCANCODE_KP4, SDL_SCANCODE_KP_4},
    {BSP_INPUT_SCANCODE_KP5, SDL_SCANCODE_KP_5},
    {BSP_INPUT_SCANCODE_KP6, SDL_SCANCODE_KP_6},
    {BSP_INPUT_SCANCODE_KPPLUS, SDL_SCANCODE_KP_PLUS},
    {BSP_INPUT_SCANCODE_KP1, SDL_SCANCODE_KP_1},
    {BSP_INPUT_SCANCODE_KP2, SDL_SCANCODE_KP_2},
    {BSP_INPUT_SCANCODE_KP3, SDL_SCANCODE_KP_3},
    {BSP_INPUT_SCANCODE_KP0, SDL_SCANCODE_KP_0},
    {BSP_INPUT_SCANCODE_KPDOT, SDL_SCANCODE_KP_PERIOD},
    {BSP_INPUT_SCANCODE_F11, SDL_SCANCODE_F11},
    {BSP_INPUT_SCANCODE_F12, SDL_SCANCODE_F12},
    {BSP_INPUT_SCANCODE_ESCAPED_KPENTER, SDL_SCANCODE_KP_ENTER},
    {BSP_INPUT_SCANCODE_ESCAPED_RCTRL, SDL_SCANCODE_RCTRL},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_KPSLASH, SDL_SCANCODE_KP_DIVIDE},
    {BSP_INPUT_SCANCODE_ESCAPED_RALT, SDL_SCANCODE_RALT},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_HOME, SDL_SCANCODE_HOME},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGUP, SDL_SCANCODE_PAGEUP},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_END, SDL_SCANCODE_END},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGDN, SDL_SCANCODE_PAGEDOWN},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_INSERT, SDL_SCANCODE_INSERT},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_DEL, SDL_SCANCODE_DELETE},
};

uint16_t To_HID(uint32_t pc)
{
    for (const auto& entry : scancode_map) {
        if (entry.pc == pc) {
            return entry.hid;
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}

// Mouse events from other tasks (USB host) for the game task.
struct MouseEvent
{
    enum : uint8_t
    {
        MOVE,
        BUTTON,
        WHEEL
    } type;
    bool pressed;
    int16_t a; // dx, button, or wheel steps
    int16_t b; // dy
};

QueueHandle_t mouse_queue = nullptr;

QueueHandle_t Mouse_Queue()
{
    if (mouse_queue == nullptr) {
        mouse_queue = xQueueCreate(64, sizeof(MouseEvent));
    }
    return mouse_queue;
}

void Mouse_Post(const MouseEvent& event)
{
    QueueHandle_t queue = Mouse_Queue();
    if (queue != nullptr) {
        xQueueSend(queue, &event, 0);
    }
}

} // namespace

void vc_input_mouse_move(int dx, int dy)
{
    Mouse_Post({MouseEvent::MOVE, false, (int16_t)dx, (int16_t)dy});
}

void vc_input_mouse_button(int button, bool pressed)
{
    Mouse_Post({MouseEvent::BUTTON, pressed, (int16_t)button, 0});
}

void vc_input_mouse_wheel(int steps)
{
    Mouse_Post({MouseEvent::WHEEL, false, (int16_t)steps, 0});
}

class WWKeyboardClassTanmatsu : public WWKeyboardClass
{
public:
    virtual void Fill_Buffer_From_System(void);
    virtual KeyASCIIType To_ASCII(unsigned short key);

private:
    void Handle_Scancode(uint32_t code);
    void Handle_Navigation(const bsp_input_event_args_navigation_t& nav);
    void Mouse_Button(unsigned short vk, bool pressed);
    void Move_Cursor_With_Keys();

    QueueHandle_t InputQueue = nullptr;

    // Cursor keys held down (left, right, up, down) and since when.
    bool CursorKey[4] = {};
    int64_t CursorHeldSince = 0;
    int64_t LastCursorUpdate = 0;

    // The badge's space keys held down, and whether a USB keyboard's space
    // bar is (see Handle_Scancode).
    int BadgeSpaces = 0;
    bool UsbSpaceDown = false;
};

void WWKeyboardClassTanmatsu::Mouse_Button(unsigned short vk, bool pressed)
{
    int x, y;
    Get_Video_Mouse(x, y);
    Put_Mouse_Message(vk, x, y, !pressed);
}

void WWKeyboardClassTanmatsu::Handle_Scancode(uint32_t code)
{
    // Releases have bit 7 of the last byte set.
    bool release = (code & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) != 0;
    code &= ~(uint32_t)BSP_INPUT_SCANCODE_RELEASE_MODIFIER;

    int cursor_key = -1;
    switch (code) {
    case BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT:
        cursor_key = 0;
        break;
    case BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT:
        cursor_key = 1;
        break;
    case BSP_INPUT_SCANCODE_ESCAPED_GREY_UP:
        cursor_key = 2;
        break;
    case BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN:
        cursor_key = 3;
        break;
    case BSP_INPUT_SCANCODE_SPACE:
        // The badge's three space keys come as navigation events, which are in
        // the queue before this scancode. A USB keyboard sends only the
        // scancode (from tanmatsu-duke3d).
        if (!release && BadgeSpaces == 0 && !UsbSpaceDown) {
            UsbSpaceDown = true;
            Put_Key_Message(SDL_SCANCODE_SPACE, false);
        } else if (release && UsbSpaceDown && BadgeSpaces == 0) {
            UsbSpaceDown = false;
            Put_Key_Message(SDL_SCANCODE_SPACE, true);
        }
        return;
    default:
        break;
    }

    if (cursor_key >= 0) {
        bool any_before = CursorKey[0] || CursorKey[1] || CursorKey[2] || CursorKey[3];
        CursorKey[cursor_key] = !release;
        if (!any_before && !release) {
            CursorHeldSince = LastCursorUpdate = esp_timer_get_time();
        }
        return;
    }

    uint16_t hid = To_HID(code);
    if (hid != SDL_SCANCODE_UNKNOWN) {
        Put_Key_Message(hid, release);
    }
}

void WWKeyboardClassTanmatsu::Handle_Navigation(const bsp_input_event_args_navigation_t& nav)
{
    if (nav.key == BSP_INPUT_NAVIGATION_KEY_SPACE_L || nav.key == BSP_INPUT_NAVIGATION_KEY_SPACE_M
        || nav.key == BSP_INPUT_NAVIGATION_KEY_SPACE_R) {
        BadgeSpaces += nav.state ? 1 : -1;
        if (BadgeSpaces < 0) {
            BadgeSpaces = 0;
        }
    }

    switch (nav.key) {
    case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
        Mouse_Button(VK_LBUTTON, nav.state);
        break;
    case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
        Mouse_Button(VK_RBUTTON, nav.state);
        break;
    case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
        Put_Key_Message(SDL_SCANCODE_SPACE, !nav.state);
        break;
    case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
    case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
        // The badge's volume keys set the codec volume (port/audio.c).
        if (nav.state) {
            audio_set_volume(audio_get_volume() + (nav.key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP ? 5 : -5));
        }
        break;
    default:
        break; // everything else also arrives as a scancode
    }
}

void WWKeyboardClassTanmatsu::Move_Cursor_With_Keys()
{
    if (!(CursorKey[0] || CursorKey[1] || CursorKey[2] || CursorKey[3])) {
        return;
    }

    int64_t now = esp_timer_get_time();
    float dt = (now - LastCursorUpdate) / 1000000.0f;
    float held = (now - CursorHeldSince) / 1000000.0f;
    LastCursorUpdate = now;

    // 150 px/s at first, up to 600 px/s after holding for a second.
    float speed = 150.0f + 450.0f * (held > 1.0f ? 1.0f : held);
    float dx = (CursorKey[1] ? 1.0f : 0.0f) - (CursorKey[0] ? 1.0f : 0.0f);
    float dy = (CursorKey[3] ? 1.0f : 0.0f) - (CursorKey[2] ? 1.0f : 0.0f);

    // Move_Video_Mouse applies the mouse sensitivity setting; undo that here.
    float sensitivity = Settings.Mouse.Sensitivity > 0 ? Settings.Mouse.Sensitivity / 100.0f : 1.0f;
    Move_Video_Mouse(dx * speed * dt / sensitivity, dy * speed * dt / sensitivity);
}

void WWKeyboardClassTanmatsu::Fill_Buffer_From_System(void)
{
    if (InputQueue == nullptr) {
        bsp_input_get_queue(&InputQueue);
    }

    bsp_input_event_t event;
    while (InputQueue != nullptr && !Is_Buffer_Full() && xQueueReceive(InputQueue, &event, 0) == pdTRUE) {
        switch (event.type) {
        case INPUT_EVENT_TYPE_SCANCODE:
            Handle_Scancode(event.args_scancode.scancode);
            break;
        case INPUT_EVENT_TYPE_NAVIGATION:
            Handle_Navigation(event.args_navigation);
            break;
        case INPUT_EVENT_TYPE_ACTION:
            if (event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event.args_action.state) {
                vc_tanmatsu_quit();
            }
            break;
        default:
            break;
        }
    }

    MouseEvent mouse;
    QueueHandle_t queue = Mouse_Queue();
    while (queue != nullptr && !Is_Buffer_Full() && xQueueReceive(queue, &mouse, 0) == pdTRUE) {
        switch (mouse.type) {
        case MouseEvent::MOVE:
            Move_Video_Mouse(mouse.a, mouse.b);
            break;
        case MouseEvent::BUTTON:
            Mouse_Button(mouse.a == 1 ? VK_RBUTTON : (mouse.a == 2 ? VK_MBUTTON : VK_LBUTTON), mouse.pressed);
            break;
        case MouseEvent::WHEEL:
            if (mouse.a != 0) {
                Put_Key_Message(mouse.a > 0 ? VK_MOUSEWHEEL_UP : VK_MOUSEWHEEL_DOWN, false);
            }
            break;
        }
    }

    Move_Cursor_With_Keys();
}

KeyASCIIType WWKeyboardClassTanmatsu::To_ASCII(unsigned short key)
{
    if (key & WWKEY_RLS_BIT) {
        return KA_NONE;
    }

    key &= 0xFF; // drop all mods

    if (key > ARRAY_SIZE(sdl_keymap) / 2 - 1) {
        return KA_NONE;
    }

    if (Down(VK_SHIFT) || Down(SDL_SCANCODE_RSHIFT)) {
        return sdl_keymap[key + ARRAY_SIZE(sdl_keymap) / 2];
    }
    return sdl_keymap[key];
}

WWKeyboardClass* CreateWWKeyboardClass(void)
{
    return new WWKeyboardClassTanmatsu;
}
