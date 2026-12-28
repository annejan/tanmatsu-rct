// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SDL 2 functions that OpenRCT2's window code (openrct2-ui) calls, on
// the badge: one window of 800x480, events made from the badge's keyboard
// and a USB mouse (rct_host_input()), the pointer drawn by the app. SDL's
// own headers are used unchanged. The key tables are from tanmatsu-keen's
// port/sdl2_events.c.
//
// Keys: the three keys below the space bar are the left, middle and right
// mouse button. Fn with an arrow moves the pointer; Fn with F1..F6 is F7..F12,
// Fn with Backspace is Delete. The power button asks the game to end.

#include "rct_host.h"

#include <SDL.h>
#include <cstring>
#include <deque>

struct SDL_Cursor
{
    uint8_t data[128];
    uint8_t mask[128];
    int hotX, hotY;
    bool shape;
};

extern "C" void rct_engine_commands(void); // rct_engine.cpp

namespace
{
    constexpr int screenWidth = 800, screenHeight = 480;

    std::deque<SDL_Event> events;
    Uint8 keyState[SDL_NUM_SCANCODES];
    int mouseX = screenWidth / 2, mouseY = screenHeight / 2;
    Uint32 mouseButtons;
    bool textInput, fnHeld, cursorShown = true;
    bool arrowHeld[4]; // left, right, up, down, while Fn is down
    int64_t arrowsAt;
    float arrowSpeed;
    SDL_Cursor* currentCursor;
    int windowHandle;

    // PC scancode set 1 (what the badge's keyboard driver sends) to SDL.
    const Uint8 set1[0x59] = {
        0,
        SDL_SCANCODE_ESCAPE,
        SDL_SCANCODE_1,
        SDL_SCANCODE_2,
        SDL_SCANCODE_3,
        SDL_SCANCODE_4,
        SDL_SCANCODE_5,
        SDL_SCANCODE_6,
        SDL_SCANCODE_7,
        SDL_SCANCODE_8,
        SDL_SCANCODE_9,
        SDL_SCANCODE_0,
        SDL_SCANCODE_MINUS,
        SDL_SCANCODE_EQUALS,
        SDL_SCANCODE_BACKSPACE,
        SDL_SCANCODE_TAB,
        SDL_SCANCODE_Q,
        SDL_SCANCODE_W,
        SDL_SCANCODE_E,
        SDL_SCANCODE_R,
        SDL_SCANCODE_T,
        SDL_SCANCODE_Y,
        SDL_SCANCODE_U,
        SDL_SCANCODE_I,
        SDL_SCANCODE_O,
        SDL_SCANCODE_P,
        SDL_SCANCODE_LEFTBRACKET,
        SDL_SCANCODE_RIGHTBRACKET,
        SDL_SCANCODE_RETURN,
        SDL_SCANCODE_LCTRL,
        SDL_SCANCODE_A,
        SDL_SCANCODE_S,
        SDL_SCANCODE_D,
        SDL_SCANCODE_F,
        SDL_SCANCODE_G,
        SDL_SCANCODE_H,
        SDL_SCANCODE_J,
        SDL_SCANCODE_K,
        SDL_SCANCODE_L,
        SDL_SCANCODE_SEMICOLON,
        SDL_SCANCODE_APOSTROPHE,
        SDL_SCANCODE_GRAVE,
        SDL_SCANCODE_LSHIFT,
        SDL_SCANCODE_BACKSLASH,
        SDL_SCANCODE_Z,
        SDL_SCANCODE_X,
        SDL_SCANCODE_C,
        SDL_SCANCODE_V,
        SDL_SCANCODE_B,
        SDL_SCANCODE_N,
        SDL_SCANCODE_M,
        SDL_SCANCODE_COMMA,
        SDL_SCANCODE_PERIOD,
        SDL_SCANCODE_SLASH,
        SDL_SCANCODE_RSHIFT,
        SDL_SCANCODE_KP_MULTIPLY,
        SDL_SCANCODE_LALT,
        SDL_SCANCODE_SPACE,
        SDL_SCANCODE_CAPSLOCK,
        SDL_SCANCODE_F1,
        SDL_SCANCODE_F2,
        SDL_SCANCODE_F3,
        SDL_SCANCODE_F4,
        SDL_SCANCODE_F5,
        SDL_SCANCODE_F6,
        SDL_SCANCODE_F7,
        SDL_SCANCODE_F8,
        SDL_SCANCODE_F9,
        SDL_SCANCODE_F10,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        SDL_SCANCODE_F11,
        SDL_SCANCODE_F12,
    };
    constexpr uint32_t set1Fn = 0x55, set1Release = 0x80;

