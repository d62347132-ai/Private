// ESP Native Library by @VDYYDV
// Architecture: IL2CPP Function Call — direct Unity function invocation
// NO memory structure reading, NO RVA chains

#include <jni.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cerrno>
#include <cstdint>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>
#include <android/log.h>

// ── ImGui ─────────────────────────────────────────────────────────────────
#include "ImGui/imgui.h"
#include "ImGui/imgui_internal.h"
#include "ImGui/backends/imgui_impl_android.h"
#include "ImGui/backends/imgui_impl_opengl3.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#define TAG "EspNative"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN,  TAG, __VA_ARGS__)

// ══════════════════════════════════════════════════════════════════════════
//  OFFSETS — IL2CPP Function RVAs
// ══════════════════════════════════════════════════════════════════════════
static const long OFF_CAMERA_GET_MAIN      = 0x58381C8L;
static const long OFF_CAMERA_WORLDTOSCREEN = 0x583771CL;
static const long OFF_GO_FIND_TAG          = 0x58BB2DCL;
static const long OFF_GO_GET_TRANSFORM     = 0x58BA5ACL;
static const long OFF_TR_GET_POSITION      = 0x58CCBC4L;
static const long OFF_OBJ_GET_NAME         = 0x58C120CL;
static const long OFF_NET_LOCAL_PLAYER     = 0x4C07E48L;

// ══════════════════════════════════════════════════════════════════════════
//  UNITY TYPES
// ══════════════════════════════════════════════════════════════════════════
struct Vec3 { float x, y, z; };

// Unity Il2CppArray header (managed array)
struct ManagedArray {
    void* klass;
    void* monitor;
    void* bounds;
    int   max_length;
    // elements start here
};

// Unity Il2CppString header (64-bit IL2CPP)
struct ManagedString {
    void* klass;
    void* monitor;
    int32_t length;
    uint16_t chars[0];
};

// ══════════════════════════════════════════════════════════════════════════
//  FUNCTION POINTER TYPES
// ══════════════════════════════════════════════════════════════════════════
typedef void*  (*FnCameraGetMain)();
typedef Vec3   (*FnWorldToScreen)(void* cam, Vec3 pos);
typedef void*  (*FnFindWithTag)(void* tagStr);
typedef void*  (*FnGetTransform)(void* go);
typedef Vec3   (*FnGetPosition)(void* tr);
typedef void*  (*FnGetName)(void* obj);
typedef void*  (*FnGetLocalPlayer)();

static FnCameraGetMain   g_CamGetMain   = nullptr;
static FnWorldToScreen   g_W2S          = nullptr;
static FnFindWithTag     g_FindTag      = nullptr;
static FnGetTransform    g_GetTransform = nullptr;
static FnGetPosition     g_GetPosition  = nullptr;
static FnGetName         g_GetName      = nullptr;
static FnGetLocalPlayer  g_LocalPlayer  = nullptr;

static long g_base = 0;
static int  g_pid  = -1;

// ══════════════════════════════════════════════════════════════════════════
//  IMGUI STATE
// ══════════════════════════════════════════════════════════════════════════
static bool g_ImguiReady = false;
static bool g_MenuOpen   = false;
static int  g_SW = 0, g_SH = 0;

// ESP toggles (read by Java via JNI getters)
static bool  g_Esp      = true;
static bool  g_Box      = true;
static bool  g_Line     = true;
static bool  g_Dist     = true;
static bool  g_Health   = true;
static bool  g_Names    = true;
static bool  g_Counter  = true;
static float g_MaxDist  = 250.0f;
static float g_LineThick= 2.0f;
static ImVec4 g_BoxCol  = ImVec4(1,0,0,1);
static ImVec4 g_LineCol = ImVec4(0,1,0,1);

// ══════════════════════════════════════════════════════════════════════════
//  HELPERS
// ══════════════════════════════════════════════════════════════════════════
static inline bool valid(long p) {
    return p > 0x10000L && p < 0x7FFFFFFFF000L;
}

