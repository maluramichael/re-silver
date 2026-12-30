#pragma once
// Windows: windows.h. Elsewhere anvil's counterparts with the same names (DWORD, RECT, HWND, VK_*).
#include <re/os.h>

#ifdef _WIN32
// re/os.h removes these two empty macros, but SDK headers included later still write FAR, which is far (objbase.h).
#define near
#define far
#endif
