#include "platform.h"
#include "gl.h"
#include "render.h"
#include <SDL.h>

extern void* (*g_glGetProc)(const char*);

void platformFatal(const char* msg) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pacific Warriors", msg, nullptr); }

namespace platform {
static SDL_Window* g_win = nullptr;
static SDL_GLContext g_ctx = nullptr;
static bool g_down[256], g_pressed[256];
static int g_lastPressed = 0;
static float g_mdx = 0, g_mdy = 0;
static bool g_mbtn[4];
static SDL_GameController* g_pad = nullptr;
static bool g_fullscreen = false;
static std::string g_dropped;

static int scanToVK(int sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return 'A' + (sc - SDL_SCANCODE_A);
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_1 + 8) return '1' + (sc - SDL_SCANCODE_1);
    if (sc == SDL_SCANCODE_0) return '0';
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return VK_F1 + (sc - SDL_SCANCODE_F1);
    if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_1 + 8) return VK_NUMPAD0 + 1 + (sc - SDL_SCANCODE_KP_1);
    switch (sc) {
    case SDL_SCANCODE_KP_0: return VK_NUMPAD0;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return VK_RETURN;
    case SDL_SCANCODE_ESCAPE: return VK_ESCAPE; case SDL_SCANCODE_BACKSPACE: return VK_BACK; case SDL_SCANCODE_TAB: return VK_TAB;
    case SDL_SCANCODE_SPACE: return VK_SPACE; case SDL_SCANCODE_PAUSE: return VK_PAUSE;
    case SDL_SCANCODE_LEFT: return VK_LEFT; case SDL_SCANCODE_RIGHT: return VK_RIGHT; case SDL_SCANCODE_UP: return VK_UP; case SDL_SCANCODE_DOWN: return VK_DOWN;
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return VK_SHIFT;
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return VK_CONTROL;
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: case SDL_SCANCODE_LGUI: return VK_MENU; // Option/Cmd act as Alt on macOS
    }
    return 0;
}

