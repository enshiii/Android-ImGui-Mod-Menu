//
// IL2CPP Native UI (IMGUI bawaan Unity) + Script Runner untuk libtool
//

#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <pthread.h>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "../Include/KittyMemory/MemoryPatch.h"
#include "../Include/RemapTools.h"

#ifndef LOGI
#include <android/log.h>
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "IRUNA_IL2CPP_UI", __VA_ARGS__)
#endif
#ifndef OBFUSCATE
#define OBFUSCATE(x) x
#endif

struct Il2CppDomain;
struct Il2CppAssembly;
struct Il2CppImage;
struct Il2CppClass;
struct Il2CppObject;
struct Il2CppString;
struct MethodInfo;

struct Il2CppRect {
    float x, y, width, height;
};

using fn_domain_get            = Il2CppDomain *(*)();
using fn_domain_get_assemblies = const Il2CppAssembly **(*)(Il2CppDomain *, size_t *);
using fn_assembly_get_image    = Il2CppImage *(*)(const Il2CppAssembly *);
using fn_class_from_name       = Il2CppClass *(*)(const Il2CppImage *, const char *, const char *);
using fn_class_get_method_from = const MethodInfo *(*)(Il2CppClass *, const char *, int);
using fn_runtime_invoke        = Il2CppObject *(*)(const MethodInfo *, void *, void **, Il2CppObject **);
using fn_string_new            = Il2CppString *(*)(const char *);
using fn_object_unbox          = void *(*)(Il2CppObject *);
using fn_resolve_icall         = void *(*)(const char *);

struct Il2CppApi {
    fn_domain_get            domain_get = nullptr;
    fn_domain_get_assemblies domain_get_assemblies = nullptr;
    fn_assembly_get_image    assembly_get_image = nullptr;
    fn_class_from_name       class_from_name = nullptr;
    fn_class_get_method_from class_get_method_from_name = nullptr;
    fn_runtime_invoke        runtime_invoke = nullptr;
    fn_string_new            string_new = nullptr;
    fn_object_unbox          object_unbox = nullptr;
    fn_resolve_icall         resolve_icall = nullptr;
};

struct RuntimePatchEntry {
    uintptr_t offset = 0;
    std::string hex;
    MemoryPatch patch;
    bool applied = false;
};

static Il2CppApi g_il2cpp;
static void *g_il2cppHandle = nullptr;
static std::atomic<bool> g_il2cppReady{false};
static std::atomic<bool> g_showMenu{true};

static std::vector<RuntimePatchEntry> g_patches;
static std::string g_scriptText =
    "patch 0x249394C 00008052C0035FD6\n"
    "# restore 0x249394C\n"
    "# clear_all\n";
static std::string g_logText = "IL2CPP UI siap.\n";

static bool g_il2cppApiReady() {
    return g_il2cpp.domain_get &&
           g_il2cpp.domain_get_assemblies &&
           g_il2cpp.assembly_get_image &&
           g_il2cpp.class_from_name &&
           g_il2cpp.class_get_method_from_name &&
           g_il2cpp.runtime_invoke;
}

static void AppendLog(const std::string &s) {
    g_logText += s + "\n";
    if (g_logText.size() > 2048) {
        g_logText.erase(0, g_logText.size() - 2048);
    }
    LOGI("%s", s.c_str());
}

static std::string Trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

static bool ParseHex(const std::string &tok, uintptr_t &out) {
    char *end = nullptr;
    unsigned long long v = std::strtoull(tok.c_str(), &end, 0);
    if (end == tok.c_str() || *end != '\0') return false;
    out = static_cast<uintptr_t>(v);
    return true;
}

static void RestoreAll() {
    for (auto &p : g_patches) {
        if (p.applied && p.patch.Restore()) p.applied = false;
    }
    g_patches.clear();
    AppendLog("[OK] Restore all");
}

static void ApplyPatch(uintptr_t offset, const std::string &hex) {
    for (auto &p : g_patches) {
        if (p.offset == offset && p.applied) {
            p.patch.Restore();
            p.applied = false;
        }
    }
    MemoryPatch mp = MemoryPatch::createWithHex(OBFUSCATE("libil2cpp.so"), offset, hex.c_str());
    if (!mp.isValid()) {
        AppendLog("[ERR] Patch tidak valid");
        return;
    }
    if (mp.Modify()) {
        g_patches.push_back({offset, hex, mp, true});
        char buf[128];
        std::snprintf(buf, sizeof(buf), "[OK] Patch 0x%llx", static_cast<unsigned long long>(offset));
        AppendLog(buf);
    } else {
        AppendLog("[ERR] Modify() gagal");
    }
}

