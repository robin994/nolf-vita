// kernel32's module loader and resources (windows.h says what it does).
//
// A module is either one of the game's DLLs linked into the eboot (its
// exports are the nolf_<module>_<name> symbols that tools/link_module.py
// leaves global), or a PE file of the user's game data read for its
// resources only (the string tables and other resources of CRes.dll and
// SRes.dll, and of the PC executable for the main module). No code from a
// PE file is ever run.

#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <mutex>
#include <string>
#include <unordered_map>
#include <windows.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "vita_path.h"
#include "win32_internal.h"

// --- The game's DLLs in the eboot

extern "C" {
void nolf_cshell_GetClientShellFunctions();
void nolf_cshell_GetClientShellVersion();
void nolf_cshell_SetInstanceHandle();
void nolf_object_ObjectDLLSetup();
void nolf_object_GetServerShellFunctions();
void nolf_object_GetServerShellVersion();
void nolf_object_SetInstanceHandle();
void RenderDLLSetup();
void GetSupportedModes();
void FreeModeList();
void nolf_XInputGetState();
}

struct BuiltinExport
{
	const char* name;
	void (*fn)();
};

static const BuiltinExport s_CShellExports[] = {
	{ "GetClientShellFunctions", nolf_cshell_GetClientShellFunctions },
	{ "GetClientShellVersion", nolf_cshell_GetClientShellVersion },
	{ "SetInstanceHandle", nolf_cshell_SetInstanceHandle },
	{ NULL, NULL },
};

static const BuiltinExport s_ObjectExports[] = {
	{ "ObjectDLLSetup", nolf_object_ObjectDLLSetup },
	{ "GetServerShellFunctions", nolf_object_GetServerShellFunctions },
	{ "GetServerShellVersion", nolf_object_GetServerShellVersion },
	{ "SetInstanceHandle", nolf_object_SetInstanceHandle },
	{ NULL, NULL },
};

static const BuiltinExport s_RenderExports[] = {
	{ "RenderDLLSetup", RenderDLLSetup },
	{ "GetSupportedModes", GetSupportedModes },
	{ "FreeModeList", FreeModeList },
	{ NULL, NULL },
};

// I comandi della Vita, come un pad XInput: il gioco lo sa gia' usare
static const BuiltinExport s_PadExports[] = {
	{ "XInputGetState", nolf_XInputGetState },
	{ NULL, NULL },
};

struct Builtin
{
	const char* fileName; // as the PC game names the file
	const BuiltinExport* exports;
};

static const Builtin s_Builtins[] = {
	{ "cshell.dll", s_CShellExports },
	{ "object.lto", s_ObjectExports },
	{ "d3d.ren", s_RenderExports },
	{ "d3d9.ren", s_RenderExports },
	{ "xinput1_4.dll", s_PadExports },
};

// --- Loaded modules

#define MODULE_MAGIC 0x4D4F444C // "MODL"

struct Section
{
	uint32_t rva, vsize, rawOffset, rawSize;
};

struct Module
{
	uint32_t magic;
	char path[MAX_PATH];  // as given to LoadLibrary
	int refs;
	const Builtin* builtin;
	// PE image for resources (NULL: none)
	uint8_t* file;
	size_t fileSize;
	Section* sections;
	int numSections;
	uint32_t rsrcRva;
	Module* next;
};

static Module* g_Modules;
static Module g_MainModule; // the eboot, standing for the PC executable
static bool g_MainLoaded;

static const char* BaseName(const char* path)
{
	const char* b = path;
	for (const char* p = path; *p; ++p)
		if (*p == '\\' || *p == '/' || *p == ':')
			b = p + 1;
	return b;
}

static Module* AsModule(HMODULE h)
{
	Module* m = (Module*)h;
	if (!m)
		return NULL;
	if (m == &g_MainModule)
		return m;
	for (Module* p = g_Modules; p; p = p->next)
		if (p == m)
			return m;
	return NULL;
}

