#pragma once
#include "input.h"

// The optional diagnostics build logs transitions only. No key codes,
// dialogue text, per-frame traces or user layout data are written.
#ifdef BARTENDER_DIAGNOSTICS
extern "C" {
__declspec(dllimport) void* CreateFileA(const char*, uint32_t, uint32_t, void*, uint32_t, uint32_t, void*);
__declspec(dllimport) int WriteFile(void*, const void*, uint32_t, uint32_t*, void*);
__declspec(dllimport) int CloseHandle(void*);
}
#endif

namespace bartender {
inline void logEvent(const char* event) {
#ifdef BARTENDER_DIAGNOSTICS
    char text[96];
    U32 n = 0;
    while (*event && n < sizeof(text)-2) text[n++] = *event++;
    text[n++] = '\r';
    text[n++] = '\n';
    void* file = CreateFileA("Bartender.log", 4, 3, nullptr, 4, 0x80, nullptr);
    if (file != reinterpret_cast<void*>(-1)) {
        U32 written;
        WriteFile(file, text, n, &written, nullptr);
        CloseHandle(file);
    }
#else
    (void)event;
#endif
}
}

#ifdef BARTENDER_DIAGNOSTICS
// Observe first-chance exceptions without intercepting game error handling.
// Keep reporting independent of the movie code and avoid allocation or locks.
namespace bartender::faults {
struct Record {
    U32 code, flags;
    void *nested, *address;
    U32 count, padding;
    uintptr_t info[15];
};
struct Pointers { Record* record; void* context; };
struct Region {
    void *start, *allocation;
    U32 protection, padding;
    size_t size;
    U32 state, access, type, reserved;
};
static_assert(offsetof(Record, info) == 32 && sizeof(Region) == 48);
extern "C" {
__declspec(dllimport) void* AddVectoredExceptionHandler(U32, int (*)(Pointers*));
__declspec(dllimport) size_t VirtualQuery(const void*, Region*, size_t);
__declspec(dllimport) Byte* GetModuleHandleA(const char*);
__declspec(dllimport) U32 GetTickCount();
__declspec(dllimport) U32 GetCurrentThreadId();
}
inline void *file, *game, *plugin, *extender;
inline U32 busy;
inline int observe(Pointers* pointers) {
    const auto& r = *pointers->record;
    if (r.code != 0xc0000005 && r.code != 0xc000001d && r.code != 0xc0000094 &&
        r.code != 0xc0000006) return 0;
    if (__atomic_exchange_n(&busy,1u,__ATOMIC_ACQUIRE)) return 0;
    char row[192];
    unsigned n = 0;
    auto add = [&](const char* p) { while (*p && n < sizeof(row)) row[n++] = *p++; };
    auto hex = [&](uintptr_t v) {
        for (int i = 60; i >= 0; i -= 4) row[n++] = "0123456789ABCDEF"[(v>>i)&15];
    };
    Region region{};
    VirtualQuery(r.address,&region,sizeof(region));
    void* image = region.allocation;
    add("First chance ");
    hex(r.code);
    add(" at ");
    if (image == game) add("Fallout4");
    else if (image == plugin) add("Bartender");
    else if (image == extender) add("F4SE");
    else hex(uintptr_t(image));
    add("+"); hex(uintptr_t(r.address)-uintptr_t(image));
    if ((r.code == 0xc0000005 || r.code == 0xc0000006) && r.count >= 2) {
        add(r.info[0] == 0 ? " read " : r.info[0] == 1 ? " write " : " execute ");
        hex(r.info[1]);
    }
    add(" tick="); hex(GetTickCount());
    add(" thread="); hex(GetCurrentThreadId());
    add("\r\n");
    U32 written;
    WriteFile(file,row,n,&written,nullptr);
    __atomic_store_n(&busy,0u,__ATOMIC_RELEASE);
    return 0;
}
inline void start(Byte* base) {
    file = CreateFileA("Bartender.log",4,3,nullptr,4,0x80,nullptr);
    if (file == reinterpret_cast<void*>(-1)) return;
    game = base;
    plugin = GetModuleHandleA("Bartender.dll");
    extender = GetModuleHandleA("f4se_1_11_240.dll");
    logEvent(AddVectoredExceptionHandler(1,observe) ? "Observer ready" : "Observer unavailable");
}
}
#endif
