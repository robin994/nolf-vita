// Avvio: quel che su Windows fanno il launcher e lithtech.exe. Prepara vitaGL e la
// riga di comando di nolfcmds.txt, poi chiama la WinMain originale.

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>
#include <algorithm>
#include <sys/stat.h>
#include <dirent.h>
#include <malloc.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>

#include "vita_path.h"

extern "C" int nolf_engine_WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpszCmdParam, int nCmdShow);
extern "C" { void nolf_sprof_start(void); unsigned char vglInitExtended(int, int, int, int, int); void vglSetVDMBufferSize(uint32_t); }
extern "C" int _newlib_heap_size_user;
extern "C" void nolf_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

static void AddRez(std::string& cmd, const char* name, bool always = false)
{
	struct stat st;
	if (always || stat(name, &st) == 0) cmd += std::string(" -rez ") + name;
}
static bool BuildCommandLine(std::string& cmd)
{
	struct stat st;
	if (stat("NOLF.REZ", &st)) { nolf_log("main: manca NOLF.REZ in %s", nolf_cwd()); return false; }
	cmd = "-windowtitle \"No One Lives Forever\"";
	// L'ordine di nolfcmds.txt dell'edizione GOTY
	static const char* const rez[] = { "NOLF.REZ", "NOLF2.REZ", "NOLFDLL.REZ", "NOLFL.REZ", "custom",
		"NOLFU003.REZ", "NOLFCRES003.REZ", "NOLFGOTY.REZ", "nolfsrc.rez" };
	for (const char* r : rez) AddRez(cmd, r);
	cmd += " +multiplayer 0 +DisableMusic 0 +DisableTripBuf 0 +DisableHardwareCursor 1"
		" +RenderDll d3d.ren ++CardDesc \"PS Vita\" +ScreenWidth 960 +ScreenHeight 544 +BitDepth 32 +Windowed 0 +DisableMovies 1";
	return true;
}

// Diagnostics, off unless the data folder has a watchdog.txt holding a number
// of seconds: after that time the eboot stops itself with a data abort, and
// the core dump (ux0:data/*.psp2dmp) has every thread's registers and stack.
// It answers "where is it stuck?" for a hang, which leaves no dump.
static int WatchdogThread(SceSize, void* pArg)
{
	int nSeconds = *(int*)pArg;
	sceKernelDelayThread((SceUInt)nSeconds * 1000000u);
	nolf_log("watchdog: %d s, stopping with a core dump", nSeconds);
	*(volatile int*)0 = 0;
	return 0;
}

static void StartWatchdog()
{
	FILE* f = fopen("watchdog.txt", "r");
	if (!f)
		return;
	int nSeconds = 0;
	if (fscanf(f, "%d", &nSeconds) != 1 || nSeconds < 1 || nSeconds > 3600)
		nSeconds = 0;
	fclose(f);
	if (!nSeconds)
		return;
	// Above the game's threads, so a busy loop cannot starve it
	SceUID thid = sceKernelCreateThread("nolf_watchdog", WatchdogThread, 0x40, 0x4000, 0, 0, NULL);
	if (thid >= 0)
		sceKernelStartThread(thid, sizeof(nSeconds), &nSeconds);
	nolf_log("main: watchdog %d s (thread 0x%08x)", nSeconds, (unsigned)thid);
}

