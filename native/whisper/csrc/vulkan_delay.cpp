/* The program must also start on a computer without the Vulkan loader, so `vulkan-1.dll` is
 * loaded on its first use. The default for a missing one is a crash. Here ggml finds a loader
 * that knows no function, takes that for Vulkan 1.0, and leaves the work to the CPU. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <delayimp.h>

namespace {

/* Stands in for vkGetInstanceProcAddr, which is always the first call. */
INT_PTR WINAPI knows_nothing() { return 0; }

FARPROC WINAPI on_load(unsigned event, PDelayLoadInfo) {
    if (event == dliNotePreLoadLibrary) {
        /* Never from the program's own folder, which may be a folder of downloads. */
        HMODULE vulkan = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        /* This program exports none of the functions, so each lookup in it ends below. */
        return reinterpret_cast<FARPROC>(vulkan ? vulkan : GetModuleHandleW(nullptr));
    }
    return event == dliFailGetProc ? &knows_nothing : nullptr;
}

} // namespace

extern "C" const PfnDliHook __pfnDliNotifyHook2 = on_load;
extern "C" const PfnDliHook __pfnDliFailureHook2 = on_load;
