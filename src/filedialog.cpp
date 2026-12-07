// Native "Open file" window used by first-time setup to pick the original CD image (Pw.cue / Pw.bin).
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")
#include "platform.h"

static std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
static std::string narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
std::string platform::openFileDialog(const std::string& title) {
    wchar_t file[4096] = L"";
    std::wstring t = widen(title);
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof of;
    of.hwndOwner = GetActiveWindow();
    of.lpstrFilter = L"CD image (Pw.cue, Pw.bin)\0*.cue;*.bin\0All files\0*.*\0";
    of.lpstrFile = file; of.nMaxFile = 4096;
    of.lpstrTitle = t.c_str();
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&of)) return "";
    return narrow(file);
}

#elif defined(__APPLE__)
#include "platform.h"
// implemented in filedialog_mac.mm
std::string pwMacOpenFileDialog(const char* title);
std::string platform::openFileDialog(const std::string& title) { return pwMacOpenFileDialog(title.c_str()); }

#else   // Linux and others: zenity or kdialog, if installed
#include "platform.h"
#include <cstdio>
static std::string runPicker(const char* cmd) {
    FILE* p = popen(cmd, "r"); if (!p) return "";
    char buf[4096]; std::string r;
    while (fgets(buf, sizeof buf, p)) r += buf;
    int rc = pclose(p);
    while (!r.empty() && (r.back() == '\n' || r.back() == '\r')) r.pop_back();
    return rc == 0 ? r : "";
}
std::string platform::openFileDialog(const std::string&) {
    std::string r = runPicker("zenity --file-selection --title='Choose Pw.cue' --file-filter='CD image | *.cue *.CUE *.bin *.BIN' 2>/dev/null");
    if (r.empty()) r = runPicker("kdialog --getopenfilename ~ 'CD image (*.cue *.CUE *.bin *.BIN)' 2>/dev/null");
    return r;
}
#endif
