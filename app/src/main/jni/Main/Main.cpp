#include <pthread.h>
#include <unistd.h>
#include "imgui.h"
#include "Dobby/dobby.h"
#include "KittyMemory/MemoryPatch.h"

// 1. Variabel status sakelar (dikontrol langsung oleh ImGui)
bool isFreezeDelayBar = false;

// 2. Fungsi Hook untuk getDelayBarDraw (0x219F428)
bool (*old_getDelayBarDraw)(void *instance);
bool hook_getDelayBarDraw(void *instance) {
    if (isFreezeDelayBar) {
        return false; // Mengunci nilai return ke 0 (false) seperti Freeze GG
    }
    return old_getDelayBarDraw(instance);
}

// 3. Fungsi penggambaran menu melayang di dalam hook eglSwapBuffers
void RenderImGuiMenu() {
    ImGui::Begin("Skill Mod Menu");
    
    // Tombol Switch ON/OFF langsung di kanvas OpenGL game
    ImGui::Checkbox("Freeze Delay Bar (0)", &isFreezeDelayBar);
    
    ImGui::End();
}

// 4. Thread pemasangan hook pada libil2cpp.so
void *HackThread(void *) {
    while (!KittyMemory::getLibraryBase("libil2cpp.so")) {
        sleep(1);
    }
    sleep(5);

    uintptr_t targetAddr = KittyMemory::getLibraryBase("libil2cpp.so") + 0x219F428;
    DobbyHook((void *)targetAddr, (void *)hook_getDelayBarDraw, (void **)&old_getDelayBarDraw);

    return nullptr;
}