// Se la cartella dei dati ha un hang.txt con un numero di secondi: quando i
// fotogrammi si fermano per quel tempo scrive nel registro gli indirizzi di
// ritorno trovati nella pila del thread principale (tools/hang.sh li traduce).
extern "C" volatile unsigned nolf_frames;
static SceUID s_MainThread;
int main(int, char**);
// Tutti i thread creati (tools/vpk.sh: --wrap), anche quelli di vitaGL: in un
// blocco conta chi tiene la risorsa, non solo chi la aspetta.
static struct { SceUID id; char name[24]; } s_Threads[64];
static volatile int s_nThreads;
extern "C" SceUID __real_sceKernelCreateThread(const char*, SceKernelThreadEntry, int, SceSize, SceUInt, int, const SceKernelThreadOptParam*);
extern "C" SceUID __wrap_sceKernelCreateThread(const char* pName, SceKernelThreadEntry fn, int prio, SceSize stack, SceUInt attr, int cpu, const SceKernelThreadOptParam* pOpt)
{
	SceUID id = __real_sceKernelCreateThread(pName, fn, prio, stack, attr, cpu, pOpt);
	if (id < 0) return id;
	SceKernelThreadInfo ti; int i = 0, n = s_nThreads;
	for (; i < n && i < 64; i++)            // il posto di un thread finito si riusa
	{
		memset(&ti, 0, sizeof ti); ti.size = sizeof ti;
		if (sceKernelGetThreadInfo(s_Threads[i].id, &ti) < 0) break;
	}
	if (i == n) i = __sync_fetch_and_add(&s_nThreads, 1);
	if (i < 64) { snprintf(s_Threads[i].name, sizeof s_Threads[i].name, "%s", pName ? pName : "?"); s_Threads[i].id = id; }
	return id;
}
static void DumpThread(SceUID id, const char* pName, uint32_t lo, uint32_t hi)
{
	SceKernelThreadInfo ti; memset(&ti, 0, sizeof ti); ti.size = sizeof ti;
	if (sceKernelGetThreadInfo(id, &ti) < 0) return;
	nolf_log("THREAD %s: %x, stato %x attesa %x su %x, priorità %d, core %d", pName, (unsigned)id, (unsigned)ti.status, (unsigned)ti.waitType, (unsigned)ti.waitId, ti.currentPriority, ti.currentCpuId);
	const uint32_t* a = (const uint32_t*)ti.stack; const uint32_t* e = (const uint32_t*)((char*)ti.stack + ti.stackSize);
	while (a < e && (!*a || *a == 0xcccccccc || *a == 0xdeadbeef)) a++;
	// dal basso: gli indirizzi più vicini al punto di attesa sono i primi non superati
	char line[256]; int n = 0, k = 0;
	for (const uint32_t* p = e - 1; p >= a && k < 250; p--)
		if ((*p & 1) && *p > lo && *p < hi)
		{
			k++; n += snprintf(line + n, sizeof line - n, " %x", (unsigned)*p);
			if (n > 200) { nolf_log("PILA%s", line); n = 0; }
		}
	if (n) nolf_log("PILA%s", line);
}
static int HangThread(SceSize, void* pArg)
{
	int limit = *(int*)pArg, still = 0; unsigned last = 0;
	uint32_t lo = ((uint32_t)&main & ~0xfffffu), hi = lo + 0x500000;
	for (;;)
	{
		sceKernelDelayThread(1000000);
		if (nolf_frames != last) { last = nolf_frames; still = 0; continue; }
		if (++still != limit) continue;
		nolf_log("BLOCCO: %u fotogrammi", last);
		DumpThread(s_MainThread, "main", lo, hi);
		for (int i = 0; i < s_nThreads && i < 64; i++) DumpThread(s_Threads[i].id, s_Threads[i].name, lo, hi);
	}
}

static void LogExit()
{
	nolf_log("main: exit()");
}

// vitaGL prende i campioni dell'antialiasing solo quando parte, prima che il
// motore legga la configurazione: l'ultimo "Antialiasing" di autoexec.cfg o di
// args.txt vale per tutta l'esecuzione.
extern "C" { int nolf_msaa, nolf_render_thread = 2; }   // "+RenderThread": 0 tutto sul principale, 1 vitaGL a parte, 2 la scena e vitaGL a parte, 3 la scena e vitaGL ognuna sul suo
extern "C" void nolf_language_set(const char* code);
static void ReadMsaa()
{
	static const char* const s_aFiles[] = { "autoexec.cfg", "args.txt" };
	char szLanguage[8] = "auto";
	for (const char* pName : s_aFiles)
	{
		FILE* f = fopen(pName, "r");
		if (!f)
			continue;
		char szLine[512];
		while (fgets(szLine, sizeof(szLine), f))
			for (char* p = szLine; *p; p++)
				if (*p == '+' && !strncasecmp(p + 1, "RenderThread ", 13)) nolf_render_thread = atoi(p + 14);
				else if ((*p == '"' || *p == '+') && !strncasecmp(p + 1, "Antialiasing", 12))
				{
					int n = atoi(p + 13 + strspn(p + 13, "\" "));
					nolf_msaa = n >= 4 ? 4 : n >= 2 ? 2 : 0;
				}
				else if ((*p == '"' || *p == '+') && !strncasecmp(p + 1, "GameLanguage", 12))
				{
					p += 13 + strspn(p + 13, "\" ");
					snprintf(szLanguage, sizeof(szLanguage), "%.*s", (int)strcspn(p, "\" \r\n"), p);
				}
		fclose(f);
	}
	nolf_language_set(szLanguage);
}

