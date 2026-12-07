/* Minimal SDL2 declarations used ONLY for the headless Linux test build in the
 * development sandbox (no SDL2 dev headers available there). Real builds
 * (macOS / Windows) use the official SDL2 headers via CMake. Layouts match
 * SDL 2.0.x ABI. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef uint8_t Uint8; typedef int8_t Sint8; typedef uint16_t Uint16; typedef int16_t Sint16;
typedef uint32_t Uint32; typedef int32_t Sint32; typedef uint64_t Uint64;
typedef enum { SDL_FALSE = 0, SDL_TRUE = 1 } SDL_bool;
typedef struct SDL_Window SDL_Window;
typedef void* SDL_GLContext;
typedef struct _SDL_GameController SDL_GameController;
typedef Uint32 SDL_AudioDeviceID;
typedef Uint16 SDL_AudioFormat;
typedef void (*SDL_AudioCallback)(void* userdata, Uint8* stream, int len);
typedef struct SDL_AudioSpec { int freq; SDL_AudioFormat format; Uint8 channels; Uint8 silence; Uint16 samples; Uint16 padding; Uint32 size; SDL_AudioCallback callback; void* userdata; } SDL_AudioSpec;
typedef struct SDL_Keysym { int scancode; Sint32 sym; Uint16 mod; Uint32 unused; } SDL_Keysym;
typedef struct SDL_KeyboardEvent { Uint32 type, timestamp, windowID; Uint8 state, repeat, padding2, padding3; SDL_Keysym keysym; } SDL_KeyboardEvent;
typedef struct SDL_WindowEvent { Uint32 type, timestamp, windowID; Uint8 event, padding1, padding2, padding3; Sint32 data1, data2; } SDL_WindowEvent;
typedef struct SDL_MouseMotionEvent { Uint32 type, timestamp, windowID, which, state; Sint32 x, y, xrel, yrel; } SDL_MouseMotionEvent;
typedef struct SDL_MouseButtonEvent { Uint32 type, timestamp, windowID, which; Uint8 button, state, clicks, padding1; Sint32 x, y; } SDL_MouseButtonEvent;
typedef struct SDL_TextInputEvent { Uint32 type, timestamp, windowID; char text[32]; } SDL_TextInputEvent;
typedef struct SDL_DropEvent { Uint32 type, timestamp; char* file; Uint32 windowID; } SDL_DropEvent;
typedef union SDL_Event { Uint32 type; SDL_KeyboardEvent key; SDL_WindowEvent window; SDL_MouseMotionEvent motion; SDL_MouseButtonEvent button; SDL_TextInputEvent text; SDL_DropEvent drop; Uint8 padding[56]; } SDL_Event;
enum { SDL_QUIT = 0x100, SDL_WINDOWEVENT = 0x200, SDL_KEYDOWN = 0x300, SDL_KEYUP = 0x301, SDL_TEXTINPUT = 0x303,
       SDL_MOUSEMOTION = 0x400, SDL_MOUSEBUTTONDOWN = 0x401, SDL_MOUSEBUTTONUP = 0x402,
       SDL_CONTROLLERDEVICEADDED = 0x653, SDL_DROPFILE = 0x1000, SDL_CONTROLLERDEVICEREMOVED = 0x654 };
#define SDL_INIT_TIMER 0x1u
#define SDL_INIT_AUDIO 0x10u
#define SDL_INIT_VIDEO 0x20u
#define SDL_INIT_JOYSTICK 0x200u
#define SDL_INIT_GAMECONTROLLER 0x2000u
#define SDL_INIT_EVENTS 0x4000u
#define SDL_WINDOW_FULLSCREEN 0x1u
#define SDL_WINDOW_OPENGL 0x2u
#define SDL_WINDOW_SHOWN 0x4u
#define SDL_WINDOW_HIDDEN 0x8u
#define SDL_WINDOW_RESIZABLE 0x20u
#define SDL_WINDOW_FULLSCREEN_DESKTOP (0x1u|0x1000u)
#define SDL_WINDOW_ALLOW_HIGHDPI 0x2000u
#define SDL_WINDOWPOS_CENTERED 0x2FFF0000u
#define SDL_WINDOWEVENT_SIZE_CHANGED 6
#define SDL_MESSAGEBOX_ERROR 0x10u
#define AUDIO_S16LSB 0x8010
#define AUDIO_S16SYS AUDIO_S16LSB
typedef enum { SDL_GL_RED_SIZE, SDL_GL_GREEN_SIZE, SDL_GL_BLUE_SIZE, SDL_GL_ALPHA_SIZE, SDL_GL_BUFFER_SIZE, SDL_GL_DOUBLEBUFFER, SDL_GL_DEPTH_SIZE,
  SDL_GL_STENCIL_SIZE, SDL_GL_ACCUM_RED_SIZE, SDL_GL_ACCUM_GREEN_SIZE, SDL_GL_ACCUM_BLUE_SIZE, SDL_GL_ACCUM_ALPHA_SIZE, SDL_GL_STEREO,
  SDL_GL_MULTISAMPLEBUFFERS, SDL_GL_MULTISAMPLESAMPLES, SDL_GL_ACCELERATED_VISUAL, SDL_GL_RETAINED_BACKING, SDL_GL_CONTEXT_MAJOR_VERSION,
  SDL_GL_CONTEXT_MINOR_VERSION, SDL_GL_CONTEXT_EGL, SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_PROFILE_MASK } SDL_GLattr;
#define SDL_GL_CONTEXT_PROFILE_CORE 0x1
#define SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG 0x2
enum { SDL_SCANCODE_A = 4, SDL_SCANCODE_Z = 29, SDL_SCANCODE_1 = 30, SDL_SCANCODE_0 = 39, SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_ESCAPE = 41,
  SDL_SCANCODE_BACKSPACE = 42, SDL_SCANCODE_TAB = 43, SDL_SCANCODE_SPACE = 44, SDL_SCANCODE_F1 = 58, SDL_SCANCODE_F12 = 69,
  SDL_SCANCODE_PAUSE = 72, SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT = 80, SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82,
  SDL_SCANCODE_KP_ENTER = 88, SDL_SCANCODE_KP_1 = 89, SDL_SCANCODE_KP_0 = 98, SDL_SCANCODE_LCTRL = 224, SDL_SCANCODE_LSHIFT = 225,
  SDL_SCANCODE_LALT = 226, SDL_SCANCODE_LGUI = 227, SDL_SCANCODE_RCTRL = 228, SDL_SCANCODE_RSHIFT = 229, SDL_SCANCODE_RALT = 230,
  SDL_NUM_SCANCODES = 512 };
typedef enum { SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT } SDL_GameControllerAxis;
typedef enum { SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_GUIDE,
  SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
  SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT } SDL_GameControllerButton;

int SDL_Init(Uint32 flags); void SDL_Quit(void); const char* SDL_GetError(void);
SDL_Window* SDL_CreateWindow(const char* title, int x, int y, int w, int h, Uint32 flags);
void SDL_DestroyWindow(SDL_Window*); int SDL_SetWindowFullscreen(SDL_Window*, Uint32 flags);
void SDL_GetWindowSize(SDL_Window*, int*, int*);
int SDL_GL_SetAttribute(SDL_GLattr attr, int value); SDL_GLContext SDL_GL_CreateContext(SDL_Window*);
void SDL_GL_DeleteContext(SDL_GLContext); int SDL_GL_SetSwapInterval(int); void SDL_GL_SwapWindow(SDL_Window*);
void* SDL_GL_GetProcAddress(const char*); void SDL_GL_GetDrawableSize(SDL_Window*, int*, int*);
int SDL_PollEvent(SDL_Event*); const Uint8* SDL_GetKeyboardState(int* numkeys);
Uint32 SDL_GetTicks(void); Uint64 SDL_GetPerformanceCounter(void); Uint64 SDL_GetPerformanceFrequency(void); void SDL_Delay(Uint32 ms);
typedef struct { Uint32 flags; int buttonid; const char* text; } SDL_MessageBoxButtonData;
typedef struct { Uint32 flags; SDL_Window* window; const char* title; const char* message; int numbuttons;
                 const SDL_MessageBoxButtonData* buttons; const void* colorScheme; } SDL_MessageBoxData;
#define SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT 1u
#define SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT 2u
int SDL_ShowMessageBox(const SDL_MessageBoxData* data, int* buttonid); void SDL_RaiseWindow(SDL_Window*); void SDL_SetWindowTitle(SDL_Window*, const char*);
int SDL_ShowCursor(int toggle); int SDL_ShowSimpleMessageBox(Uint32 flags, const char* title, const char* message, SDL_Window* window);
char* SDL_GetBasePath(void); char* SDL_GetPrefPath(const char* org, const char* app); void SDL_free(void*);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char* device, int iscapture, const SDL_AudioSpec* desired, SDL_AudioSpec* obtained, int allowed_changes);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on); void SDL_LockAudioDevice(SDL_AudioDeviceID dev); void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev);
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev);
int SDL_NumJoysticks(void); int SDL_IsGameController(int joystick_index); SDL_GameController* SDL_GameControllerOpen(int joystick_index);
Sint16 SDL_GameControllerGetAxis(SDL_GameController*, SDL_GameControllerAxis); Uint8 SDL_GameControllerGetButton(SDL_GameController*, SDL_GameControllerButton);
Uint32 SDL_GetRelativeMouseState(int* x, int* y); int SDL_SetRelativeMouseMode(SDL_bool enabled);
#ifdef __cplusplus
}
#endif
