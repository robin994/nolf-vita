#pragma once
#include <stdint.h>
#include <psp2/kernel/threadmgr.h>
#define __thiscall
#define __stdcall
using DWORD = uint32_t;
using ULONG = uint32_t;
using LONG = int32_t;
using HRESULT = int32_t;
struct RECT { LONG left, top, right, bottom; };
struct __attribute__((packed)) BITMAPFILEHEADER {
    uint16_t bfType;
    DWORD bfSize, reserved, bfOffBits;
};
struct BITMAPINFOHEADER {
    DWORD biSize, biWidth, biHeight;
    uint16_t biPlanes, biBitCount;
    DWORD biCompression, biSizeImage, rest[4];
};
constexpr int BI_RGB = 0;
using CRITICAL_SECTION = SceUID;
inline SceUID GetCurrentThreadId() { return sceKernelGetThreadId(); }
inline void InitializeCriticalSection(SceUID *id) {
    *id = sceKernelCreateMutex("renderer", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, nullptr);
    if (*id < 0) __builtin_trap();
}
inline void EnterCriticalSection(SceUID *id) { sceKernelLockMutex(*id, 1, nullptr); }
inline void LeaveCriticalSection(SceUID *id) { sceKernelUnlockMutex(*id, 1); }
