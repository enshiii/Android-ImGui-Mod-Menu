//
// Created by reveny on 21/08/2023.
//

#include "../Include/KittyMemory/MemoryPatch.h"
#include "../Include/ImGui.h"
#include "../Include/RemapTools.h"

#include "../Include/Drawing.h"
#include "../Include/Unity.h"

bool isFreezeDelayBar = false;

bool (*old_getDelayBarDraw)(void *instance);
bool hook_getDelayBarDraw(void *instance) {
    if (isFreezeDelayBar) {
        return false;
    }
    return old_getDelayBarDraw(instance);
}


void DrawMenu() {
    ImGui::ShowDemoWindow();
    ImGui::Checkbox("Freeze Delay Bar (0)", &isFreezeDelayBar);
    
}

void *thread(void *) {
    LOGI(OBFUSCATE("Main Thread Loaded: %d"), gettid());
    initModMenu((void *)DrawMenu);
    
    //Hooks, Patches and Pointers here
    //Example:
    void *targetAddr = (void *)getAbsoluteAddress("libil2cpp.so", 0x219F428);
DobbyHook(targetAddr, (void *)hook_getDelayBarDraw, (void **)&old_getDelayBarDraw);
    
    /*
     * DobbyHook(getAbsoluteAddress("libIl2cpp.so", 0x0), FunctionExample, old_FunctionExample);
     * SetAimRotation = (void (*)(void *, Quaternion)) getAbsoluteAddress("libIl2cpp.so", 0x0);
     */

    LOGI("Main thread done");
    pthread_exit(0);
}

__attribute__((constructor))
void init() {
    LOGI("Loaded Mod Menu");

    pthread_t t;
    pthread_create(&t, nullptr, thread, nullptr);

    //Don't leave any traces, remap the loader lib as well
    RemapTools::RemapLibrary("libLoader.so");
}
