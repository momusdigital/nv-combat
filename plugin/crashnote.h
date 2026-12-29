// crashnote.h (test builds): writes every serious exception the moment it happens, with the registers and the return addresses on
// the stack, to NVCombatCrash.log: under Proton a dead game leaves nothing else behind. First in line, handles nothing.
#pragma once

namespace crashnote
{
HANDLE g_file = INVALID_HANDLE_VALUE;
volatile LONG g_count = 0;

void Put(const char* s) { DWORD n; if (g_file != INVALID_HANDLE_VALUE) WriteFile(g_file, s, (DWORD)strlen(s), &n, nullptr); }
void Where(UInt32 a, char* out, size_t n)
{
    HMODULE h = nullptr;
    char mod[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &h) && h)
        GetModuleFileNameA(h, mod, sizeof mod);
    const char* b = strrchr(mod, '\\');
    snprintf(out, n, "%08X (%s+%X)", (unsigned)a, b ? b + 1 : mod, (unsigned)(h ? a - (UInt32)h : 0));
}
bool Readable(UInt32 p, UInt32 n)
{
    MEMORY_BASIC_INFORMATION mb;
    if (p + n < p)
        return false;
    for (UInt32 q = p & ~0xFFFu; q < p + n; q += 0x1000)
        if (p < 0x10000 || !VirtualQuery((void*)q, &mb, sizeof mb) || mb.State != MEM_COMMIT || (mb.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            return false;
    return true;
}
void Dump(const char* what, UInt32 p, UInt32 n)
{
    if (!Readable(p, n))
        return;
    char line[600];
    int k = snprintf(line, sizeof line, "  %s %08X:", what, (unsigned)p);
    for (UInt32 i = 0; i < n; i += 4)
        k += snprintf(line + k, sizeof line - k, " %08X", (unsigned)*(UInt32*)(p + i));
    k += snprintf(line + k, sizeof line - k, "  ");
    for (UInt32 i = 0; i < n; ++i)
    {
        char c = *(char*)(p + i);
        line[k++] = c >= 32 && c < 127 ? c : '.';
    }
    strcpy(line + k, "\r\n");
    Put(line);
}
// the callers by their frames (the game keeps ebp), each with its first locals (a member function's `this` is one of them)
void Frames(UInt32 ebp)
{
    char w[340], line[600];
    for (int i = 0; i < 20 && !(ebp & 3) && Readable(ebp - 16, 40); ++i)
    {
        UInt32* f = (UInt32*)ebp;
        Where(f[1], w, sizeof w);
        snprintf(line, sizeof line, " frame %d: returns to %s, args %08X %08X %08X, locals %08X %08X %08X %08X\r\n", i, w, (unsigned)f[2],
                 (unsigned)f[3], (unsigned)f[4], (unsigned)f[-1], (unsigned)f[-2], (unsigned)f[-3], (unsigned)f[-4]);
        Put(line);
        if (i < 6)
            Dump("local 1", f[-1], 32);
        if (f[0] <= ebp)
            break;
        ebp = f[0];
    }
}
LONG CALLBACK Note(EXCEPTION_POINTERS* e)
{
    DWORD c = e->ExceptionRecord->ExceptionCode;
    if ((c >> 28) != 0xC || InterlockedIncrement(&g_count) > 60)
        return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* x = e->ContextRecord;
    char w[340], line[600];
    Where(x->Eip, w, sizeof w);
    snprintf(line, sizeof line, "\r\n%lu ms thread %lu (main %lu) code %08lX at %s, touching %08lX, frame %u\r\n eax %08lX ebx %08lX ecx %08lX edx %08lX esi %08lX edi %08lX ebp %08lX esp %08lX\r\n",
             GetTickCount(), GetCurrentThreadId(), g_mainThread, c, w,
             e->ExceptionRecord->NumberParameters > 1 ? (DWORD)e->ExceptionRecord->ExceptionInformation[1] : 0, g_frame, x->Eax, x->Ebx,
             x->Ecx, x->Edx, x->Esi, x->Edi, x->Ebp, x->Esp);
    Put(line);
    if (c == 0xC00000FD)
        return EXCEPTION_CONTINUE_SEARCH;
    Dump("ecx", x->Ecx, 48);
    Dump("edx", x->Edx, 48);
    Dump("esi", x->Esi, 48);
    Frames(x->Ebp);
    UInt32 found = 0;
    MEMORY_BASIC_INFORMATION mb;
    for (UInt32 p = x->Esp; found < 24 && p < x->Esp + 0x1800; p += 4)
    {
        if ((p & 0xFFF) < 4 || p == x->Esp)
            if (!VirtualQuery((void*)p, &mb, sizeof mb) || mb.State != MEM_COMMIT || (mb.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                break;
        UInt32 v = *(UInt32*)p;
        if (v < 0x10000 || !VirtualQuery((void*)v, &mb, sizeof mb) || mb.State != MEM_COMMIT || !(mb.Protect & 0xF0))
            continue;
        Where(v, w, sizeof w);
        snprintf(line, sizeof line, "  +%04X %s\r\n", (unsigned)(p - x->Esp), w);
        Put(line);
        ++found;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
void Start(const std::string& path)
{
    g_file = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    AddVectoredExceptionHandler(1, Note);
}
}  // namespace crashnote
