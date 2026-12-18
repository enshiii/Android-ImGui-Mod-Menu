//
// Created by reveny on 21/08/2023.
//

#include <atomic>
#include <chrono>
#include <cstdint>
#include <pthread.h>
#include <unistd.h>

#include "../Include/KittyMemory/MemoryPatch.h"
#include "../Include/ImGui.h"
#include "../Include/RemapTools.h"

#include "../Include/Drawing.h"
#include "../Include/Unity.h"

// Toggle dari ImGui
std::atomic<bool> isFreezeDelayBar{false};
std::atomic<bool> isHookReady{false};

// Offset dari dump.cs (com.asobimo.iruna_en_6.6.7)
constexpr uintptr_t kGetCastTimeOffset  = 0x249394C;
constexpr uintptr_t kGetDelayTimeOffset = 0x24950F4;
constexpr uintptr_t kCalcSkillDelay2Off = 0x2496728;

// --- Hook 1: getCastTime(instance, skill, useSspd) ---
int32_t (*old_getCastTime)(void *instance, void *skill, int32_t useSspd) = nullptr;
int32_t hook_getCastTime(void *instance, void *skill, int32_t useSspd) {
    if (isFreezeDelayBar.load()) {
        return 0;
    }
    if (old_getCastTime != nullptr) {
        return old_getCastTime(instance, skill, useSspd);
    }
    return 0;
}

// --- Hook 2: getDelayTime(instance, skill, useSspd) ---
int32_t (*old_getDelayTime)(void *instance, void *skill, int32_t useSspd) = nullptr;
int32_t hook_getDelayTime(void *instance, void *skill, int32_t useSspd) {
    if (isFreezeDelayBar.load()) {
        return 0;
    }
    if (old_getDelayTime != nullptr) {
        return old_getDelayTime(instance, skill, useSspd);
    }
    return 0;
}

// --- Hook 3 (Opsional): CalcSkillDelay2(_delay, _add, _under, _g) ---
int32_t (*old_CalcSkillDelay2)(void *instance, int32_t delay, int32_t add, int32_t under, int32_t g) = nullptr;
int32_t hook_CalcSkillDelay2(void *instance, int32_t delay, int32_t add, int32_t under, int32_t g) {
    if (isFreezeDelayBar.load()) {
        return 0;
    }
    if (old_CalcSkillDelay2 != nullptr) {
        return old_CalcSkillDelay2(instance, delay, add, under, g);
    }
    return 0;
}

void DrawMenu() {
    ImGui::ShowDemoWindow();

    ImGui::Begin("Mod Menu");

    bool freezeState = isFreezeDelayBar.load();
    if (ImGui::Checkbox("Freeze Cast & Delay (0)", &freezeState)) {
        isFreezeDelayBar.store(freezeState);
        LOGI(OBFUSCATE("Freeze Cast & Delay: %s"), freezeState ? "ON" : "OFF");
    }

    if (isHookReady.load()) {
        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "Hook Status: Aktif");
    } else {
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Hook Status: Menunggu");
    }

    ImGui::End();
}

void *thread(void *) {
    LOGI(OBFUSCATE("Main Thread Loaded: %d"), gettid());
    initModMenu((void *)DrawMenu);

    uintptr_t baseAddr = 0;
    while (baseAddr == 0) {
        baseAddr = getAbsoluteAddress(OBFUSCATE("libil2cpp.so"), 0);
        if (baseAddr == 0) {
            usleep(200000);
        }
    }

    void *castAddr  = reinterpret_cast<void *>(baseAddr + kGetCastTimeOffset);
    void *delayAddr = reinterpret_cast<void *>(baseAddr + kGetDelayTimeOffset);
    void *calcAddr  = reinterpret_cast<void *>(baseAddr + kCalcSkillDelay2Off);

    DobbyHook(castAddr,  reinterpret_cast<void *>(hook_getCastTime),    reinterpret_cast<void **>(&old_getCastTime));
    DobbyHook(delayAddr, reinterpret_cast<void *>(hook_getDelayTime),   reinterpret_cast<void **>(&old_getDelayTime));
    DobbyHook(calcAddr,  reinterpret_cast<void *>(hook_CalcSkillDelay2), reinterpret_cast<void **>(&old_CalcSkillDelay2));

    isHookReady.store(true);
    LOGI(OBFUSCATE("Hooks installed at base 0x%lx"), static_cast<unsigned long>(baseAddr));

    pthread_exit(0);
}

__attribute__((constructor))
void init() {
    LOGI(OBFUSCATE("Loaded Mod Menu"));

    pthread_t t;
    pthread_create(&t, nullptr, thread, nullptr);

    RemapTools::RemapLibrary(OBFUSCATE("libLoader.so"));
}
