// The game's file paths on the Vita.
//
// The engine and the game name files the Win32 way: backslashes, relative to
// the game's folder (the current directory), sometimes with a drive letter.
// Every path that reaches the Vita's file system goes through one function,
// nolf_path: backslashes become slashes, a relative path is taken from the
// current directory (the game's data folder at start), a drive letter
// stands for the data folder, "." and ".." are resolved. The Vita's ux0: is
// exFAT, which ignores case as Windows does, so names keep their case.
//
// The C library's path functions (fopen, open, stat, ...) are wrapped at
// the eboot's link (-Wl,--wrap, vita/CMakeLists.txt) to translate first, so
// the engine's portable code needs no change.

#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// The folder of the user's game data.
#define NOLF_DATA_DIR "ux0:data/nolf"

// Translate a game path into out (size bytes). Returns out, or NULL (errno
// ENAMETOOLONG) if the result does not fit.
char* nolf_path(const char* path, char* out, size_t size);

// The current directory, as a Vita path (no trailing slash).
const char* nolf_cwd(void);
int nolf_set_cwd(const char* path);

#ifdef __cplusplus
}
#endif