static void RunScript(const std::string &src) {
    std::istringstream iss(src);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = Trim(line);
        if (t.empty() || t[0] == '#') continue;
        std::istringstream ls(t);
        std::string cmd;
        ls >> cmd;
        if (cmd == "clear_all") {
            RestoreAll();
        } else if (cmd == "patch") {
            std::string offS, hexS;
            uintptr_t off = 0;
            if ((ls >> offS >> hexS) && ParseHex(offS, off)) {
                ApplyPatch(off, hexS);
            } else {
                AppendLog("[ERR] Format: patch <offset> <hex>");
            }
        } else if (cmd == "restore") {
            std::string offS;
            uintptr_t off = 0;
            if ((ls >> offS) && ParseHex(offS, off)) {
                bool hit = false;
                for (auto &p : g_patches) {
                    if (p.offset == off && p.applied) {
                        p.patch.Restore();
                        p.applied = false;
                        hit = true;
                    }
                }
                AppendLog(hit ? "[OK] Restored" : "[WARN] Offset tidak aktif");
            }
        } else {
            AppendLog("[ERR] Cmd tidak dikenal: " + cmd);
        }
    }
}

static Il2CppClass *ResolveUnityClass(const char *ns, const char *name) {
    if (!g_il2cppApiReady()) return nullptr;
    Il2CppDomain *domain = g_il2cpp.domain_get();
    if (!domain) return nullptr;
    size_t count = 0;
    const Il2CppAssembly **assemblies = g_il2cpp.domain_get_assemblies(domain, &count);
    for (size_t i = 0; i < count; ++i) {
        const Il2CppImage *img = g_il2cpp.assembly_get_image(assemblies[i]);
        if (!img) continue;
        Il2CppClass *klass = g_il2cpp.class_from_name(img, ns, name);
        if (klass) return klass;
    }
    return nullptr;
}

static void DrawNativeUnityWindow(int id) {
    (void)id;
    Il2CppClass *guiClass = ResolveUnityClass("UnityEngine", "GUI");
    if (!guiClass) return;

    const MethodInfo *mLabel  = g_il2cpp.class_get_method_from_name(guiClass, "Label", 2);
    const MethodInfo *mButton = g_il2cpp.class_get_method_from_name(guiClass, "Button", 2);
    const MethodInfo *mArea   = g_il2cpp.class_get_method_from_name(guiClass, "TextArea", 2);

    auto makeStr = [](const char *s) -> Il2CppString * {
        return g_il2cpp.string_new ? g_il2cpp.string_new(s) : nullptr;
    };

    if (mLabel) {
        Il2CppRect r{10.f, 24.f, 360.f, 24.f};
        Il2CppString *txt = makeStr("Iruna IL2CPP Script Runner");
        void *args[2] = {&r, txt};
        g_il2cpp.runtime_invoke(mLabel, nullptr, args, nullptr);
    }

    if (mArea) {
        Il2CppRect r{10.f, 52.f, 360.f, 110.f};
        Il2CppString *txt = makeStr(g_scriptText.c_str());
        void *args[2] = {&r, txt};
        Il2CppObject *res = g_il2cpp.runtime_invoke(mArea, nullptr, args, nullptr);
        (void)res;
    }

    if (mButton) {
        Il2CppRect rRun{10.f, 170.f, 110.f, 36.f};
        void *argsRun[2] = {&rRun, makeStr("Run")};
        Il2CppObject *clickRun = g_il2cpp.runtime_invoke(mButton, nullptr, argsRun, nullptr);
        if (clickRun && g_il2cpp.object_unbox && *static_cast<bool *>(g_il2cpp.object_unbox(clickRun))) {
            RunScript(g_scriptText);
        }

        Il2CppRect rClr{130.f, 170.f, 110.f, 36.f};
        void *argsClr[2] = {&rClr, makeStr("Restore All")};
        Il2CppObject *clickClr = g_il2cpp.runtime_invoke(mButton, nullptr, argsClr, nullptr);
        if (clickClr && g_il2cpp.object_unbox && *static_cast<bool *>(g_il2cpp.object_unbox(clickClr))) {
            RestoreAll();
        }
    }
}

using fn_OnGUI = void (*)(void *instance);
static fn_OnGUI old_OnGUI = nullptr;
static void hook_OnGUI(void *instance) {
    if (old_OnGUI) old_OnGUI(instance);
    if (!g_showMenu.load() || !g_il2cppReady.load()) return;

    Il2CppClass *guiClass = ResolveUnityClass("UnityEngine", "GUI");
    if (!guiClass) return;

    const MethodInfo *mWindow = g_il2cpp.class_get_method_from_name(guiClass, "Window", 4);
    if (!mWindow) return;

    (void)instance;
    DrawNativeUnityWindow(1001);
}