    SDL_Scancode toScancode(uint32_t code)
    {
        switch (code)
        {
            case 0xe01c:
                return SDL_SCANCODE_KP_ENTER;
            case 0xe01d:
                return SDL_SCANCODE_RCTRL;
            case 0xe038:
                return SDL_SCANCODE_RALT;
            case 0xe047:
                return SDL_SCANCODE_HOME;
            case 0xe048:
                return SDL_SCANCODE_UP;
            case 0xe049:
                return SDL_SCANCODE_PAGEUP;
            case 0xe04b:
                return SDL_SCANCODE_LEFT;
            case 0xe04d:
                return SDL_SCANCODE_RIGHT;
            case 0xe04f:
                return SDL_SCANCODE_END;
            case 0xe050:
                return SDL_SCANCODE_DOWN;
            case 0xe051:
                return SDL_SCANCODE_PAGEDOWN;
            case 0xe052:
                return SDL_SCANCODE_INSERT;
            case 0xe053:
                return SDL_SCANCODE_DELETE;
            case 0xe05b:
                return SDL_SCANCODE_LGUI;
            default:
                return code < sizeof(set1) ? static_cast<SDL_Scancode>(set1[code]) : SDL_SCANCODE_UNKNOWN;
        }
    }

    // The keycode of a scancode on a US layout, as SDL's default keymap has it.
    SDL_Keycode toKeycode(SDL_Scancode sc)
    {
        if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z)
            return 'a' + (sc - SDL_SCANCODE_A);
        if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9)
            return '1' + (sc - SDL_SCANCODE_1);
        switch (sc)
        {
            case SDL_SCANCODE_0:
                return '0';
            case SDL_SCANCODE_RETURN:
                return SDLK_RETURN;
            case SDL_SCANCODE_ESCAPE:
                return SDLK_ESCAPE;
            case SDL_SCANCODE_BACKSPACE:
                return SDLK_BACKSPACE;
            case SDL_SCANCODE_TAB:
                return SDLK_TAB;
            case SDL_SCANCODE_SPACE:
                return SDLK_SPACE;
            case SDL_SCANCODE_MINUS:
                return '-';
            case SDL_SCANCODE_EQUALS:
                return '=';
            case SDL_SCANCODE_LEFTBRACKET:
                return '[';
            case SDL_SCANCODE_RIGHTBRACKET:
                return ']';
            case SDL_SCANCODE_BACKSLASH:
                return '\\';
            case SDL_SCANCODE_SEMICOLON:
                return ';';
            case SDL_SCANCODE_APOSTROPHE:
                return '\'';
            case SDL_SCANCODE_GRAVE:
                return '`';
            case SDL_SCANCODE_COMMA:
                return ',';
            case SDL_SCANCODE_PERIOD:
                return '.';
            case SDL_SCANCODE_SLASH:
                return '/';
            case SDL_SCANCODE_DELETE:
                return SDLK_DELETE;
            default:
                return SDL_SCANCODE_TO_KEYCODE(sc);
        }
    }

    struct KeyName
    {
        SDL_Scancode sc;
        const char* name;
    };
    // SDL's names (SDL/src/events/SDL_keyboard.c) for the keys the badge has.
    const KeyName keyNames[] = {
        { SDL_SCANCODE_RETURN, "Return" },     { SDL_SCANCODE_ESCAPE, "Escape" },     { SDL_SCANCODE_BACKSPACE, "Backspace" },
        { SDL_SCANCODE_TAB, "Tab" },           { SDL_SCANCODE_SPACE, "Space" },       { SDL_SCANCODE_CAPSLOCK, "CapsLock" },
        { SDL_SCANCODE_INSERT, "Insert" },     { SDL_SCANCODE_HOME, "Home" },         { SDL_SCANCODE_PAGEUP, "PageUp" },
        { SDL_SCANCODE_DELETE, "Delete" },     { SDL_SCANCODE_END, "End" },           { SDL_SCANCODE_PAGEDOWN, "PageDown" },
        { SDL_SCANCODE_RIGHT, "Right" },       { SDL_SCANCODE_LEFT, "Left" },         { SDL_SCANCODE_DOWN, "Down" },
        { SDL_SCANCODE_UP, "Up" },             { SDL_SCANCODE_LCTRL, "Left Ctrl" },   { SDL_SCANCODE_LSHIFT, "Left Shift" },
        { SDL_SCANCODE_LALT, "Left Alt" },     { SDL_SCANCODE_LGUI, "Left GUI" },     { SDL_SCANCODE_RCTRL, "Right Ctrl" },
        { SDL_SCANCODE_RSHIFT, "Right Shift" }, { SDL_SCANCODE_RALT, "Right Alt" },   { SDL_SCANCODE_RGUI, "Right GUI" },
        { SDL_SCANCODE_F1, "F1" },             { SDL_SCANCODE_F2, "F2" },             { SDL_SCANCODE_F3, "F3" },
        { SDL_SCANCODE_F4, "F4" },             { SDL_SCANCODE_F5, "F5" },             { SDL_SCANCODE_F6, "F6" },
        { SDL_SCANCODE_F7, "F7" },             { SDL_SCANCODE_F8, "F8" },             { SDL_SCANCODE_F9, "F9" },
        { SDL_SCANCODE_F10, "F10" },           { SDL_SCANCODE_F11, "F11" },           { SDL_SCANCODE_F12, "F12" },
        { SDL_SCANCODE_KP_ENTER, "Keypad Enter" },
    };

    Uint16 modState()
    {
        Uint16 mod = 0;
        if (keyState[SDL_SCANCODE_LSHIFT])
            mod |= KMOD_LSHIFT;
        if (keyState[SDL_SCANCODE_RSHIFT])
            mod |= KMOD_RSHIFT;
        if (keyState[SDL_SCANCODE_LCTRL])
            mod |= KMOD_LCTRL;
        if (keyState[SDL_SCANCODE_RCTRL])
            mod |= KMOD_RCTRL;
        if (keyState[SDL_SCANCODE_LALT])
            mod |= KMOD_LALT;
        if (keyState[SDL_SCANCODE_RALT])
            mod |= KMOD_RALT;
        if (keyState[SDL_SCANCODE_LGUI])
            mod |= KMOD_LGUI;
        return mod;
    }

    void pushKey(SDL_Scancode sc, bool pressed, uint32_t ms)
    {
        if (sc == SDL_SCANCODE_UNKNOWN || (keyState[sc] != 0) == pressed)
            return;
        keyState[sc] = pressed ? 1 : 0;
        SDL_Event e{};
        e.type = pressed ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.timestamp = ms;
        e.key.windowID = 1;
        e.key.state = pressed ? SDL_PRESSED : SDL_RELEASED;
        e.key.keysym.scancode = sc;
        e.key.keysym.sym = toKeycode(sc);
        e.key.keysym.mod = modState();
        events.push_back(e);

        const SDL_Keycode sym = e.key.keysym.sym;
        if (!pressed || !textInput || sym < 32 || sym > 126 || (e.key.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) != 0)
            return;
        char c = static_cast<char>(sym);
        if ((e.key.keysym.mod & KMOD_SHIFT) != 0)
        {
            static const char plain[] = "1234567890-=[]\\;'`,./";
            static const char shifted[] = "!@#$%^&*()_+{}|:\"~<>?";
            if (c >= 'a' && c <= 'z')
                c -= 32;
            else if (const char* at = strchr(plain, c))
                c = shifted[at - plain];
        }
        SDL_Event t{};
        t.type = SDL_TEXTINPUT;
        t.text.timestamp = ms;
        t.text.windowID = 1;
        t.text.text[0] = c;
        events.push_back(t);
    }

    void pushButton(Uint8 button, bool pressed, uint32_t ms)
    {
        const Uint32 bit = SDL_BUTTON(button);
        if (((mouseButtons & bit) != 0) == pressed)
            return;
        mouseButtons = pressed ? (mouseButtons | bit) : (mouseButtons & ~bit);
        SDL_Event e{};
        e.type = pressed ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.timestamp = ms;
        e.button.windowID = 1;
        e.button.button = button;
        e.button.state = pressed ? SDL_PRESSED : SDL_RELEASED;
        e.button.clicks = 1;
        e.button.x = mouseX;
        e.button.y = mouseY;
        events.push_back(e);
    }

    void movePointer(int dx, int dy, uint32_t ms)
    {
        const int x = std::min(std::max(mouseX + dx, 0), screenWidth - 1);
        const int y = std::min(std::max(mouseY + dy, 0), screenHeight - 1);
        if (x == mouseX && y == mouseY)
            return;
        SDL_Event e{};
        e.type = SDL_MOUSEMOTION;
        e.motion.timestamp = ms;
        e.motion.windowID = 1;
        e.motion.state = mouseButtons;
        e.motion.x = x;
        e.motion.y = y;
        e.motion.xrel = x - mouseX;
        e.motion.yrel = y - mouseY;
        mouseX = x;
        mouseY = y;
        // One motion event a look is enough: the last one has the place.
        if (!events.empty() && events.back().type == SDL_MOUSEMOTION)
        {
            e.motion.xrel += events.back().motion.xrel;
            e.motion.yrel += events.back().motion.yrel;
            events.back() = e;
        }
        else
            events.push_back(e);
        rct_host_cursor_at(mouseX, mouseY);
    }

    void scancode(uint32_t code, uint32_t ms)
    {
        const bool pressed = (code & set1Release) == 0;
        code &= ~set1Release;
        if (code == set1Fn)
        {
            fnHeld = pressed;
            if (!pressed)
                memset(arrowHeld, 0, sizeof(arrowHeld));
            return;
        }
        SDL_Scancode sc = toScancode(code);
        int arrow = sc == SDL_SCANCODE_LEFT ? 0 : sc == SDL_SCANCODE_RIGHT ? 1 : sc == SDL_SCANCODE_UP ? 2 : sc == SDL_SCANCODE_DOWN ? 3 : -1;
        if (arrow >= 0 && (fnHeld || arrowHeld[arrow]))
        {
            if (pressed && !arrowHeld[0] && !arrowHeld[1] && !arrowHeld[2] && !arrowHeld[3])
            {
                arrowsAt = rct_host_time_us();
                arrowSpeed = 60.0f;
            }
            arrowHeld[arrow] = pressed;
            return;
        }
        if (fnHeld && pressed)
        {
            if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F6)
                sc = static_cast<SDL_Scancode>(sc + 6);
            else if (sc == SDL_SCANCODE_BACKSPACE)
                sc = SDL_SCANCODE_DELETE;
        }
        else if (!pressed)
        {
            // The key that went down with Fn goes up whatever Fn does now.
            if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F6 && keyState[sc + 6])
                sc = static_cast<SDL_Scancode>(sc + 6);
            else if (sc == SDL_SCANCODE_BACKSPACE && keyState[SDL_SCANCODE_DELETE])
                sc = SDL_SCANCODE_DELETE;
        }
        pushKey(sc, pressed, ms);
    }

    // Fn with arrows: the pointer starts slow and gets faster.
    void arrowsMove(uint32_t ms)
    {
        if (!arrowHeld[0] && !arrowHeld[1] && !arrowHeld[2] && !arrowHeld[3])
            return;
        const int64_t now = rct_host_time_us();
        const float seconds = static_cast<float>(now - arrowsAt) / 1e6f;
        static float restX, restY;
        const float step = arrowSpeed * seconds;
        if (step < 1.0f)
            return;
        arrowsAt = now;
        arrowSpeed = std::min(arrowSpeed + 500.0f * seconds, 600.0f);
        restX += step * static_cast<float>(arrowHeld[1] - arrowHeld[0]);
        restY += step * static_cast<float>(arrowHeld[3] - arrowHeld[2]);
        const int dx = static_cast<int>(restX), dy = static_cast<int>(restY);
        restX -= static_cast<float>(dx);
        restY -= static_cast<float>(dy);
        movePointer(dx, dy, ms);
    }

    void pump()
    {
        rct_engine_commands();
        rct_input_t in;
        for (int n = 0; n < 256 && rct_host_input(&in); n++)
        {
            const auto ms = static_cast<uint32_t>(in.t / 1000);
            switch (in.kind)
            {
                case RCT_IN_SCANCODE:
                    scancode(in.code, ms);
                    break;
                case RCT_IN_SPACE_L:
                case RCT_IN_SPACE_M:
                {
                    // Both are the left button: the game has no use for the
                    // middle one. It goes up when neither is down, so a thumb
                    // that slides from one to the other does not let go.
                    static bool held[2];
                    held[in.kind == RCT_IN_SPACE_M] = in.code != 0;
                    pushButton(SDL_BUTTON_LEFT, held[0] || held[1], ms);
                    break;
                }
                case RCT_IN_SPACE_R:
                    pushButton(SDL_BUTTON_RIGHT, in.code != 0, ms);
                    break;
                case RCT_IN_POWER:
                {
                    SDL_Event e{};
                    e.type = SDL_QUIT;
                    e.quit.timestamp = ms;
                    events.push_back(e);
                    break;
                }
                case RCT_IN_MOUSE:
                    movePointer(in.dx, in.dy, ms);
                    for (int b = 0; b < 3; b++)
                    {
                        static const Uint8 sdlButton[3] = { SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE };
                        if ((in.changed & (1 << b)) != 0)
                            pushButton(sdlButton[b], (in.buttons & (1 << b)) != 0, ms);
                    }
                    if (in.wheel != 0)
                    {
                        SDL_Event e{};
                        e.type = SDL_MOUSEWHEEL;
                        e.wheel.timestamp = ms;
                        e.wheel.windowID = 1;
                        e.wheel.y = in.wheel;
                        events.push_back(e);
                    }
                    break;
                default:
                    break;
            }
        }
        arrowsMove(static_cast<uint32_t>(rct_host_time_us() / 1000));
    }

    void showCursor()
    {
        if (cursorShown && currentCursor != nullptr && currentCursor->shape)
            rct_host_cursor_shape(currentCursor->data, currentCursor->mask, currentCursor->hotX, currentCursor->hotY);
        else
            rct_host_cursor_shape(nullptr, nullptr, 0, 0);
    }
} // namespace