// Il2CppString → std::string (UTF-16LE → UTF-8)
static std::string toUtf8(void* strPtr) {
    if (!strPtr) return "";
    auto* ms = (ManagedString*)strPtr;
    int len = ms->length;
    if (len <= 0 || len > 512) return "";
    auto* chars = ms->chars;
    std::string r; r.reserve(len);
    for (int i = 0; i < len; i++) {
        uint16_t c = chars[i];
        if (!c) break;
        if (c < 0x80)       r += (char)c;
        else if (c < 0x800) { r += (char)(0xC0|(c>>6)); r += (char)(0x80|(c&0x3F)); }
        else { r += (char)(0xE0|(c>>12)); r += (char)(0x80|((c>>6)&0x3F)); r += (char)(0x80|(c&0x3F)); }
    }
    return r;
}

// Build a minimal Il2CppString-like buffer for short ASCII tags.
struct FakeString {
    void* klass = nullptr;
    void* monitor = nullptr;
    int32_t length = 0;
    uint16_t chars[64] = {};

    explicit FakeString(const char* s) {
        int i = 0;
        for (; s[i] && i < 63; ++i) chars[i] = static_cast<uint16_t>(static_cast<unsigned char>(s[i]));
        length = i;
        chars[i] = 0;
    }
};

// ── Function pointer init ─────────────────────────────────────────────────
static void initFuncs(long base) {
    g_base        = base;
    g_CamGetMain  = (FnCameraGetMain)(base + OFF_CAMERA_GET_MAIN);
    g_W2S         = (FnWorldToScreen)(base + OFF_CAMERA_WORLDTOSCREEN);
    g_FindTag     = (FnFindWithTag)  (base + OFF_GO_FIND_TAG);
    g_GetTransform= (FnGetTransform) (base + OFF_GO_GET_TRANSFORM);
    g_GetPosition = (FnGetPosition)  (base + OFF_TR_GET_POSITION);
    g_GetName     = (FnGetName)      (base + OFF_OBJ_GET_NAME);
    g_LocalPlayer = (FnGetLocalPlayer)(base + OFF_NET_LOCAL_PLAYER);
    LOGI("Funcs init base=0x%lX", base);
}

// ══════════════════════════════════════════════════════════════════════════
//  IMGUI STYLE — @VDYYDV dark theme
// ══════════════════════════════════════════════════════════════════════════
static void SetStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 8; s.FrameRounding = 5; s.GrabRounding = 4;
    s.TabRounding = 4; s.FrameBorderSize = 1; s.WindowBorderSize = 1;
    s.ItemSpacing = {8,6}; s.WindowPadding = {14,14};

    auto* c = s.Colors;
    c[ImGuiCol_Text]           = {0.95f,0.95f,0.95f,1};
    c[ImGuiCol_WindowBg]       = {0.07f,0.07f,0.11f,0.96f};
    c[ImGuiCol_Border]         = {0.22f,0.22f,0.35f,0.6f};
    c[ImGuiCol_FrameBg]        = {0.13f,0.13f,0.20f,1};
    c[ImGuiCol_FrameBgHovered] = {0.18f,0.18f,0.28f,1};
    c[ImGuiCol_FrameBgActive]  = {0.24f,0.24f,0.36f,1};
    c[ImGuiCol_TitleBg]        = {0.06f,0.06f,0.10f,1};
    c[ImGuiCol_TitleBgActive]  = {0.08f,0.08f,0.14f,1};
    c[ImGuiCol_Button]         = {0.16f,0.34f,0.62f,1};
    c[ImGuiCol_ButtonHovered]  = {0.22f,0.46f,0.80f,1};
    c[ImGuiCol_ButtonActive]   = {0.12f,0.26f,0.50f,1};
    c[ImGuiCol_Header]         = {0.16f,0.34f,0.62f,0.8f};
    c[ImGuiCol_HeaderHovered]  = {0.20f,0.42f,0.76f,1};
    c[ImGuiCol_SliderGrab]     = {0.30f,0.60f,1.0f,1};
    c[ImGuiCol_CheckMark]      = {0.30f,0.60f,1.0f,1};
    c[ImGuiCol_Tab]            = {0.10f,0.10f,0.18f,1};
    c[ImGuiCol_TabActive]      = {0.16f,0.34f,0.62f,1};
    c[ImGuiCol_TabHovered]     = {0.20f,0.42f,0.76f,1};
    c[ImGuiCol_Separator]      = {0.22f,0.22f,0.35f,1};
}