static bool InitIl2CppApi() {
    g_il2cppHandle = dlopen("libil2cpp.so", RTLD_NOLOAD | RTLD_LAZY);
    if (!g_il2cppHandle) g_il2cppHandle = dlopen("libil2cpp.so", RTLD_LAZY);
    if (!g_il2cppHandle) return false;

    g_il2cpp.domain_get                 = reinterpret_cast<fn_domain_get>(dlsym(g_il2cppHandle, "il2cpp_domain_get"));
    g_il2cpp.domain_get_assemblies      = reinterpret_cast<fn_domain_get_assemblies>(dlsym(g_il2cppHandle, "il2cpp_domain_get_assemblies"));
    g_il2cpp.assembly_get_image         = reinterpret_cast<fn_assembly_get_image>(dlsym(g_il2cppHandle, "il2cpp_assembly_get_image"));
    g_il2cpp.class_from_name            = reinterpret_cast<fn_class_from_name>(dlsym(g_il2cppHandle, "il2cpp_class_from_name"));
    g_il2cpp.class_get_method_from_name = reinterpret_cast<fn_class_get_method_from>(dlsym(g_il2cppHandle, "il2cpp_class_get_method_from_name"));
    g_il2cpp.runtime_invoke             = reinterpret_cast<fn_runtime_invoke>(dlsym(g_il2cppHandle, "il2cpp_runtime_invoke"));
    g_il2cpp.string_new                 = reinterpret_cast<fn_string_new>(dlsym(g_il2cppHandle, "il2cpp_string_new"));
    g_il2cpp.object_unbox               = reinterpret_cast<fn_object_unbox>(dlsym(g_il2cppHandle, "il2cpp_object_unbox"));
    g_il2cpp.resolve_icall              = reinterpret_cast<fn_resolve_icall>(dlsym(g_il2cppHandle, "il2cpp_resolve_icall"));

    return g_il2cppApiReady();
}

static void *WorkerThread(void *) {
    while (!InitIl2CppApi()) {
        usleep(250000);
    }
    g_il2cppReady.store(true);
    AppendLog("[INFO] IL2CPP API siap.");

    constexpr uintptr_t kOnGuiOffset = 0x0;
    if (kOnGuiOffset != 0) {
        uintptr_t base = getAbsoluteAddress(OBFUSCATE("libil2cpp.so"), 0);
        if (base != 0) {
            DobbyHook(reinterpret_cast<void *>(base + kOnGuiOffset),
                      reinterpret_cast<void *>(hook_OnGUI),
                      reinterpret_cast<void **>(&old_OnGUI));
        }
    }

    pthread_exit(0);
}

__attribute__((constructor))
void init() {
    pthread_t t;
    pthread_create(&t, nullptr, WorkerThread, nullptr);
    RemapTools::RemapLibrary(OBFUSCATE("libLoader.so"));
}
_name"));
    g_ilcpp.class_get_method_from_name = reinterpret_cast<fn_class_get_method_from>(dlsym(g_ilcppHandle, "il2cpp_class_get_method_from_name"));
    g_ilcpp.runtime_invoke             = reinterpret_cast<fn_runtime_invoke>(dlsym(g_ilcppHandle, "il2cpp_runtime_invoke"));
    g_ilcpp.string_new                 = reinterpret_cast<fn_string_new>(dlsym(g_ilcppHandle, "il2cpp_string_new"));
    g_ilcpp.object_unbox               = reinterpret_cast<fn_object_unbox>(dlsym(g_ilcppHandle, "il2cpp_object_unbox"));
    g_ilcpp.resolve_icall              = reinterpret_cast<fn_resolve_icall>(dlsym(g_ilcppHandle, "il2cpp_resolve_icall"));

    return g_ilcpApiReady();
}

static void *WorkerThread(void *) {
    while (!InitIl2CppApi()) {
        usleep(250000);
    }
    g_ilcppReady.store(true);
    AppendLog("[INFO] IL2CPP API siap.");

    // Ganti 0x0 dengan offset method OnGUI (jika ada) dari dump.cs Anda.
    // Jika dump.cs Iruna tidak punya OnGUI, jangan hook 0x0.
    constexpr uintptr_t kOnGuiOffset = 0x0;
    if (kOnGuiOffset != 0) {
        uintptr_t base = getAbsoluteAddress(OBFUSCATE("libil2cpp.so"), 0);
        if (base != 0) {
            DobbyHook(reinterpret_cast<void *>(base + kOnGuiOffset),
                      reinterpret_cast<void *>(hook_OnGUI),
                      reinterpret_cast<void **>(&old_OnGUI));
        }
    }

    pthread_exit(0);
}

__attribute__((constructor))
void init() {
    pthread_t t;
    pthread_create(&t, nullptr, WorkerThread, nullptr);
    RemapTools::RemapLibrary(OBFUSCATE("libLoader.so"));
}