bool init(int w, int h, bool fullscreen, bool hidden) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0) fatal("SDL_Init: %s", SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    if (fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    g_fullscreen = fullscreen;
    g_win = SDL_CreateWindow("Pacific Warriors", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
    if (!g_win) fatal("SDL_CreateWindow: %s", SDL_GetError());
    g_ctx = SDL_GL_CreateContext(g_win);
    if (!g_ctx) fatal("OpenGL 3.3 context: %s", SDL_GetError());
    SDL_GL_SetSwapInterval(1);
    g_glGetProc = SDL_GL_GetProcAddress;
    if (!glLoadAll(SDL_GL_GetProcAddress)) fatal("OpenGL function loading failed");
    int dw, dh; SDL_GL_GetDrawableSize(g_win, &dw, &dh);
    render::init(dw, dh);
    for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) { g_pad = SDL_GameControllerOpen(i); break; }
    SDL_ShowCursor(0);
    return true;
}
void shutdown() { if (g_ctx) SDL_GL_DeleteContext(g_ctx); if (g_win) SDL_DestroyWindow(g_win); SDL_Quit(); }

bool pumpEvents() {
    SDL_Event e; bool alive = true;
    // development aid: PW_INJECT="frame:vk,frame:vk,..." simulates key presses for automated UI tests
    static int frame = 0; frame++;
    if (const char* inj = getenv("PW_INJECT")) {
        const char* q = inj;
        while (*q) { int f = 0, vk = 0; if (sscanf(q, "%d:%d", &f, &vk) == 2 && f == frame && vk > 0 && vk < 256) { g_pressed[vk] = true; g_lastPressed = vk; } q = strchr(q, ','); if (!q) break; q++; }
    }
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT: alive = false; break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { int dw, dh; SDL_GL_GetDrawableSize(g_win, &dw, &dh); render::resize(dw, dh); }
            break;
        case SDL_KEYDOWN: {
            int vk = scanToVK(e.key.keysym.scancode);
            if (vk == VK_RETURN && (e.key.keysym.mod & (0x0100 | 0x0200))) { toggleFullscreen(); break; } // Alt+Enter
            if (vk && !e.key.repeat) { g_pressed[vk] = true; g_lastPressed = vk; }
            if (vk) g_down[vk] = true;
            break; }
        case SDL_KEYUP: { int vk = scanToVK(e.key.keysym.scancode); if (vk) g_down[vk] = false; break; }
        case SDL_MOUSEMOTION: g_mdx += (float)e.motion.xrel; g_mdy += (float)e.motion.yrel; break;
        case SDL_MOUSEBUTTONDOWN: if (e.button.button < 4) g_mbtn[e.button.button] = true; break;
        case SDL_MOUSEBUTTONUP: if (e.button.button < 4) g_mbtn[e.button.button] = false; break;
        case SDL_DROPFILE: if (e.drop.file) { g_dropped = e.drop.file; SDL_free(e.drop.file); } break;
        case SDL_CONTROLLERDEVICEADDED: if (!g_pad) for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) { g_pad = SDL_GameControllerOpen(i); break; } break;
        }
    }
    return alive;
}
void endFrameInput() { memset(g_pressed, 0, sizeof g_pressed); g_lastPressed = 0; g_mdx = g_mdy = 0; }
void swap() { SDL_GL_SwapWindow(g_win); }
double time() { return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
void sleepMs(int ms) { SDL_Delay(ms); }
bool keyDown(int vk) { return vk > 0 && vk < 256 && g_down[vk]; }
bool keyPressed(int vk) { return vk > 0 && vk < 256 && g_pressed[vk]; }
int lastKeyPressed() { return g_lastPressed; }
void mouseDelta(float& dx, float& dy) { dx = g_mdx; dy = g_mdy; }
bool mouseButton(int b) { return b >= 0 && b < 4 && g_mbtn[b]; }
void joystick(float& x, float& y, float& thr, bool& f1, bool& f2) {
    x = y = thr = 0; f1 = f2 = false;
    if (!g_pad) return;
    auto ax = [&](SDL_GameControllerAxis a) { float v = SDL_GameControllerGetAxis(g_pad, a) / 32767.f; return fabsf(v) < 0.15f ? 0.f : v; };
    x = ax(SDL_CONTROLLER_AXIS_LEFTX); y = ax(SDL_CONTROLLER_AXIS_LEFTY);
    thr = ax(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) - ax(SDL_CONTROLLER_AXIS_TRIGGERLEFT);
    f1 = SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_A) || SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    f2 = SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_B) || SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
}
void toggleFullscreen() { g_fullscreen = !g_fullscreen; SDL_SetWindowFullscreen(g_win, g_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
std::string basePath() { char* p = SDL_GetBasePath(); std::string r = p ? p : "./"; if (p) SDL_free(p); return r; }
std::string prefPath() { char* p = SDL_GetPrefPath("InterActive Vision", "Pacific Warriors"); std::string r = p ? p : "./"; if (p) SDL_free(p); return r; }
std::string vkName(int vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, (char)vk);
    switch (vk) {
    case VK_LEFT: return "LEFT"; case VK_RIGHT: return "RIGHT"; case VK_UP: return "UP"; case VK_DOWN: return "DOWN";
    case VK_SHIFT: return "SHIFT"; case VK_CONTROL: return "CTRL"; case VK_MENU: return "ALT"; case VK_SPACE: return "SPACE";
    case VK_RETURN: return "ENTER"; case VK_TAB: return "TAB"; case VK_BACK: return "BACKSPACE";
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD0 + 9) return "NUM " + std::to_string(vk - VK_NUMPAD0);
    if (vk >= VK_F1 && vk <= VK_F12) return "F" + std::to_string(vk - VK_F1 + 1);
    return "?";
}
}
namespace platform {
void setRelativeMouse(bool on) { static int cur = -1; if (cur != (int)on) { SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE); cur = on; } }
std::string takeDroppedFile() { std::string r = g_dropped; g_dropped.clear(); return r; }
int ask(const std::string& title, const std::string& text, const std::vector<std::string>& buttons) {
    std::vector<SDL_MessageBoxButtonData> b(buttons.size());
    for (size_t i = 0; i < buttons.size(); i++) {
        b[i].flags = (i == 0 ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0) | (i + 1 == buttons.size() ? SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT : 0);
        b[i].buttonid = (int)i; b[i].text = buttons[i].c_str();
    }
    SDL_MessageBoxData d = {};
    d.flags = 0x40; d.window = g_win; d.title = title.c_str(); d.message = text.c_str();
    d.numbuttons = (int)b.size(); d.buttons = b.data();
    int hit = -1;
    if (SDL_ShowMessageBox(&d, &hit) != 0) return 0;
    return hit;
}
void setTitle(const std::string& t) { if (g_win) SDL_SetWindowTitle(g_win, t.c_str()); }
void raiseWindow() { if (g_win) SDL_RaiseWindow(g_win); }
void message(const std::string& title, const std::string& text) { SDL_ShowSimpleMessageBox(0x40 /*INFORMATION*/, title.c_str(), text.c_str(), g_win); }
}