// I file di configurazione stanno nel VPK (assets/data) e si copiano nella
// cartella dei dati solo se mancano: quelli di chi gioca non si toccano. Si
// scrive su un nome provvisorio, così una copia interrotta non resta a metà.
static void InstallData()
{
	static const char* const s_aFiles[] = { "autoexec.cfg", "hang.txt", "shots.txt" };
	for (const char* pName : s_aFiles)
	{
		struct stat st;
		if (stat(pName, &st) == 0)
			continue;
		char szTemp[64], aBuf[4096];
		snprintf(szTemp, sizeof szTemp, "%s.new", pName);
		FILE* in = fopen((std::string("app0:data/") + pName).c_str(), "rb");
		FILE* out = in ? fopen(szTemp, "wb") : NULL;
		bool bOk = out != NULL;
		size_t n;
		while (bOk && (n = fread(aBuf, 1, sizeof aBuf, in)) > 0)
			bOk = fwrite(aBuf, 1, n, out) == n;
		if (in) { if (ferror(in)) bOk = false; fclose(in); }
		if (out && fclose(out)) bOk = false;
		if (bOk) bOk = rename(szTemp, pName) == 0;
		if (!bOk && out) remove(szTemp);
		nolf_log("main: %s %s", pName, bOk ? "installato dal VPK" : "NON installato");
	}
}

int main(int, char**)
{
	// The launcher's SetCurrentDirectory(InstallDir)
	mkdir("ux0:data", 0777); mkdir(NOLF_DATA_DIR, 0777);
	nolf_set_cwd(NOLF_DATA_DIR);
	nolf_log("NOLF for PS Vita: data in %s", nolf_cwd());
	// If this line is missing (no log.txt at all), the C runtime failed
	// before main: the heap size (vita_memory.c) is the first suspect.
	struct mallinfo mi = mallinfo();
	nolf_log("main: heap %d MB requested, %d KB in use, %d KB free",
		_newlib_heap_size_user / (1024 * 1024), (int)(mi.uordblks / 1024), (int)(mi.fordblks / 1024));

	// The clocks the system allows a game (an application starts lower)
	scePowerSetArmClockFrequency(444);
	scePowerSetBusClockFrequency(222);
	scePowerSetGpuClockFrequency(222);
	scePowerSetGpuXbarClockFrequency(166);
	nolf_log("main: clocks ARM %d, bus %d, GPU %d MHz", scePowerGetArmClockFrequency(),
		scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency());

	InstallData();
	vglSetVDMBufferSize(1024 * 1024);
	ReadMsaa();
	vglInitExtended(2 * 1024 * 1024, 960, 544, 16 * 1024 * 1024, nolf_msaa / 2);	// SCE_GXM_MULTISAMPLE_NONE, 2X, 4X
	nolf_log("main: vitaGL pronta, antialiasing %dx", nolf_msaa);
	nolf_sprof_start();
	atexit(LogExit);
	StartWatchdog();
	s_MainThread = sceKernelGetThreadId();
	if (FILE* f = fopen("hang.txt", "r"))
	{
		int n = 0;
		if (fscanf(f, "%d", &n) == 1 && n > 0) { SceUID t = sceKernelCreateThread("nolf_hang", HangThread, 0x40, 0x4000, 0, 0, NULL); sceKernelStartThread(t, sizeof n, &n); }
		fclose(f);
	}

	std::string sCmd;
	if (!BuildCommandLine(sCmd))
	{
		return 1;
	}
	// Tests (tools/vita_deploy.py run --args): args.txt in the data folder is
	// added at the end, as arguments typed after the launcher's would be
	if (FILE* f = fopen("args.txt", "r"))
	{
		char szArgs[512];
		if (fgets(szArgs, sizeof(szArgs), f))
		{
			szArgs[strcspn(szArgs, "\r\n")] = '\0';
			sCmd += " ";
			sCmd += szArgs;
		}
		fclose(f);
	}
	nolf_log("main: command line:%s", sCmd.c_str());

	std::vector<char> aCmd(sCmd.begin(), sCmd.end());
	aCmd.push_back('\0');
	int nResult = nolf_engine_WinMain(GetModuleHandleA(NULL), NULL, &aCmd[0], SW_SHOW);
	nolf_log("main: WinMain returned %d", nResult);
	sceKernelExitProcess(nResult);
	return nResult;
}