static uint16_t Rd16(const uint8_t* p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t Rd32(const uint8_t* p)
{
	return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24));
}

// The file offset of an RVA, or 0 if no section holds it
static uint32_t RvaToOffset(const Module* m, uint32_t rva, uint32_t len)
{
	for (int i = 0; i < m->numSections; ++i)
	{
		const Section& s = m->sections[i];
		uint32_t span = s.vsize > s.rawSize ? s.vsize : s.rawSize;
		if (rva >= s.rva && rva + len <= s.rva + span)
		{
			uint32_t off = s.rawOffset + (rva - s.rva);
			if (off + len > m->fileSize || rva + len > s.rva + s.rawSize)
				return 0;
			return off;
		}
	}
	return 0;
}

// Read a PE file and find its resource section
static bool LoadPE(Module* m, const char* path)
{
	FILE* f = fopen(path, "rb");
	if (!f)
		return false;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size < 0x200)
	{
		fclose(f);
		return false;
	}
	uint8_t* data = (uint8_t*)malloc((size_t)size);
	if (!data || fread(data, 1, (size_t)size, f) != (size_t)size)
	{
		free(data);
		fclose(f);
		return false;
	}
	fclose(f);

	bool ok = false;
	do
	{
		if (data[0] != 'M' || data[1] != 'Z')
			break;
		uint32_t pe = Rd32(data + 0x3C);
		if (pe + 24 > (uint32_t)size || memcmp(data + pe, "PE\0\0", 4) != 0)
			break;
		const uint8_t* fh = data + pe + 4;
		int numSections = Rd16(fh + 2);
		uint32_t optSize = Rd16(fh + 16);
		const uint8_t* opt = fh + 20;
		if ((size_t)(opt - data) + optSize > (size_t)size || Rd16(opt) != 0x10B)
			break; // only PE32, as the game's files are
		uint32_t numDirs = Rd32(opt + 92);
		uint32_t rsrcRva = numDirs > 2 ? Rd32(opt + 96 + 2 * 8) : 0;
		const uint8_t* sec = opt + optSize;
		if ((size_t)(sec - data) + (size_t)numSections * 40 > (size_t)size)
			break;
		m->sections = (Section*)calloc((size_t)numSections, sizeof(Section));
		for (int i = 0; i < numSections; ++i)
		{
			const uint8_t* s = sec + i * 40;
			m->sections[i].vsize = Rd32(s + 8);
			m->sections[i].rva = Rd32(s + 12);
			m->sections[i].rawSize = Rd32(s + 16);
			m->sections[i].rawOffset = Rd32(s + 20);
		}
		m->numSections = numSections;
		m->file = data;
		m->fileSize = (size_t)size;
		m->rsrcRva = rsrcRva;
		ok = true;
	} while (0);

	if (!ok)
		free(data);
	return ok;
}

// The name a PE DLL gives itself in its export directory ("" if none)
static void PEExportName(const Module* m, char* out, size_t size)
{
	out[0] = 0;
	const uint8_t* opt = m->file + Rd32(m->file + 0x3C) + 24; // LoadPE checked it
	uint32_t dir = Rd32(opt + 96) ? RvaToOffset(m, Rd32(opt + 96), 40) : 0;
	uint32_t name = dir ? RvaToOffset(m, Rd32(m->file + dir + 12), 1) : 0;
	if (!name)
		return;
	size_t n = 0;
	while (n + 1 < size && name + n < m->fileSize && m->file[name + n])
	{
		out[n] = (char)m->file[name + n];
		++n;
	}
	out[n] = 0;
}

static const Builtin* FindBuiltin(const char* fileName)
{
	for (const Builtin& b : s_Builtins)
		if (!strcasecmp(fileName, b.fileName))
			return &b;
	return NULL;
}

static void FreePE(Module* m)
{
	free(m->file);
	free(m->sections);
	m->file = NULL;
	m->sections = NULL;
	m->numSections = 0;
	m->rsrcRva = 0;
}

