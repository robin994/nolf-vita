// Le funzioni di sistema che usa NOLF e non NOLF 2: stringhe a 16 bit,
// registro in memoria su file, Winsock spento, thread del CRT, pad.
#include <windows.h>
#include <winreg.h>
#include <winsock2.h>
#include <ctype.h>
#include <malloc.h>
#include <mutex>
#include <string>
#include <map>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/touch.h>
#include "vita_path.h"
#include "win32_internal.h"

extern "C" {
extern const GUID GUID_NULL = { 0, 0, 0, { 0 } };
extern const GUID IID_IStream = { 0x0000000c, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
extern const GUID IID_IPersistStream = { 0x00000109, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };

// --- Il CRT di MSVC
void* nolf_crt_alloc(unsigned int n)
{
	void* p = malloc(n ? n : 1);
	if (!p) nolf_log("operator new: %u byte non disponibili", n);
	return p;
}
void nolf_crt_free(void* p) { free(p); }
static void Die(const char* what, const char* name)
{
	nolf_log("%s: %s (da %p)", what, name, __builtin_return_address(0));
	*(volatile int*)0 = 0;
	for (;;) {}
}
void _purecall() { Die("chiamata a un virtuale puro", ""); }
void nolf_missing(const char* name) { Die("funzione non ricostruita", name); }
void nolf_missing_slot() { Die("voce di vtable non ricostruita", ""); }

struct ThreadStart { void (*fn)(void*); void* arg; };
static DWORD WINAPI RunThread(LPVOID p)
{
	ThreadStart s = *(ThreadStart*)p; free(p);
	s.fn(s.arg);
	return 0;
}
unsigned long _beginthread(void (*fn)(void*), unsigned stack, void* arg)
{
	ThreadStart* s = (ThreadStart*)malloc(sizeof(*s));
	s->fn = fn; s->arg = arg;
	HANDLE h = CreateThread(NULL, stack, RunThread, s, 0, NULL);
	return h ? (unsigned long)(uintptr_t)h : (unsigned long)-1;
}
void _endthread() {}   // le funzioni ritornano subito dopo

// --- Stringhe a 16 bit (il wchar_t di Windows)
typedef unsigned short W;
int nolf_wcscmp(const W* a, const W* b) { while (*a && *a == *b) ++a, ++b; return (int)*a - (int)*b; }
unsigned nolf_wcslen(const W* s) { unsigned n = 0; while (s[n]) ++n; return n; }
W* nolf_wcscpy(W* d, const W* s) { W* o = d; while ((*d++ = *s++)) {} return o; }
W* nolf_wcscat(W* d, const W* s) { nolf_wcscpy(d + nolf_wcslen(d), s); return d; }
W* nolf_wcsncpy(W* d, const W* s, unsigned n)
{
	unsigned i = 0;
	for (; i < n && s[i]; ++i) d[i] = s[i];
	for (; i < n; ++i) d[i] = 0;
	return d;
}
unsigned nolf_wcstombs(char* d, const W* s, unsigned n)
{
	unsigned i = 0;
	for (; i < n; ++i) { d[i] = s[i] < 256 ? (char)s[i] : '?'; if (!s[i]) return i; }
	return i;
}
unsigned nolf_mbstowcs(W* d, const char* s, unsigned n)
{
	unsigned i = 0;
	for (; i < n; ++i) { d[i] = (unsigned char)s[i]; if (!s[i]) return i; }
	return i;
}
int WINAPI MultiByteToWideChar(UINT, DWORD, LPCSTR s, int len, WCHAR* out, int size)
{
	int n = len < 0 ? (int)strlen(s) + 1 : len;
	if (!size) return n;
	if (n > size) return 0;
	for (int i = 0; i < n; ++i) ((W*)out)[i] = (unsigned char)s[i];
	return n;
}
unsigned char* _mbscpy(unsigned char* d, const unsigned char* s) { return (unsigned char*)strcpy((char*)d, (const char*)s); }
int _mbsnbcmp(const unsigned char* a, const unsigned char* b, size_t n) { return strncmp((const char*)a, (const char*)b, n); }

// --- kernel32
#undef InterlockedIncrement
#undef InterlockedDecrement
LONG WINAPI InterlockedIncrement(LONG volatile* p) { return __sync_add_and_fetch(p, 1); }
LONG WINAPI InterlockedDecrement(LONG volatile* p) { return __sync_sub_and_fetch(p, 1); }
HANDLE WINAPI GetProcessHeap(void) { return (HANDLE)1; }
UINT WINAPI HeapCompact(HANDLE, DWORD) { return 0; }
BOOL WINAPI IsBadReadPtr(const void* p, UINT) { return (uintptr_t)p < 0x10000; }
DWORD WINAPI ResumeThread(HANDLE) { return 1; }   // CreateThread la fa gia' partire
BOOL WINAPI SetThreadPriority(HANDLE, int) { return TRUE; }
BOOL WINAPI GetVersionExA(LPVOID v)
{
	DWORD* d = (DWORD*)v; d[1] = 5; d[2] = 1; d[3] = 2600; d[4] = 2; ((char*)&d[5])[0] = 0;
	return TRUE;
}
DWORD WINAPI GetEnvironmentVariableA(LPCSTR name, LPSTR out, DWORD size)
{
	const char* v = getenv(name);
	if (!v) { if (size) out[0] = 0; return 0; }
	DWORD n = strlen(v);
	if (n >= size) return n + 1;
	strcpy(out, v); return n;
}
BOOL WINAPI SetEnvironmentVariableA(LPCSTR name, LPCSTR v) { return (v ? setenv(name, v, 1) : unsetenv(name)) == 0; }
DWORD WINAPI GetFullPathNameA(LPCSTR path, DWORD size, LPSTR out, LPSTR* file)
{
	char tmp[MAX_PATH];
	if (path[0] && path[1] == ':') snprintf(tmp, sizeof(tmp), "%s", path);
	else if (path[0] == '\\' || path[0] == '/') snprintf(tmp, sizeof(tmp), "C:%s", path);
	else snprintf(tmp, sizeof(tmp), "C:\\%s", path);
	DWORD n = strlen(tmp);
	if (n >= size) return n + 1;
	strcpy(out, tmp);
	if (file) { *file = out; for (char* c = out; *c; ++c) if (*c == '\\' || *c == '/') *file = c + 1; }
	return n;
}
UINT WINAPI timeBeginPeriod(UINT) { return 0; }
HRESULT WINAPI CoCreateInstance(REFGUID, LPUNKNOWN, DWORD, REFGUID, LPVOID* out)
{ if (out) *out = NULL; return (HRESULT)0x80040154; }   // REGDB_E_CLASSNOTREG: niente COM

// --- user32: finestra unica a tutto schermo
BOOL WINAPI SetRect(LPRECT r, int l, int t, int rr, int b) { r->left = l; r->top = t; r->right = rr; r->bottom = b; return TRUE; }
BOOL WINAPI AdjustWindowRect(LPRECT, DWORD, BOOL) { return TRUE; }
HWND WINAPI FindWindowA(LPCSTR, LPCSTR) { return NULL; }
DWORD WINAPI GetClassLongA(HWND, int) { return 0; }
BOOL WINAPI InvalidateRect(HWND, const RECT*, BOOL) { return TRUE; }
BOOL WINAPI UpdateWindow(HWND) { return TRUE; }
int WINAPI MapWindowPoints(HWND, HWND, LPPOINT, UINT) { return 0; }
BOOL WINAPI SetWindowPos(HWND, HWND, int, int, int, int, UINT) { return TRUE; }
BOOL WINAPI SetWindowTextA(HWND, LPCSTR) { return TRUE; }
BOOL WINAPI SystemParametersInfoA(UINT, UINT, LPVOID, UINT) { return FALSE; }
HKL WINAPI GetKeyboardLayout(DWORD) { return (HKL)0x04090409; }
UINT WINAPI MapVirtualKeyExA(UINT code, UINT type, HKL)
{
	static const char rows[] = "\0\0331234567890-=\b\tQWERTYUIOP[]\r\0ASDFGHJKL;'`\0\\ZXCVBNM,./";
	static const struct { char c; UINT vk; } oem[] = { {'-',0xBD},{'=',0xBB},{'[',0xDB},{']',0xDD},{';',0xBA},{'\'',0xDE},{'`',0xC0},{'\\',0xDC},{',',0xBC},{'.',0xBE},{'/',0xBF} };
	const int n = sizeof(rows) - 1;
	auto vk = [&](char c) -> UINT { for (auto& o : oem) if (o.c == c) return o.vk; return (unsigned char)c; };
	if (type == 0) { for (int i = 1; i < n; ++i) if (rows[i] && vk(rows[i]) == code) return i; return code == ' ' ? 57 : 0; }
	if (type == 1) return code == 57 ? ' ' : code < (UINT)n && rows[code] ? vk(rows[code]) : 0;
	if (type == 2) { for (auto& o : oem) if (o.vk == code) return (unsigned char)o.c; return code; }
	return 0;
}
UINT WINAPI MapVirtualKeyA(UINT code, UINT type) { return MapVirtualKeyExA(code, type, 0); }

// --- Winsock: la rete non c'e', il driver TCP del motore si disattiva da se'
int WSAStartup(WORD, LPWSADATA) { return WSASYSNOTREADY; }
int WSACleanup(void) { return SOCKET_ERROR; }
int WSAGetLastError(void) { return WSANOTINITIALISED; }
int closesocket(SOCKET) { return SOCKET_ERROR; }
int ioctlsocket(SOCKET, long, unsigned long*) { return SOCKET_ERROR; }
int nolf_send(SOCKET, const char*, int, int) { return SOCKET_ERROR; }
int nolf_recv(SOCKET, char*, int, int) { return SOCKET_ERROR; }
int nolf_connect(SOCKET, const struct sockaddr*, int) { return SOCKET_ERROR; }
SOCKET nolf_socket(int, int, int) { return INVALID_SOCKET; }
int nolf_bind(SOCKET, const struct sockaddr*, int) { return SOCKET_ERROR; }
int nolf_getsockname(SOCKET, struct sockaddr*, int*) { return SOCKET_ERROR; }
int nolf_setsockopt(SOCKET, int, int, const char*, int) { return SOCKET_ERROR; }
int nolf_sendto(SOCKET, const char*, int, int, const struct sockaddr*, int) { return SOCKET_ERROR; }
int nolf_recvfrom(SOCKET, char*, int, int, struct sockaddr*, int*) { return SOCKET_ERROR; }
struct hostent* nolf_gethostbyname(const char*) { return NULL; }
int nolf_gethostname(char* n, int len) { snprintf(n, len, "vita"); return 0; }
unsigned long nolf_inet_addr(const char*) { return INADDR_NONE; }
char* nolf_inet_ntoa(struct in_addr) { static char s[] = "0.0.0.0"; return s; }

#ifndef ERROR_DEVICE_NOT_CONNECTED
#define ERROR_DEVICE_NOT_CONNECTED 1167
#endif
// --- Il pad: XInputGetState sui comandi della Vita
struct XPad { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
static SHORT Axis(unsigned char v, bool flip)
{
	int n = ((int)v - 128) * 256; if (flip) n = -n - 1;
	return (SHORT)(n > 32767 ? 32767 : n < -32768 ? -32768 : n);
}
// Copione per le prove: pad.txt, righe "da_ms a_ms pulsanti_hex lx ly rx ry" (stick 0..255).
// L'orologio parte quando il gioco legge i comandi e sta fermo mentre carica o scrive uno scatto,
// cosi' nessuna pressione si perde. Il bit 80000000 chiede uno scatto (render/vitagl_device.cpp).
volatile unsigned nolf_shot_now;
static void Script(SceCtrlData& c)
{
	struct Row { unsigned from, to, buttons, a[4]; };
	static std::vector<Row> rows; static bool read;
	if (!read) {
		read = true;
		if (FILE* f = fopen("ux0:data/nolf/pad.txt", "r")) {
			Row r; while (fscanf(f, "%u %u %x %u %u %u %u", &r.from, &r.to, &r.buttons, &r.a[0], &r.a[1], &r.a[2], &r.a[3]) == 7) rows.push_back(r);
			fclose(f);
		}
	}
	if (rows.empty()) return;
	static SceUInt64 last; static unsigned us; SceUInt64 now = sceKernelGetProcessTimeWide();
	if (last) us += now - last > 100000 ? 100000 : (unsigned)(now - last);
	last = now; unsigned t = us / 1000;
	// live.txt: altre righe, con i tempi contati da adesso; si legge una volta e si toglie
	static unsigned live; if (t >= live) { live = t + 200;
		if (FILE* f = fopen("ux0:data/nolf/live.txt", "r")) {
			Row r; while (fscanf(f, "%u %u %x %u %u %u %u", &r.from, &r.to, &r.buttons, &r.a[0], &r.a[1], &r.a[2], &r.a[3]) == 7) { r.from += t; r.to += t; rows.push_back(r); }
			fclose(f); remove("ux0:data/nolf/live.txt");
		} }
	for (auto& r : rows) if (t >= r.from && t < r.to) {
		if (r.buttons & 0x80000000) { r.to = 0; nolf_shot_now = 1; continue; } c.buttons |= r.buttons; c.lx = r.a[0]; c.ly = r.a[1]; c.rx = r.a[2]; c.ry = r.a[3]; }
}
DWORD WINAPI nolf_XInputGetState(DWORD user, XPad* out)
{
	static const struct { unsigned vita; WORD pad; } map[] = {
		{ SCE_CTRL_UP, 0x0001 }, { SCE_CTRL_DOWN, 0x0002 }, { SCE_CTRL_LEFT, 0x0004 }, { SCE_CTRL_RIGHT, 0x0008 },
		{ SCE_CTRL_START, 0x0010 }, { SCE_CTRL_SELECT, 0x0020 }, { SCE_CTRL_L3, 0x0040 }, { SCE_CTRL_R3, 0x0080 },
		{ SCE_CTRL_L1, 0x0100 }, { SCE_CTRL_R1, 0x0200 }, { SCE_CTRL_CROSS, 0x1000 }, { SCE_CTRL_CIRCLE, 0x2000 },
		{ SCE_CTRL_SQUARE, 0x4000 }, { SCE_CTRL_TRIANGLE, 0x8000 } };
	static bool init; static DWORD packet;
	if (user) return ERROR_DEVICE_NOT_CONNECTED;
	if (!init) { sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE); sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START); init = true; }
	memset(out, 0, sizeof(*out)); out->packet = ++packet;
	SceCtrlData c; memset(&c, 0, sizeof(c));
	if (sceCtrlPeekBufferPositive(0, &c, 1) < 0) return ERROR_DEVICE_NOT_CONNECTED;
	Script(c);
	for (auto& m : map) if (c.buttons & m.vita) out->buttons |= m.pad;
	if (c.buttons & SCE_CTRL_LTRIGGER) out->lt = 255;
	if (c.buttons & SCE_CTRL_RTRIGGER) out->rt = 255;
	SceTouchData t; memset(&t, 0, sizeof(t));
	if (sceTouchPeek(SCE_TOUCH_PORT_BACK, &t, 1) >= 0)
		for (unsigned i = 0; i < t.reportNum && i < SCE_TOUCH_MAX_REPORT; ++i) out->buttons |= t.report[i].x < 960 ? 0x0100 : 0x0200;
	out->lx = Axis(c.lx, false); out->ly = Axis(c.ly, true); out->rx = Axis(c.rx, false); out->ry = Axis(c.ry, true);
	return ERROR_SUCCESS;
}
}