// ── ImGui menu render ─────────────────────────────────────────────────────
static void RenderMenu() {
    // Always-visible toggle button (top-right)
    ImGui::SetNextWindowPos({(float)g_SW - 96, 16}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({82, 46}, ImGuiCond_Always);
    ImGui::Begin("##tb", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (ImGui::Button(g_MenuOpen ? " X " : " ⚙ ", {70, 34}))
        g_MenuOpen = !g_MenuOpen;
    ImGui::End();

    if (!g_MenuOpen) return;

    ImGui::SetNextWindowSize({420, 490}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({(float)g_SW/2-210, (float)g_SH/2-245}, ImGuiCond_FirstUseEver);

    if (!ImGui::Begin("ESP Oxide  |  by @VDYYDV", &g_MenuOpen,
            ImGuiWindowFlags_NoCollapse)) { ImGui::End(); return; }

    if (ImGui::BeginTabBar("tabs")) {

        // ── ESP tab ─────────────────────────────────────────────────────
        if (ImGui::BeginTabItem("ESP")) {
            ImGui::Spacing();
            ImGui::Checkbox("ESP On/Off",     &g_Esp);
            ImGui::Separator(); ImGui::Spacing();

            ImGui::BeginDisabled(!g_Esp);
            ImGui::Checkbox("Box ESP",        &g_Box);
            if (g_Box) { ImGui::SameLine();
                ImGui::ColorEdit4("##bc", (float*)&g_BoxCol,
                    ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_AlphaBar); }

            ImGui::Checkbox("Line ESP",       &g_Line);
            if (g_Line) { ImGui::SameLine();
                ImGui::ColorEdit4("##lc", (float*)&g_LineCol,
                    ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_AlphaBar);
                ImGui::SliderFloat("Толщина", &g_LineThick, 0.5f, 6.0f); }

            ImGui::Checkbox("Дистанция",      &g_Dist);
            ImGui::Checkbox("Health Bar",     &g_Health);
            ImGui::Checkbox("Имена",          &g_Names);
            ImGui::Checkbox("Счётчик",        &g_Counter);
            ImGui::Spacing();
            ImGui::SliderFloat("Макс. дист.", &g_MaxDist, 50, 600, "%.0f m");
            ImGui::EndDisabled();
            ImGui::EndTabItem();
        }

        // ── Info tab ─────────────────────────────────────────────────────
        if (ImGui::BeginTabItem("Info")) {
            ImGui::Spacing();
            ImGui::TextColored({0.4f,0.8f,1,1}, "ESP Oxide  by @VDYYDV");
            ImGui::TextColored({0.5f,0.5f,0.5f,1}, "IL2CPP Function Call");
            ImGui::Separator(); ImGui::Spacing();
            ImGui::Text("base:         0x%lX", g_base);
            ImGui::Text("Camera.main:  0x%lX", g_base + OFF_CAMERA_GET_MAIN);
            ImGui::Text("WorldToScr:   0x%lX", g_base + OFF_CAMERA_WORLDTOSCREEN);
            ImGui::Text("FindWithTag:  0x%lX", g_base + OFF_GO_FIND_TAG);
            ImGui::Text("getTransform: 0x%lX", g_base + OFF_GO_GET_TRANSFORM);
            ImGui::Text("getPosition:  0x%lX", g_base + OFF_TR_GET_POSITION);
            ImGui::Text("getName:      0x%lX", g_base + OFF_OBJ_GET_NAME);
            ImGui::Text("localPlayer:  0x%lX", g_base + OFF_NET_LOCAL_PLAYER);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
    ImGui::End();
}

// ══════════════════════════════════════════════════════════════════════════
//  JNI — PROCESS / LIB
// ══════════════════════════════════════════════════════════════════════════
extern "C" JNIEXPORT jint JNICALL
Java_com_esp_MemoryReader_findProcess(JNIEnv* env, jobject, jstring jpkg) {
    const char* pkg = env->GetStringUTFChars(jpkg, nullptr);
    DIR* dir = opendir("/proc"); if (!dir) { env->ReleaseStringUTFChars(jpkg,pkg); return -1; }
    int found = -1; struct dirent* de;
    while ((de = readdir(dir))) {
        int pid = atoi(de->d_name); if (pid <= 0) continue;
        char path[128]; snprintf(path,128,"/proc/%d/cmdline",pid);
        FILE* f = fopen(path,"r"); if (!f) continue;
        char cmd[256]={}; fread(cmd,1,255,f); fclose(f);
        if (strstr(cmd,pkg)) { found=pid; g_pid=pid; break; }
    }
    closedir(dir); env->ReleaseStringUTFChars(jpkg,pkg);
    LOGI("findProcess=%d",found); return found;
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_esp_MemoryReader_findLibIl2Cpp(JNIEnv*, jobject) {
    char path[64]; snprintf(path,64,"/proc/%d/maps",g_pid);
    FILE* f = fopen(path,"r"); if (!f) return 0;
    char line[512]; long base=0;
    while (fgets(line,512,f)) {
        if (strstr(line,"libil2cpp.so") &&
            (strstr(line,"r-xp")||strstr(line,"r--p"))) {
            char* d=strchr(line,'-');
            if (d){*d=0; base=strtoul(line,nullptr,16); break;}
        }
    }
    fclose(f);
    if (base) initFuncs(base);
    return (jlong)base;
}

// ══════════════════════════════════════════════════════════════════════════
//  JNI — IL2CPP FUNCTION CALLS
// ══════════════════════════════════════════════════════════════════════════

extern "C" JNIEXPORT jlong JNICALL
Java_com_esp_MemoryReader_il2cpp_1Camera_1getMain(JNIEnv*, jobject, jlong base) {
    if (!g_CamGetMain && base) initFuncs((long)base);
    if (!g_CamGetMain) return 0;
    try { return (jlong)g_CamGetMain(); } catch(...){ return 0; }
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_esp_MemoryReader_il2cpp_1Camera_1WorldToScreen(
    JNIEnv* env, jobject, jlong base, jlong cam, jfloat x, jfloat y, jfloat z)
{
    if (!g_W2S || !cam) return nullptr;
    try {
        Vec3 r = g_W2S((void*)cam, {x,y,z});
        float a[3]={r.x,r.y,r.z};
        jfloatArray out=env->NewFloatArray(3);
        env->SetFloatArrayRegion(out,0,3,a); return out;
    } catch(...){ return nullptr; }
}

extern "C" JNIEXPORT jlongArray JNICALL
Java_com_esp_MemoryReader_il2cpp_1FindGameObjectsWithTag(
    JNIEnv* env, jobject, jlong base, jstring jtag)
{
    if (!g_FindTag || !jtag) return nullptr;

    const char* tag = env->GetStringUTFChars(jtag, nullptr);
    if (!tag) return nullptr;

    jlongArray result = nullptr;
    try {
        FakeString fs(tag);
        ManagedArray* arr = (ManagedArray*)g_FindTag(&fs);
        if (arr && valid((long)arr)) {
            int cnt = arr->max_length;
            if (cnt > 0 && cnt <= 500) {
                void** elems = (void**)((char*)arr + sizeof(ManagedArray));
                std::vector<jlong> buf;
                buf.reserve(cnt);
                for (int i = 0; i < cnt; ++i) {
                    if (valid((long)elems[i])) buf.push_back((jlong)elems[i]);
                }
                if (!buf.empty()) {
                    result = env->NewLongArray((jsize)buf.size());
                    if (result) env->SetLongArrayRegion(result, 0, (jsize)buf.size(), buf.data());
                }
            }
        }
    } catch (...) {
        result = nullptr;
    }

    env->ReleaseStringUTFChars(jtag, tag);
    return result;
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_esp_MemoryReader_il2cpp_1GetTransform(JNIEnv*, jobject, jlong base, jlong go) {
    if (!g_GetTransform || !go) return 0;
    try {
        void* t = g_GetTransform((void*)go);
        return valid((long)t) ? (jlong)t : 0;
    } catch(...){ return 0; }
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_esp_MemoryReader_il2cpp_1GetPosition(JNIEnv* env, jobject, jlong base, jlong tr) {
    if (!g_GetPosition || !tr) return nullptr;
    try {
        Vec3 p = g_GetPosition((void*)tr);
        if (!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) return nullptr;
        float a[3]={p.x,p.y,p.z};
        jfloatArray out=env->NewFloatArray(3);
        env->SetFloatArrayRegion(out,0,3,a); return out;
    } catch(...){ return nullptr; }
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_esp_MemoryReader_il2cpp_1GetName(JNIEnv* env, jobject, jlong base, jlong obj) {
    if (!g_GetName || !obj) return nullptr;
    try {
        void* sp = g_GetName((void*)obj);
        if (!sp || !valid((long)sp)) return nullptr;
        std::string s = toUtf8(sp);
        if (s.empty()) return nullptr;
        return env->NewStringUTF(s.c_str());
    } catch(...){ return nullptr; }
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_esp_MemoryReader_il2cpp_1GetLocalPlayer(JNIEnv*, jobject, jlong base) {
    if (!g_LocalPlayer) return 0;
    try {
        void* p = g_LocalPlayer();
        return valid((long)p) ? (jlong)p : 0;
    } catch(...){ return 0; }
}

// ══════════════════════════════════════════════════════════════════════════
//  JNI — IMGUI
// ══════════════════════════════════════════════════════════════════════════
extern "C" JNIEXPORT void JNICALL
Java_com_esp_ImGuiRenderer_init(JNIEnv*, jclass) {
    if (g_ImguiReady) return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    // Try to load bundled font; fall back to default if not available
    // Load bundled Cyrillic font
#include "ImGui/FONTS/DEFAULT.h"
    ImFontConfig fc; fc.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(
        (void*)Custom3, (int)sizeof(Custom3),
        26.0f, &fc, io.Fonts->GetGlyphRangesCyrillic());
    io.Fonts->Build();

    SetStyle();
    ImGui_ImplAndroid_Init(nullptr);
    ImGui_ImplOpenGL3_Init("#version 300 es");
    g_ImguiReady = true;
    LOGI("ImGui ready");
}

extern "C" JNIEXPORT void JNICALL
Java_com_esp_ImGuiRenderer_resize(JNIEnv*, jclass, jint w, jint h) {
    g_SW = w; g_SH = h;
    if (g_ImguiReady) ImGui::GetIO().DisplaySize = {(float)w,(float)h};
}

extern "C" JNIEXPORT void JNICALL
Java_com_esp_ImGuiRenderer_render(JNIEnv*, jclass) {
    if (!g_ImguiReady || !g_SW) return;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplAndroid_NewFrame();
    ImGui::NewFrame();
    RenderMenu();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

extern "C" JNIEXPORT void JNICALL
Java_com_esp_ImGuiRenderer_touch(JNIEnv*, jclass, jboolean dn, jfloat x, jfloat y) {
    if (!g_ImguiReady) return;
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(x, y);
    io.AddMouseButtonEvent(0, (bool)dn);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_esp_ImGuiRenderer_wantsInput(JNIEnv*, jclass) {
    if (!g_ImguiReady) return JNI_FALSE;
    return (jboolean)(ImGui::GetIO().WantCaptureMouse || ImGui::GetIO().WantCaptureKeyboard);
}

// ── Config getters ────────────────────────────────────────────────────────
extern "C" JNIEXPORT jboolean JNICALL Java_com_esp_ImGuiRenderer_isEspEnabled(JNIEnv*,jclass){return g_Esp;}
extern "C" JNIEXPORT jboolean JNICALL Java_com_esp_ImGuiRenderer_isBoxEnabled(JNIEnv*,jclass){return g_Box;}
extern "C" JNIEXPORT jboolean JNICALL Java_com_esp_ImGuiRenderer_isLineEnabled(JNIEnv*,jclass){return g_Line;}
extern "C" JNIEXPORT jboolean JNICALL Java_com_esp_ImGuiRenderer_isNamesEnabled(JNIEnv*,jclass){return g_Names;}
extern "C" JNIEXPORT jboolean JNICALL Java_com_esp_ImGuiRenderer_isDistanceEnabled(JNIEnv*,jclass){return g_Dist;}
extern "C" JNIEXPORT jboolean JNICALL Java_com_esp_ImGuiRenderer_isHealthEnabled(JNIEnv*,jclass){return g_Health;}
extern "C" JNIEXPORT jboolean JNICALL Java_com_esp_ImGuiRenderer_isCounterEnabled(JNIEnv*,jclass){return g_Counter;}
extern "C" JNIEXPORT jfloat   JNICALL Java_com_esp_ImGuiRenderer_getMaxDist(JNIEnv*,jclass){return g_MaxDist;}

// ── Library load ──────────────────────────────────────────────────────────
__attribute__((constructor))
static void on_load() { LOGI("ESP lib loaded — by @VDYYDV | IL2CPP Function Call"); }
