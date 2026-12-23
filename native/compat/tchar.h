#pragma once
#include <mbstring.h>
typedef char _TCHAR;
#define _T(x) x
#define _tcsinc(p)     ((char *)(p) + 1)
#define _tcsninc(p, n) ((char *)(p) + (n))
#define _tcslen strlen
