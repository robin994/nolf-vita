// What the files of the Win32 layer share among themselves.

#pragma once

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

void nolf_set_last_error(DWORD error);
// The Win32 error closest to errno
void nolf_set_last_error_errno(void);

// A loaded module's file name as it was given to LoadLibrary, or NULL if
// the handle is not a module
const char* nolf_module_file_name(HMODULE module);

// Message id's text in a module's message table (RT_MESSAGETABLE), in
// cp1252; false if it has none
bool nolf_find_message(HMODULE module, DWORD id, char* out, size_t size);

// File handles (CreateFile), closed by CloseHandle
bool nolf_is_file_handle(HANDLE h);
BOOL nolf_close_file_handle(HANDLE h);

// Log a line to the platform's log (stderr and ux0:data/nolf/log.txt)
void nolf_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

#ifdef __cplusplus
}
#endif
