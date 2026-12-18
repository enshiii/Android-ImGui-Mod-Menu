//
// Created by reveny on 21/08/2023.
//

#include <atomic>
#include <cstdint>
#include <pthread.h>
#include <unistd.h>

#include "../Include/KittyMemory/MemoryPatch.h"
#include "../Include/ImGui.h"
#include "../Include/RemapTools.h"

#include "../Include/Drawing.h"
#include "../Include/Unity.h"

// Offset dari dump.cs (com.asobimo.iruna_en_6.6.7)
constexpr uintptr_t kGetCastTimeOffset  = 0x249394C;
constexpr uintptr_t kGetDelayTimeOffset = 0x24950F4;
constexpr uintptr_t kCalcSkillDelay2Off = 0x2496728;

std::atomic<bool> isNopEnabled{false};
std::atomic<bool> isPatchReady{false};

MemoryPatch patchCastTime;
MemoryPatch patchDelayTime;
MemoryPatch patchCalcDelay;

// Helper buat NOP 1 instruksi (sesuaikan dengan ABI build Anda)
static MemoryPatch CreateNopPatch(const char *libName, uintptr_t offset) {
#if defined(__aarch64__)
    // ARM64: NOP = 0xD503201F (little-endian bytes: 1F 20 03 D5)
    return MemoryPatch::createWithHex(libName, offset, "1F2003D5");
#elif defined(__arm__)
    // ARMv7 Thumb: NOP = 0xBF00 (little-endian bytes: 00 BF)
    return MemoryPatch::createWithHex(libName, offset, "00BF");
#else
    return MemoryPatch();
#endif
}

static void ApplyNopState(bool enable) {
    if (!isPatchReady.load()) return;

    if (enable) {
        patchCastTime.Modify();
        patchDelayTime.Modify();
        patchCalcDelay.Modify();
        LOGI(OBFUSCATE("NOP Patch: ON"));
    } else {
        patchCastTime.Restore();
        patchDelayTime.Restore();
        patchCalcDelay.Restore();
        LOGI(OBFUSCATE("NOP Patch: OFF (Restored)"));
    }
}

void DrawMenu() {
    ImGui::ShowDemoWindow();

    ImGui::Begin("Mod Menu");

    bool state = isNopEnabled.load();
    if (ImGui::Checkbox("NOP Cast & Delay", &state)) {
        isNopEnabled.store(state);
        ApplyNopState(state);
    }

    if (isPatchReady.load()) {
        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "Patch Status: Siap");
    } else {
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Patch Status: Menunggu libil2cpp.so");
    }

    ImGui::End();
}

void *thread(void *) {
    LOGI(OBFUSCATE("Main Thread Loaded: %d"), gettid());
    initModMenu((void *)DrawMenu);

    // Tunggu sampai libil2cpp.so termuat di memori
    uintptr_t baseAddr = 0;
    while (baseAddr == 0) {
        baseAddr = getAbsoluteAddress(OBFUSCATE("libil2cpp.so"), 0);
        if (baseAddr == 0) {
            usleep(200000);
        }
    }

    const char *libName = OBFUSCATE("libil2cpp.so");
    patchCastTime  = CreateNopPatch(libName, kGetCastTimeOffset);
    patchDelayTime = CreateNopPatch(libName, kGetDelayTimeOffset);
    patchCalcDelay = CreateNopPatch(libName, kCalcSkillDelay2Off);

    bool ok = patchCastTime.isValid() && patchDelayTime.isValid() && patchCalcDelay.isValid();
    isPatchReady.store(ok);

    LOGI(OBFUSCATE("libil2cpp.so base: 0x%lx | NOP valid: %s"),
         static_cast<unsigned long>(baseAddr),
         ok ? "YES" : "NO");

    pthread_exit(0);
}

__attribute__((constructor))
void init() {
    LOGI(OBFUSCATE("Loaded Mod Menu"));

    pthread_t t;
    pthread_create(&t, nullptr, thread, nullptr);

    // Don't leave any traces, remap the loader lib as well
    RemapTools::RemapLibrary(OBFUSCATE("libLoader.so"));
}