// --- Il registro: un file di testo nella cartella dei dati
// Una riga per valore: chiave \t nome \t tipo \t esadecimale
namespace {
struct Value { DWORD type; std::vector<BYTE> data; };
struct Key { std::string path; };
std::map<std::string, std::map<std::string, Value>> g_Reg;
std::mutex g_RegLock;
bool g_RegLoaded;
const char kRegFile[] = "registry.txt";
std::string Low(std::string s) { for (char& c : s) c = tolower((unsigned char)c); return s; }
std::string PathOf(HKEY k, LPCSTR sub)
{
	uintptr_t v = (uintptr_t)k; std::string s;
	if (v >= 0x80000000u && v <= 0x80000006u) { char b[8]; snprintf(b, sizeof(b), "hk%u", (unsigned)(v - 0x80000000u)); s = b; }
	else if (k) s = ((Key*)k)->path;
	if (sub && *sub) s += "\\" + Low(sub);
	while (!s.empty() && s.back() == '\\') s.pop_back();
	return s;
}
void Load()
{
	if (g_RegLoaded) return;
	g_RegLoaded = true;
	FILE* f = fopen(kRegFile, "r"); if (!f) return;
	static char line[8192];
	while (fgets(line, sizeof(line), f))
	{
		line[strcspn(line, "\r\n")] = 0;
		char* n = strchr(line, '\t'); if (!n) { g_Reg[line]; continue; } *n++ = 0;
		char* t = strchr(n, '\t'); if (!t) continue; *t++ = 0;
		char* h = strchr(t, '\t'); if (!h) continue; *h++ = 0;
		Value v; v.type = strtoul(t, 0, 10);
		for (; h[0] && h[1]; h += 2) { char b[3] = { h[0], h[1], 0 }; v.data.push_back(strtoul(b, 0, 16)); }
		g_Reg[line][n] = v;
	}
	fclose(f);
}
void Save()
{
	FILE* f = fopen(kRegFile, "w"); if (!f) return;
	for (auto& k : g_Reg)
	{
		if (k.second.empty()) fprintf(f, "%s\n", k.first.c_str());
		for (auto& v : k.second)
		{
			fprintf(f, "%s\t%s\t%u\t", k.first.c_str(), v.first.c_str(), (unsigned)v.second.type);
			for (BYTE b : v.second.data) fprintf(f, "%02x", b);
			fputc('\n', f);
		}
	}
	fclose(f);
}
}
extern "C" {
LONG WINAPI RegOpenKeyExA(HKEY k, LPCSTR sub, DWORD, REGSAM, PHKEY out)
{
	std::lock_guard<std::mutex> l(g_RegLock); Load();
	std::string p = PathOf(k, sub);
	auto i = g_Reg.lower_bound(p);
	if (i == g_Reg.end() || i->first.compare(0, p.size(), p)) { *out = NULL; return ERROR_FILE_NOT_FOUND; }
	*out = (HKEY)new Key{ p }; return ERROR_SUCCESS;
}
LONG WINAPI RegCreateKeyExA(HKEY k, LPCSTR sub, DWORD, LPSTR, DWORD, REGSAM, struct _SECURITY_ATTRIBUTES*, PHKEY out, LPDWORD disp)
{
	std::lock_guard<std::mutex> l(g_RegLock); Load();
	std::string p = PathOf(k, sub); bool isNew = !g_Reg.count(p); g_Reg[p];
	if (disp) *disp = isNew ? 1 : 2;
	*out = (HKEY)new Key{ p }; return ERROR_SUCCESS;
}
LONG WINAPI RegQueryValueExA(HKEY k, LPCSTR name, LPDWORD, LPDWORD type, LPBYTE data, LPDWORD len)
{
	std::lock_guard<std::mutex> l(g_RegLock); Load();
	auto i = g_Reg.find(PathOf(k, 0)); if (i == g_Reg.end()) return ERROR_FILE_NOT_FOUND;
	auto v = i->second.find(Low(name ? name : "")); if (v == i->second.end()) return ERROR_FILE_NOT_FOUND;
	DWORD n = v->second.data.size(); if (type) *type = v->second.type;
	if (data) { if (!len || *len < n) { if (len) *len = n; return 234; } memcpy(data, v->second.data.data(), n); }
	if (len) *len = n;
	return ERROR_SUCCESS;
}
LONG WINAPI RegSetValueExA(HKEY k, LPCSTR name, DWORD, DWORD type, const BYTE* data, DWORD len)
{
	std::lock_guard<std::mutex> l(g_RegLock); Load();
	Value v; v.type = type; v.data.assign(data, data + len);
	g_Reg[PathOf(k, 0)][Low(name ? name : "")] = v; Save(); return ERROR_SUCCESS;
}
LONG WINAPI RegDeleteKeyA(HKEY k, LPCSTR sub) { std::lock_guard<std::mutex> l(g_RegLock); Load(); bool r = g_Reg.erase(PathOf(k, sub)); Save(); return r ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND; }
LONG WINAPI RegDeleteValueA(HKEY k, LPCSTR name) { std::lock_guard<std::mutex> l(g_RegLock); Load(); bool r = g_Reg[PathOf(k, 0)].erase(Low(name ? name : "")); Save(); return r ? ERROR_SUCCESS : ERROR_FILE_NOT_FOUND; }
LONG WINAPI RegCloseKey(HKEY k) { uintptr_t v = (uintptr_t)k; if (k && !(v >= 0x80000000u && v <= 0x80000006u)) delete (Key*)k; return ERROR_SUCCESS; }
}
