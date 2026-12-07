cmake_minimum_required(VERSION 3.20)
project(PacificWarriors VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# --------------------------------------------------------------------- SDL2
# Default: download and build SDL2 statically so the result is a single self-contained executable / .app.
option(PW_FETCH_SDL "Download and build SDL2 (static)" ON)
option(PW_SANDBOX_SHIM "Developer: build against shim/SDL.h and a prebuilt libSDL2 (no SDL dev headers)" OFF)
set(PW_SDL_LIBRARY "" CACHE FILEPATH "libSDL2 to link when PW_SANDBOX_SHIM=ON")

file(GLOB PW_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

if(WIN32)
  if(MSVC)
    set(PW_MANIFEST res/pacificwarriors.manifest)
  endif()
  add_executable(PacificWarriors WIN32 ${PW_SOURCES} res/pacificwarriors.rc ${PW_MANIFEST})
  target_link_libraries(PacificWarriors PRIVATE comdlg32)
elseif(APPLE)
  # The macOS file picker is Objective-C++. Compile it with the C++ compiler in ObjC++ mode rather than
  # enable_language(OBJCXX), which leaks the C++17 flag onto SDL's Objective-C (.m) files and breaks them.
  set_source_files_properties(src/filedialog_mac.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xobjective-c++")
  add_executable(PacificWarriors MACOSX_BUNDLE ${PW_SOURCES} src/filedialog_mac.mm)
  target_link_libraries(PacificWarriors PRIVATE "-framework AppKit")
  set_target_properties(PacificWarriors PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Pacific Warriors"
    MACOSX_BUNDLE_GUI_IDENTIFIER "dk.interactivevision.pacificwarriors.port"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/res/Info.plist.in)
else()
  add_executable(PacificWarriors ${PW_SOURCES})
endif()
target_include_directories(PacificWarriors PRIVATE src)

if(PW_SANDBOX_SHIM)
  target_include_directories(PacificWarriors PRIVATE shim)
  target_link_libraries(PacificWarriors PRIVATE ${PW_SDL_LIBRARY} ${CMAKE_DL_LIBS} pthread)
else()
  find_package(SDL2 CONFIG QUIET)
  if(NOT SDL2_FOUND AND PW_FETCH_SDL)
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL2
      GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
      GIT_TAG release-2.30.9
      GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(SDL2)
  endif()
  if(TARGET SDL2::SDL2main)
    target_link_libraries(PacificWarriors PRIVATE SDL2::SDL2main)
  endif()
  if(TARGET SDL2::SDL2-static)
    target_link_libraries(PacificWarriors PRIVATE SDL2::SDL2-static)
  else()
    target_link_libraries(PacificWarriors PRIVATE SDL2::SDL2)
  endif()
endif()

if(MSVC)
  target_compile_definitions(PacificWarriors PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
  target_compile_options(PacificWarriors PRIVATE /W3 /utf-8)
  set_property(TARGET PacificWarriors PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
  target_compile_options(PacificWarriors PRIVATE -Wall -Wno-unused-function -Wno-misleading-indentation)
endif()

install(TARGETS PacificWarriors BUNDLE DESTINATION . RUNTIME DESTINATION .)
