/* Imports Porsche.exe needs that win32hle does not answer. */
#include "win32hle.h"
#include <string.h>

static void k_WaitForMultipleObjectsEx(void) { /* (n, handles, all, timeout, alertable) */
    uint32_t n = A32(0), hs[64];
    if (n > 64) n = 64;
    for (uint32_t i = 0; i < n; i++) hs[i] = MEM32(A32(1) + 4 * i);
    /* ponytail: alertable ignored (no APCs); add them if a wait never returns */
    RET(hle_wait((int)n, hs, A32(2) != 0, A32(3)), 5);
}

static void k_GetKeyboardType(void) { /* (type): enhanced 101/102-key, 12 F-keys */
    uint32_t t = A32(0);
    RET(t == 0 ? 4u : t == 2 ? 12u : 0u, 1);
}

static void k_GetShortPathNameA(void) { /* (long, short, cch): no 8.3 names here */
    const char *s = ASTR(0);
    uint32_t n = (uint32_t)strlen(s);
    if (n >= A32(2)) RET(n + 1, 3);
    memcpy(APTR(1), s, n + 1);
    RET(n, 3);
}

/* The game reads DirectX's version off ddraw.dll's version resource (major
 * 7 wanted, in the low word of dwFileVersionMS). No DLL here: answer 4.07. */
static void k_GetFileVersionInfoSizeA(void) { if (A32(1)) MEM32(A32(1)) = 0; RET(52, 2); }
static void k_GetFileVersionInfoA(void) { /* (name, handle, len, data) */
    static const uint32_t ffi[13] = { 0xFEEF04BD, 0x10000, 0x00040007, 0x000002BC,
                                      0x00040007, 0x000002BC, 0x3F, 0, 4, 2, 0, 0, 0 };
    if (A32(2) < sizeof ffi) RET(0, 4);
    for (int i = 0; i < 13; i++) MEM32(A32(3) + 4 * i) = ffi[i];
    RET(1, 4);
}
static void k_VerQueryValueA(void) { /* (block, "\\", &ptr, &len) */
    MEM32(A32(2)) = A32(0);
    if (A32(3)) MEM32(A32(3)) = 52;
    RET(1, 4);
}

/* same signature as a shim win32hle already has: tail into it */
static void forward(const win32hle_shim *t, const char *name) {
    for (; t->name; t++)
        if (!strcmp(t->name, name)) { t->fn(); return; }
    hle_fatal("forward: no such shim");
}
extern const win32hle_shim win32hle_gdidc[], win32hle_user32[];
static void k_GetWindowDC(void) { forward(win32hle_gdidc, "GetDC"); } /* no non-client area */
static void k_SendNotifyMessageA(void) { forward(win32hle_user32, "SendMessageA"); }

#define STUB(name, value, argc) static void k_##name(void) { RET(value, argc); }
STUB(keybd_event, 0, 4)
STUB(UnregisterClassA, 1, 2)
STUB(IsIconic, 0, 1)
STUB(DebugBreak, 0, 0)
STUB(SetEnvironmentVariableW, 1, 2)
STUB(GetCommProperties, 0, 2)
STUB(TerminateThread, 1, 2) /* ponytail: thread keeps running; revisit if exit hangs */
STUB(DisableThreadLibraryCalls, 1, 1)
STUB(OpenSemaphoreA, 0, 3)
STUB(OpenFileMappingA, 0, 3)
STUB(RegFlushKey, 0, 1)
/* mrbupd.dll, EA's online updater. cdecl, so RET pops no arguments; 0 = nothing to do */
STUB(mrb, 0, 0)

#define E(name) { #name, k_##name }
const win32hle_shim nfs_shims[] = {
    E(WaitForMultipleObjectsEx), E(GetKeyboardType), E(GetShortPathNameA), E(GetWindowDC),
    E(SendNotifyMessageA), E(keybd_event), E(UnregisterClassA), E(IsIconic), E(DebugBreak),
    E(SetEnvironmentVariableW), E(GetCommProperties), E(TerminateThread),
    E(DisableThreadLibraryCalls), E(OpenSemaphoreA), E(OpenFileMappingA), E(RegFlushKey),
    E(GetFileVersionInfoSizeA), E(GetFileVersionInfoA), E(VerQueryValueA),
    { "mrbInitUpdate", k_mrb }, { "mrbIsRepairNeeded", k_mrb }, { "mrbIsUpdateAvailable", k_mrb },
    { "mrbIsPrepareNeeded", k_mrb }, { "mrbTermUpdate", k_mrb },
    { 0, 0 },
};
