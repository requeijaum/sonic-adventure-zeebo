/* ztrace.c — rastro de depuracao do sa1g.dll no simulador (so Win32, sem CRT: zlibc.c do port redefine malloc/etc.).
 * Ligado com -Wl,--wrap=AEEMod_Load,--wrap=AEEClsCreateInstance. Arquivo: %ZTRACE% ou C:\sa1g_trace.log (Wine: Z:\tmp). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

void zt(const char *fmt, ...)
{
    char buf[512], line[600];
    {
        __builtin_va_list ap;
        __builtin_va_start(ap, fmt);
        wvsprintfA(buf, fmt, ap);
        __builtin_va_end(ap);
    }
    wsprintfA(line, "[%lu] %s\r\n", GetTickCount(), buf);
    {
        char path[260];
        DWORD n = GetEnvironmentVariableA("ZTRACE", path, sizeof path);
        HANDLE h;
        DWORD w;
        if (!n || n >= sizeof path)
            lstrcpyA(path, "C:\\sa1g_trace.log");
        h = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            WriteFile(h, line, lstrlenA(line), &w, NULL);
            CloseHandle(h);
        }
    }
}

int __real_AEEMod_Load(void *shell, void *ph, void **pm);
int __real_AEEClsCreateInstance(unsigned cls, void *shell, void *mod, void **obj);

int __wrap_AEEMod_Load(void *shell, void *ph, void **pm)
{
    int r;
    zt("AEEMod_Load shell=%p ph=%p", shell, ph);
    r = __real_AEEMod_Load(shell, ph, pm);
    zt("AEEMod_Load -> %d mod=%p", r, pm ? *pm : 0);
    return r;
}

int __wrap_AEEClsCreateInstance(unsigned cls, void *shell, void *mod, void **obj)
{
    int r;
    zt("AEEClsCreateInstance cls=%08x", cls);
    r = __real_AEEClsCreateInstance(cls, shell, mod, obj);
    zt("AEEClsCreateInstance -> %d obj=%p", r, obj ? *obj : 0);
    return r;
}

static LONG CALLBACK zveh(PEXCEPTION_POINTERS p)
{
    CONTEXT *c = p->ContextRecord;
    DWORD code = p->ExceptionRecord->ExceptionCode;
    unsigned long *sp = (unsigned long *)c->Esp;
    if (code == 0xC0000005 || code == 0xC000001D || code == 0xC0000094 || code == 0xC00000FD) {
        zt("EXC %08lx eip=%08lx addr=%08lx esp=%08lx ebp=%08lx", (unsigned long)code, (unsigned long)c->Eip,
           (unsigned long)p->ExceptionRecord->ExceptionInformation[1], (unsigned long)c->Esp, (unsigned long)c->Ebp);
        {
            MEMORY_BASIC_INFORMATION mi;
            unsigned long fa = (unsigned long)p->ExceptionRecord->ExceptionInformation[1];
            zt("  info0=%lu info1=%08lx nparams=%lu", (unsigned long)p->ExceptionRecord->ExceptionInformation[0], fa,
               (unsigned long)p->ExceptionRecord->NumberParameters);
            if (VirtualQuery((void *)c->Eip, &mi, sizeof mi))
                zt("  eip page base=%p prot=%08lx state=%08lx", mi.BaseAddress, (unsigned long)mi.Protect, (unsigned long)mi.State);
            if (VirtualQuery((void *)(c->Esp - 8), &mi, sizeof mi))
                zt("  esp-8 page base=%p size=%08lx prot=%08lx state=%08lx", mi.BaseAddress, (unsigned long)mi.RegionSize, (unsigned long)mi.Protect, (unsigned long)mi.State);
            if (!IsBadReadPtr((void *)c->Eip, 8))
                zt("  code: %02x %02x %02x %02x %02x %02x %02x %02x", ((unsigned char *)c->Eip)[0], ((unsigned char *)c->Eip)[1],
                   ((unsigned char *)c->Eip)[2], ((unsigned char *)c->Eip)[3], ((unsigned char *)c->Eip)[4], ((unsigned char *)c->Eip)[5],
                   ((unsigned char *)c->Eip)[6], ((unsigned char *)c->Eip)[7]);
        }
        zt("  eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi);
        if (!IsBadReadPtr(sp, 64))
            zt("  stack: %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx", sp[0], sp[1], sp[2], sp[3], sp[4], sp[5], sp[6], sp[7]);
        if (!IsBadReadPtr((void *)c->Ebp, 16)) {
            unsigned long *bp = (unsigned long *)c->Ebp;
            zt("  frame: ebp->%08lx ret=%08lx", bp[0], bp[1]);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ponto de entrada da DLL (-nostartfiles -e _zEntry@12): sem a CRT do mingw, que o port nao usa */
BOOL WINAPI zEntry(HINSTANCE h, DWORD reason, LPVOID res)
{
    (void)h; (void)res;
    zt("zEntry reason=%lu", (unsigned long)reason);
    if (reason == 1)
        AddVectoredExceptionHandler(1, zveh);
    return TRUE;
}
