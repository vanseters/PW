// Virtual file system: the installed game folder (loose files) plus the Pw.dat archive.
#pragma once
#include "common.h"

namespace vfs {
// gameDir: folder containing Pw.dat, PW.Q, Levels/, Lists/, Configs/, Fonts/, Bitmaps/
bool init(const std::string& gameDir);
const std::string& gameDir();
// Paths use the game's own spelling, e.g. "meshes\\aag1_b.bsp" or "lists/bmplist.txt"; lookup is case-insensitive.
bool read(const std::string& path, std::vector<u8>& out);
bool readText(const std::string& path, std::string& out);
bool exists(const std::string& path);
std::string resolveLoose(const std::string& path); // full OS path of a loose file, or ""
std::string userDir(); // writable folder for configs/saves
}
