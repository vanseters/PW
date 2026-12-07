#include "common.h"
#include "platform.h"
#include <SDL.h>

int viewerMain(const std::string& gameDir, const std::string& levelPath, const std::string& shot, Vec3 camPos, float yaw, float pitch);
int gameMain(int argc, char** argv);

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--view" && i + 5 < argc) {
            Vec3 c; float yaw = 0, pitch = 0;
            sscanf(argv[i + 4], "%f,%f,%f", &c.x, &c.y, &c.z); sscanf(argv[i + 5], "%f,%f", &yaw, &pitch);
            return viewerMain(argv[i + 1], argv[i + 2], argv[i + 3], c, yaw, pitch);
        }
    }
    return gameMain(argc, argv);
}