static void EnsureMain()
{
	if (g_MainLoaded)
		return;
	g_MainLoaded = true;
	g_MainModule.magic = MODULE_MAGIC;
	g_MainModule.refs = 1;
	// The PC executable's resources, when the user's data has it
	static const char* const names[] = { "NOLF.exe", "Lithtech.exe" };
	for (const char* n : names)
	{
		if (LoadPE(&g_MainModule, n))
		{
			strncpy(g_MainModule.path, n, sizeof(g_MainModule.path) - 1);
			break;
		}
	}
}

extern "C" {

const char* nolf_module_file_name(HMODULE h)
{
	Module* m = AsModule(h);
	if (!m)
		return NULL;
	if (m->builtin)
		return m->builtin->fileName;
	return m->path[0] ? m->path : NULL;
}

HMODULE WINAPI LoadLibraryA(LPCSTR name)
{
	if (!name || !name[0])
	{
		nolf_set_last_error(ERROR_INVALID_PARAMETER);
		return NULL;
	}
	const char* base = BaseName(name);

	// Already loaded: the same name (as Windows matches loaded modules)
	for (Module* p = g_Modules; p; p = p->next)
	{
		if (!strcasecmp(BaseName(p->path), base))
		{
			++p->refs;
			return (HMODULE)p;
		}
	}

	const Builtin* builtin = FindBuiltin(base);

	Module* m = (Module*)calloc(1, sizeof(Module));
	if (!m)
	{
		nolf_set_last_error(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	m->magic = MODULE_MAGIC;
	strncpy(m->path, name, sizeof(m->path) - 1);
	m->refs = 1;
	m->builtin = builtin;
	if (!builtin && !LoadPE(m, name))
	{
		free(m);
		nolf_log("LoadLibrary: %s not found (no such module on the Vita)", name);
		nolf_set_last_error(ERROR_MOD_NOT_FOUND);
		return NULL;
	}
	if (!builtin)
	{
		// The engine and the game copy a DLL out of the archives to a
		// temporary file (csh1A.tmp) and load that: the DLL's own name for
		// itself tells which of the eboot's modules it stands for. Its
		// resources are not used (those are in CRes.dll and SRes.dll).
		char own[64];
		PEExportName(m, own, sizeof(own));
		m->builtin = FindBuiltin(own);
		if (m->builtin)
			FreePE(m);
	}
	nolf_log("LoadLibrary: %s (%s)", name, m->builtin ? m->builtin->fileName : "resources");
	m->next = g_Modules;
	g_Modules = m;
	return (HMODULE)m;
}

HMODULE WINAPI GetModuleHandleA(LPCSTR name)
{
	if (!name)
	{
		EnsureMain();
		return (HMODULE)&g_MainModule;
	}
	const char* base = BaseName(name);
	for (Module* p = g_Modules; p; p = p->next)
		if (!strcasecmp(BaseName(p->path), base))
			return (HMODULE)p;
	nolf_set_last_error(ERROR_MOD_NOT_FOUND);
	return NULL;
}

FARPROC WINAPI GetProcAddress(HMODULE h, LPCSTR name)
{
	Module* m = AsModule(h);
	if (m && m->builtin && (uintptr_t)name >= 0x10000)
	{
		for (const BuiltinExport* e = m->builtin->exports; e->name; ++e)
			if (!strcmp(e->name, name))
				return (FARPROC)e->fn;
	}
	nolf_set_last_error(ERROR_PROC_NOT_FOUND);
	return NULL;
}

BOOL WINAPI FreeLibrary(HMODULE h)
{
	Module* m = AsModule(h);
	if (!m || m == &g_MainModule)
	{
		nolf_set_last_error(ERROR_INVALID_HANDLE);
		return FALSE;
	}
	if (--m->refs > 0)
		return TRUE;
	for (Module** pp = &g_Modules; *pp; pp = &(*pp)->next)
	{
		if (*pp == m)
		{
			*pp = m->next;
			break;
		}
	}
	FreePE(m);
	m->magic = 0;
	free(m);
	return TRUE;
}

} // extern "C"

// --- Resources

// The resource directory entry at dirOffset (from the start of the resource
// section) that matches id (a number below 0x10000) or name, or NULL
static const uint8_t* FindEntry(const Module* m, uint32_t dirOffset, LPCSTR id)
{
	uint32_t base = RvaToOffset(m, m->rsrcRva, 16);
	if (!base)
		return NULL;
	uint32_t dir = RvaToOffset(m, m->rsrcRva + dirOffset, 16);
	if (!dir)
		return NULL;
	const uint8_t* d = m->file + dir;
	int named = Rd16(d + 12), ids = Rd16(d + 14);
	const uint8_t* e = d + 16;
	if (RvaToOffset(m, m->rsrcRva + dirOffset + 16, (uint32_t)(named + ids) * 8) == 0 && named + ids)
		return NULL;

	uintptr_t num = (uintptr_t)id;
	char want[256] = { 0 };
	if (num >= 0x10000)
	{
		// "#123" names the number 123
		if (id[0] == '#')
			num = strtoul(id + 1, NULL, 10);
		else
		{
			strncpy(want, id, sizeof(want) - 1);
			num = 0x10000;
		}
	}

	for (int i = 0; i < named + ids; ++i, e += 8)
	{
		uint32_t nameField = Rd32(e);
		if (num < 0x10000)
		{
			if (!(nameField & 0x80000000u) && (nameField & 0xFFFF) == num)
				return e;
		}
		else if (nameField & 0x80000000u)
		{
			// A counted UTF-16 name, compared without case
			uint32_t off = RvaToOffset(m, m->rsrcRva + (nameField & 0x7FFFFFFF), 2);
			if (!off)
				continue;
			int len = Rd16(m->file + off);
			if (RvaToOffset(m, m->rsrcRva + (nameField & 0x7FFFFFFF), 2 + (uint32_t)len * 2) == 0)
				continue;
			if ((size_t)len != strlen(want))
				continue;
			bool same = true;
			for (int c = 0; c < len && same; ++c)
			{
				uint16_t ch = Rd16(m->file + off + 2 + c * 2);
				same = ch < 0x80 && toupper(ch) == toupper((unsigned char)want[c]);
			}
			if (same)
				return e;
		}
	}
	return NULL;
}

// The data entry of a resource, in the language the module has first
// (a game file has one: its language)
static const uint8_t* FindData(const Module* m, LPCSTR name, LPCSTR type)
{
	if (!m || !m->file || !m->rsrcRva)
		return NULL;
	const uint8_t* t = FindEntry(m, 0, type);
	if (!t || !(Rd32(t + 4) & 0x80000000u))
		return NULL;
	const uint8_t* n = FindEntry(m, Rd32(t + 4) & 0x7FFFFFFF, name);
	if (!n || !(Rd32(n + 4) & 0x80000000u))
		return NULL;
	uint32_t langDir = RvaToOffset(m, m->rsrcRva + (Rd32(n + 4) & 0x7FFFFFFF), 16);
	if (!langDir)
		return NULL;
	const uint8_t* d = m->file + langDir;
	if (Rd16(d + 12) + Rd16(d + 14) == 0)
		return NULL;
	uint32_t first = RvaToOffset(m, m->rsrcRva + (Rd32(n + 4) & 0x7FFFFFFF) + 16, 8);
	if (!first)
		return NULL;
	uint32_t leaf = Rd32(m->file + first + 4);
	if (leaf & 0x80000000u)
		return NULL;
	uint32_t entry = RvaToOffset(m, m->rsrcRva + leaf, 16);
	return entry ? m->file + entry : NULL;
}

static Module* ResourceModule(HMODULE h)
{
	if (!h)
	{
		EnsureMain();
		return &g_MainModule;
	}
	return AsModule(h);
}

// The texts are kept one byte a character, in the code page of the language
#include "codepages.h"
static int s_nCodePage = 1252;

static char ToCodePage(uint16_t c)
{
	if (c < 0x80)
		return (char)c;
	for (unsigned i = 0x80; i < 0x100; ++i)
		if (nolf_codepage_char(s_nCodePage, i) == c)
			return (char)i;
	switch (c)	// near enough for the pages that lack them
	{
	case 0xE0: case 0xE1: case 0xE2: case 0xE4: case 0xE5: return 'a';
	case 0xE8: case 0xE9: case 0xEA: case 0xEB: return 'e';
	case 0xF1: return 'n';
	case 0xE7: return 'c';
	case 0xF6: return 'o';
	case 0xFC: return 'u';
	}
	return '?';
}

extern "C" unsigned nolf_codepage_to_unicode(unsigned c)
{
	return nolf_codepage_char(s_nCodePage, c);
}

// --- The game's language
// The texts of a language other than the data's own: lang/<code>.dll in the
// data folder (the CRes.dll of a localized edition of the game) first, then
// <code>.txt from there or from the package (UTF-8, one text a line: the
// number, a tab, the text with \n and \\); what neither has stays as it is.
static char s_szLanguage[8];	// empty: not chosen yet
static Module* s_LangModule;
static std::unordered_map<UINT, std::string> s_LangText;
static std::mutex s_LangLock;

static void ReadLanguageFile(const char* path)
{
	FILE* f = fopen(path, "rb");
	if (!f)
		return;
	std::string in, out;
	char buf[4096];
	for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0; )
		in.append(buf, n);
	fclose(f);
	in.push_back('\n');
	for (size_t i = 0; i < in.size(); )
	{
		size_t end = in.find('\n', i), tab = in.find('\t', i);
		if (tab < end && isdigit((unsigned char)in[i]))
		{
			out.clear();
			for (size_t p = tab + 1; p < end; ++p)
			{
				unsigned c = (unsigned char)in[p];
				if (c == '\r')
					continue;
				if (c == '\\' && p + 1 < end)
				{
					c = (unsigned char)in[++p];
					out.push_back(c == 'n' ? '\n' : c == 't' ? '\t' : (char)c);
					continue;
				}
				int more = c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
				if (more)
				{
					c &= more == 2 ? 0x0F : 0x1F;
					while (more-- && p + 1 < end)
						c = c << 6 | ((unsigned char)in[++p] & 0x3F);
				}
				out.push_back(ToCodePage((uint16_t)c));
			}
			s_LangText[(UINT)atoi(in.c_str() + i)] = out;
		}
		i = end + 1;
	}
}

extern "C" const char* nolf_language() { return s_szLanguage; }

extern "C" int nolf_language_available(const char* code)
{
	static const char* const s_aPaths[] = { "app0:lang/%s.txt", "lang/%s.txt", "lang/%s.dll" };
	for (const char* p : s_aPaths)
	{
		char path[64];
		snprintf(path, sizeof(path), p, code);
		if (FILE* f = fopen(path, "rb"))
		{
			fclose(f);
			return 1;
		}
	}
	return 0;
}

extern "C" void nolf_language_set(const char* code)
{
	std::lock_guard<std::mutex> lock(s_LangLock);
	if (!code || !*code || !strcasecmp(code, "auto"))
	{
		SceAppUtilInitParam ip; SceAppUtilBootParam bp;
		memset(&ip, 0, sizeof(ip)); memset(&bp, 0, sizeof(bp));
		sceAppUtilInit(&ip, &bp);	// already up: an error, harmless
		int lang = SCE_SYSTEM_PARAM_LANG_ENGLISH_US;
		sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
		code = lang == SCE_SYSTEM_PARAM_LANG_ITALIAN ? "it" : lang == SCE_SYSTEM_PARAM_LANG_FRENCH ? "fr" :
			lang == SCE_SYSTEM_PARAM_LANG_GERMAN ? "de" : lang == SCE_SYSTEM_PARAM_LANG_SPANISH ? "es" :
			lang == SCE_SYSTEM_PARAM_LANG_POLISH ? "pl" : lang == SCE_SYSTEM_PARAM_LANG_SWEDISH ? "sv" : lang == SCE_SYSTEM_PARAM_LANG_RUSSIAN ? "ru" : "en";
	}
	if (!strcasecmp(code, s_szLanguage))
		return;
	snprintf(s_szLanguage, sizeof(s_szLanguage), "%s", code);
	s_nCodePage = !strcasecmp(code, "pl") ? 1250 : !strcasecmp(code, "ru") ? 1251 : 1252;
	s_LangText.clear();
	if (s_LangModule)
	{
		FreePE(s_LangModule);
		free(s_LangModule);
		s_LangModule = NULL;
	}
	char path[64];
	// The public package has only the port's own texts (port/): with none of
	// the game's in that language they would leave the menus half translated.
	if (nolf_language_available(code))
	{
		snprintf(path, sizeof(path), "app0:port/%s.txt", code);
		ReadLanguageFile(path);
	}
	snprintf(path, sizeof(path), "app0:lang/%s.txt", code);
	ReadLanguageFile(path);
	snprintf(path, sizeof(path), "lang/%s.txt", code);
	ReadLanguageFile(path);
	snprintf(path, sizeof(path), "lang/%s.dll", code);
	if (FILE* f = fopen(path, "rb"))
	{
		fclose(f);
		Module* m = (Module*)calloc(1, sizeof(Module));
		if (m)
		{
			m->magic = MODULE_MAGIC;
			strncpy(m->path, path, sizeof(m->path) - 1);
			if (LoadPE(m, path)) s_LangModule = m;
			else free(m);
		}
	}
	nolf_log("lingua: %s, %d testi%s", code, (int)s_LangText.size(), s_LangModule ? " e la CRes.dll dell'edizione localizzata" : "");
}

static int ModuleString(const Module* m, UINT id, LPSTR out, int size);

// 0: the language has no text of its own for it
static int LanguageString(UINT id, LPSTR out, int size)
{
	std::lock_guard<std::mutex> lock(s_LangLock);
	// IDS_GAME_LANGUAGE and the keys that answer yes and no are the program's
	if (id >= 3763 && id <= 3765)
		return 0;
	if (s_LangModule && id < 31000)
		if (int n = ModuleString(s_LangModule, id, out, size))
			return n;
	auto it = s_LangText.find(id);
	if (it == s_LangText.end())
		return 0;
	int n = (int)it->second.size() < size - 1 ? (int)it->second.size() : size - 1;
	memcpy(out, it->second.data(), n);
	out[n] = 0;
	return n;
}

extern "C" {

HRSRC WINAPI FindResourceA(HMODULE h, LPCSTR name, LPCSTR type)
{
	const uint8_t* e = FindData(ResourceModule(h), name, type);
	if (!e)
		nolf_set_last_error(ERROR_RESOURCE_NAME_NOT_FOUND);
	return (HRSRC)e;
}

HGLOBAL WINAPI LoadResource(HMODULE h, HRSRC res)
{
	Module* m = ResourceModule(h);
	if (!m || !res)
		return NULL;
	const uint8_t* e = (const uint8_t*)res;
	uint32_t off = RvaToOffset(m, Rd32(e), Rd32(e + 4));
	return off ? (HGLOBAL)(m->file + off) : NULL;
}

LPVOID WINAPI LockResource(HGLOBAL res)
{
	return (LPVOID)res;
}

DWORD WINAPI SizeofResource(HMODULE h, HRSRC res)
{
	return res ? Rd32((const uint8_t*)res + 4) : 0;
}

// The modern menus' strings: the retail CRes.dll in the game's data has none
static const struct { UINT id; const char* text; } s_ModernStrings[] = {
#include "cres.inc"
};

int WINAPI LoadStringA(HINSTANCE h, UINT id, LPSTR out, int size)
{
	if (!out || size <= 0)
		return 0;
	out[0] = 0;
	Module* m = ResourceModule(h);
	// CRes.dll's texts only: SRes.dll numbers its own
	if ((!s_LangText.empty() || s_LangModule) && m && !m->builtin && !strncasecmp(BaseName(m->path), "cres", 4))
		if (int n = LanguageString(id, out, size))
			return n;
	if (id >= 31000 && id < 32000)
	{
		for (const auto& r : s_ModernStrings)
			if (r.id == id)
				return snprintf(out, size, "%s", r.text) < size ? (int)strlen(out) : size - 1;
		return 0;
	}
	return ModuleString(m, id, out, size);
}

} // extern "C"

static int ModuleString(const Module* m, UINT id, LPSTR out, int size)
{
	// A string table block holds 16 strings: block id/16 + 1, RT_STRING (6)
	const uint8_t* e = FindData(m, MAKEINTRESOURCE((id >> 4) + 1), MAKEINTRESOURCE(6));
	if (!e)
		return 0;
	uint32_t rva = Rd32(e), len = Rd32(e + 4);
	uint32_t off = RvaToOffset(m, rva, len);
	if (!off)
		return 0;
	const uint8_t* p = m->file + off;
	const uint8_t* end = p + len;
	for (UINT i = 0; i < (id & 15); ++i)
	{
		if (p + 2 > end)
			return 0;
		p += 2 + Rd16(p) * 2;
	}
	if (p + 2 > end)
		return 0;
	int n = Rd16(p);
	p += 2;
	if (p + n * 2 > end)
		return 0;
	int copy = n < size - 1 ? n : size - 1;
	for (int i = 0; i < copy; ++i)
		out[i] = ToCodePage(Rd16(p + i * 2));
	out[copy] = 0;
	return copy;
}

extern "C" {

bool nolf_find_message(HMODULE h, DWORD id, char* out, size_t size)
{
	Module* m = ResourceModule(h);
	// RT_MESSAGETABLE (11), the table is resource 1
	const uint8_t* e = FindData(m, MAKEINTRESOURCE(1), MAKEINTRESOURCE(11));
	if (!e || !size)
		return false;
	uint32_t len = Rd32(e + 4);
	uint32_t off = RvaToOffset(m, Rd32(e), len);
	if (!off || len < 4)
		return false;
	const uint8_t* t = m->file + off;
	uint32_t blocks = Rd32(t);
	if (4 + blocks * 12 > len)
		return false;
	for (uint32_t b = 0; b < blocks; ++b)
	{
		const uint8_t* blk = t + 4 + b * 12;
		uint32_t lo = Rd32(blk), hi = Rd32(blk + 4), entries = Rd32(blk + 8);
		if (id < lo || id > hi)
			continue;
		uint32_t pos = entries;
		for (uint32_t i = lo; i < id; ++i)
		{
			if (pos + 4 > len)
				return false;
			pos += Rd16(t + pos);
		}
		if (pos + 4 > len)
			return false;
		uint32_t elen = Rd16(t + pos), eflags = Rd16(t + pos + 2);
		if (elen < 4 || pos + elen > len)
			return false;
		const uint8_t* text = t + pos + 4;
		uint32_t tlen = elen - 4;
		size_t n = 0;
		if (eflags & 1)
		{
			for (uint32_t c = 0; c + 1 < tlen && n + 1 < size; c += 2)
			{
				uint16_t ch = Rd16(text + c);
				if (!ch)
					break;
				out[n++] = ToCodePage(ch);
			}
		}
		else
		{
			for (uint32_t c = 0; c < tlen && text[c] && n + 1 < size; ++c)
				out[n++] = (char)text[c];
		}
		out[n] = 0;
		return true;
	}
	return false;
}

} // extern "C"
