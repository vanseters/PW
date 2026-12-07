#pragma once
#include "common.h"

// Thin SDL2 wrapper. Key codes are Windows virtual-key codes, matching CONFIGS\KEYS.DAT of the original.
namespace platform {
bool init(int w, int h, bool fullscreen, bool hidden);
void shutdown();
bool pumpEvents();             // false when the user closed the window
void swap();
double time();                 // seconds
void sleepMs(int ms);
bool keyDown(int vk);          // currently held
bool keyPressed(int vk);       // went down this frame
int lastKeyPressed();          // VK of last key pressed this frame (0 if none)
void endFrameInput();
void mouseDelta(float& dx, float& dy); bool mouseButton(int b);
void joystick(float& x, float& y, float& throttle, bool& fire1, bool& fire2);
void toggleFullscreen();
void setRelativeMouse(bool on);
std::string basePath();
std::string prefPath();
std::string vkName(int vk);
std::string takeDroppedFile();   // file dropped on the window (or the macOS dock icon)
void message(const std::string& title, const std::string& text);
int ask(const std::string& title, const std::string& text, const std::vector<std::string>& buttons); // index of button, -1 = closed
std::string openFileDialog(const std::string& title);   // native "Open" window for a CD image; "" if cancelled
void raiseWindow();
void setTitle(const std::string& title);
}

#ifndef VK_BACK   // identical to the Win32 virtual-key codes; use windows.h's if already defined
enum VK {
    VK_BACK = 8, VK_TAB = 9, VK_RETURN = 13, VK_SHIFT = 16, VK_CONTROL = 17, VK_MENU = 18, VK_PAUSE = 19, VK_ESCAPE = 27, VK_SPACE = 32,
    VK_LEFT = 37, VK_UP = 38, VK_RIGHT = 39, VK_DOWN = 40,
    VK_NUMPAD0 = 0x60, VK_NUMPAD4 = 0x64, VK_NUMPAD5 = 0x65, VK_NUMPAD6 = 0x66, VK_NUMPAD8 = 0x68,
    VK_F1 = 0x70, VK_F4 = 0x73, VK_F10 = 0x79, VK_F11 = 0x7A, VK_F12 = 0x7B,
};
#endif
