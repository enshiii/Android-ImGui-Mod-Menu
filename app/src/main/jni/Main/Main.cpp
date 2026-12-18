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

// Offset getCastTime dari dump.cs (com.asobimo.iruna_en_6.6.7)
constexpr uintptr_t kGetCastTimeOffset = 0x249394C;

std::atomic<bool> isRetZeroEnabled{false};
std::atomic<bool> isPatchReady{false};
std::atomic<bool> isPatchValid{false};

MemoryPatch patchCastTimeRetZero;

static MemoryPatch MakeRetZeroArm64(const char *libName, uintptr_t offset) {
#if defined(__aarch64__)
    // ARM64: MOV W0, #0 (00008052) ; RET (C0035FD6)
    return MemoryPatch::createWithHex(libName, offset, "00008052C0035FD6");
#else
    (void)libName;
    (void)offset;
    return MemoryPatch();
#endif
}

static void ApplyRetZeroState(bool enable) {
    if (!isPatchReady.load() || !isPatchValid.load()) {
        LOGI(OBFUSCATE("Patch getCastTime belum valid/siap"));
        return;
    }

    if (enable) {
        if (patchCastTimeRetZero.Modify()) {
            LOGI(OBFUSCATE("getCastTime MOV W0, #0; RET: ON"));
        } else {
            LOGI(OBFUSCATE("Gagal apply patch getCastTime"));
        }
    } else {
        if (patchCastTimeRetZero.Restore()) {
            LOGI(OBFUSCATE("getCastTime: OFF (Restored)"));
        } else {
            LOGI(OBFUSCATE("Gagal restore patch getCastTime"));
        }
    }
}

void DrawMenu() {
    ImGui::ShowDemoWindow();

    ImGui::Begin("Mod Menu");

    bool state = isRetZeroEnabled.load();
    if (ImGui::Checkbox("CastTime Return 0 (ARM64)", &state)) {
        isRetZeroEnabled.store(state);
        ApplyRetZeroState(state);
    }

    if (!isPatchReady.load()) {
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "Status: Menunggu libil2cpp.so");
    } else if (isPatchValid.load()) {
        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "Status: Patch Valid (Siap)");
    } else {
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Status: Patch Tidak Valid");
    }

    ImGui::End();
}

void *thread(void *) {
    LOGI(OBFUSCATE("Main Thread Loaded: %d"), gettid());
    initModMenu((void *)DrawMenu);

    // Tunggu sampai libil2cpp.so termuat di memori proses
    uintptr_t baseAddr = 0;
    while (baseAddr == 0) {
        baseAddr = getAbsoluteAddress(OBFUSCATE("libil2cpp.so"), 0);
        if (baseAddr == 0) {
            usleep(200000);
        }
    }

    const char *libName = OBFUSCATE("libil2cpp.so");
    patchCastTimeRetZero = MakeRetZeroArm64(libName, kGetCastTimeOffset);

    bool valid = patchCastTimeRetZero.isValid();
    isPatchValid.store(valid);
    isPatchReady.store(true);

    LOGI(OBFUSCATE("libil2cpp.so base: 0x%lx | getCastTime patch valid: %s"),
         static_cast<unsigned long>(baseAddr),
         valid ? "YES" : "NO");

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