extern "C" {

int SDL_Init(Uint32)
{
    return 0;
}

void SDL_QuitSubSystem(Uint32)
{
}

const char* SDL_GetError(void)
{
    return "";
}

SDL_bool SDL_SetHint(const char*, const char*)
{
    return SDL_TRUE;
}

Uint32 SDL_GetTicks(void)
{
    return static_cast<Uint32>(rct_host_time_us() / 1000);
}

void SDL_free(void* mem)
{
    free(mem);
}

// ---- The window: the panel ----

SDL_Window* SDL_CreateWindow(const char*, int, int, int, int, Uint32)
{
    rct_host_cursor_at(mouseX, mouseY);
    return reinterpret_cast<SDL_Window*>(&windowHandle);
}

void SDL_DestroyWindow(SDL_Window*)
{
}

void SDL_GetWindowSize(SDL_Window*, int* w, int* h)
{
    if (w != nullptr)
        *w = screenWidth;
    if (h != nullptr)
        *h = screenHeight;
}

void SDL_GetWindowPosition(SDL_Window*, int* x, int* y)
{
    if (x != nullptr)
        *x = 0;
    if (y != nullptr)
        *y = 0;
}

Uint32 SDL_GetWindowFlags(SDL_Window*)
{
    return SDL_WINDOW_SHOWN | SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS | SDL_WINDOW_FULLSCREEN;
}

int SDL_GetWindowDisplayIndex(SDL_Window*)
{
    return 0;
}

void SDL_SetWindowMinimumSize(SDL_Window*, int, int)
{
}

void SDL_SetWindowSize(SDL_Window*, int, int)
{
}

int SDL_SetWindowFullscreen(SDL_Window*, Uint32)
{
    return 0;
}

void SDL_SetWindowGrab(SDL_Window*, SDL_bool)
{
}

void SDL_MaximizeWindow(SDL_Window*)
{
}

void SDL_RestoreWindow(SDL_Window*)
{
}

static void panelMode(SDL_DisplayMode* mode)
{
    mode->format = SDL_PIXELFORMAT_RGB565;
    mode->w = screenWidth;
    mode->h = screenHeight;
    mode->refresh_rate = 60;
    mode->driverdata = nullptr;
}

int SDL_GetDesktopDisplayMode(int, SDL_DisplayMode* mode)
{
    panelMode(mode);
    return 0;
}

int SDL_GetDisplayMode(int, int, SDL_DisplayMode* mode)
{
    panelMode(mode);
    return 0;
}

int SDL_GetNumDisplayModes(int)
{
    return 1;
}

void SDL_EnableScreenSaver(void)
{
}

void SDL_DisableScreenSaver(void)
{
}

// ---- Events ----

// The test script's "engine point": the pointer to a place, as a motion of the mouse.
extern "C" void rct_sdl_point(int x, int y)
{
    movePointer(x - mouseX, y - mouseY, static_cast<uint32_t>(rct_host_time_us() / 1000));
}

int SDL_PollEvent(SDL_Event* event)
{
    if (events.empty())
        pump();
    if (events.empty())
        return 0;
    if (event != nullptr)
    {
        *event = events.front();
        events.pop_front();
    }
    return 1;
}

const Uint8* SDL_GetKeyboardState(int* numkeys)
{
    if (numkeys != nullptr)
        *numkeys = SDL_NUM_SCANCODES;
    return keyState;
}

SDL_Keymod SDL_GetModState(void)
{
    return static_cast<SDL_Keymod>(modState());
}

Uint32 SDL_GetMouseState(int* x, int* y)
{
    if (x != nullptr)
        *x = mouseX;
    if (y != nullptr)
        *y = mouseY;
    return mouseButtons;
}

void SDL_WarpMouseInWindow(SDL_Window*, int x, int y)
{
    mouseX = std::min(std::max(x, 0), screenWidth - 1);
    mouseY = std::min(std::max(y, 0), screenHeight - 1);
    rct_host_cursor_at(mouseX, mouseY);
}

SDL_Keycode SDL_GetKeyFromScancode(SDL_Scancode scancode)
{
    return toKeycode(scancode);
}

SDL_Scancode SDL_GetScancodeFromKey(SDL_Keycode key)
{
    if ((key & SDLK_SCANCODE_MASK) != 0)
        return static_cast<SDL_Scancode>(key & ~SDLK_SCANCODE_MASK);
    for (int sc = 1; sc < SDL_SCANCODE_APPLICATION; sc++)
    {
        if (toKeycode(static_cast<SDL_Scancode>(sc)) == key)
            return static_cast<SDL_Scancode>(sc);
    }
    return SDL_SCANCODE_UNKNOWN;
}

// As SDL 2: a key with a character is named by the character, letters in
// upper case.
const char* SDL_GetKeyName(SDL_Keycode key)
{
    static char name[2];
    const SDL_Scancode sc = SDL_GetScancodeFromKey(key);
    for (const auto& k : keyNames)
    {
        if (k.sc == sc)
            return k.name;
    }
    if (key < 32 || key > 126)
        return "";
    name[0] = static_cast<char>(key >= 'a' && key <= 'z' ? key - 32 : key);
    return name;
}

SDL_Keycode SDL_GetKeyFromName(const char* name)
{
    if (name == nullptr || name[0] == '\0')
        return SDLK_UNKNOWN;
    if (name[1] == '\0')
        return name[0] >= 'A' && name[0] <= 'Z' ? name[0] + 32 : name[0];
    for (const auto& k : keyNames)
    {
        if (SDL_strcasecmp(k.name, name) == 0)
            return toKeycode(k.sc);
    }
    return SDLK_UNKNOWN;
}

int SDL_strcasecmp(const char* a, const char* b)
{
    return strcasecmp(a, b);
}

// ---- Text entry, clipboard, joysticks ----

void SDL_StartTextInput(void)
{
    textInput = true;
}

void SDL_StopTextInput(void)
{
    textInput = false;
}

SDL_bool SDL_IsTextInputActive(void)
{
    return textInput ? SDL_TRUE : SDL_FALSE;
}

void SDL_SetTextInputRect(const SDL_Rect*)
{
}

int SDL_SetClipboardText(const char*)
{
    return -1;
}

char* SDL_GetClipboardText(void)
{
    return strdup("");
}

SDL_bool SDL_HasClipboardText(void)
{
    return SDL_FALSE;
}

int SDL_NumJoysticks(void)
{
    return 0;
}

SDL_Joystick* SDL_JoystickOpen(int)
{
    return nullptr;
}

int SDL_JoystickNumHats(SDL_Joystick*)
{
    return 0;
}

Uint8 SDL_JoystickGetHat(SDL_Joystick*, int)
{
    return 0;
}

Uint8 SDL_JoystickGetButton(SDL_Joystick*, int)
{
    return 0;
}

// ---- The pointer: the app draws it over the game's picture ----

SDL_Cursor* SDL_CreateCursor(const Uint8* data, const Uint8* mask, int w, int h, int hot_x, int hot_y)
{
    auto cursor = new SDL_Cursor{};
    if (w == 32 && h == 32)
    {
        memcpy(cursor->data, data, sizeof(cursor->data));
        memcpy(cursor->mask, mask, sizeof(cursor->mask));
        cursor->hotX = hot_x;
        cursor->hotY = hot_y;
        cursor->shape = true;
    }
    return cursor;
}

// An arrow, for the two cursors that upstream takes from the system.
SDL_Cursor* SDL_CreateSystemCursor(SDL_SystemCursor)
{
    auto cursor = new SDL_Cursor{};
    for (int y = 0; y < 16; y++)
    {
        // Row y: a black edge around y white pixels.
        const uint32_t edge = (0xC0000000u >> y) | 0x80000000u | (y == 15 ? 0xFFFF0000u : 0);
        const uint32_t fill = y == 0 ? 0x80000000u : ~(0xFFFFFFFFu >> (y + 1));
        for (int b = 0; b < 4; b++)
        {
            cursor->data[y * 4 + b] = static_cast<uint8_t>((edge & fill) >> (24 - 8 * b));
            cursor->mask[y * 4 + b] = static_cast<uint8_t>(fill >> (24 - 8 * b));
        }
    }
    cursor->shape = true;
    return cursor;
}

void SDL_FreeCursor(SDL_Cursor* cursor)
{
    if (cursor == currentCursor)
        currentCursor = nullptr;
    delete cursor;
}

void SDL_SetCursor(SDL_Cursor* cursor)
{
    if (cursor != nullptr)
        currentCursor = cursor;
    showCursor();
}

int SDL_ShowCursor(int toggle)
{
    if (toggle >= 0)
    {
        cursorShown = toggle != 0;
        showCursor();
    }
    return cursorShown ? 1 : 0;
}

} // extern "C"
