// libAltverZMod.so — mod menu core for PvZ 2: AltverZ (arm64-v8a).
//
// Design rules (see AGENTS.md / task spec):
//  * All inline hooks use Dobby (trampoline chaining). libSnowie.so already patches
//    ~67 functions of libPVZ2.so with And64InlineHook; we install our hooks only after
//    libPVZ2.so and libSnowie.so are loaded plus a safety delay, so Dobby relocates
//    Snowie's patched prologue and both hooks chain.
//  * The Java UI thread only writes std::atomic values. Every call into game code runs
//    on the game thread from inside a hooked game function.
//  * Hooks are installed only when the GNU build-id of the loaded libPVZ2.so matches the
//    build the offsets were verified against.

#include <jni.h>
#include <android/log.h>
#include <dlfcn.h>
#include <link.h>
#include <elf.h>
#include <pthread.h>
#include <unistd.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "dobby.h"
#include "offsets.h"

#define TAG "AltverZMod"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

// --------------------------------------------------------------------------------------
// Feature table (shared with Java through nativeFeatures()).
// --------------------------------------------------------------------------------------
enum FeatureId : int {
    F_SUN_MULT = 1,
    F_RECHARGE_MULT,
    F_INSTANT_RECHARGE,
    F_DAMAGE_MULT,
    F_ONE_HIT_KILL,
    F_PLANT_SPEED,
    F_ZOMBIE_SPEED,
    F_GAME_SPEED,
    F_FREE_PLANTING,
    F_AUTO_COLLECT,
    F_GOD_MODE,
    F_INFINITE_PLANTFOOD,
    F_PLANT_EVERYWHERE,
    F_SHOVEL_REFUND,
    F_KILL_ALL,
    F_INSTANT_WIN,
    F_COIN_MULT,
    F_ADD_COINS,
    F_ADD_GEMS,
    F_ADD_SPROUTS,
    F_FREE_SHOP,
    F_UNLOCK_ALL,
    F_IRON_MULT,
    F_ADD_IRON,
    F_COUNT
};

struct Feature {
    int id;
    char kind;            // S seekbar, T toggle, B button
    const char* category;
    const char* label;
    int min, max, def;
    bool supported;       // false = offset not verified to >=95% -> disabled in UI
};

static const Feature kFeatures[] = {
    {F_SUN_MULT,          'S', "Multipliers", "Sun Multiplier",              1, 20, 1, true},
    {F_RECHARGE_MULT,     'S', "Multipliers", "Seed Recharge Speed",         1, 20, 1, true},
    {F_INSTANT_RECHARGE,  'T', "Multipliers", "Instant Recharge",            0, 1,  0, true},
    {F_DAMAGE_MULT,       'S', "Multipliers", "Damage Multiplier",           1, 50, 1, true},
    {F_ONE_HIT_KILL,      'T', "Multipliers", "One Hit Kill",                0, 1,  0, true},
    {F_PLANT_SPEED,       'S', "Multipliers", "Plant Action Speed",          1, 10, 1, true},
    {F_ZOMBIE_SPEED,      'S', "Multipliers", "Zombie Speed (0 = freeze)",   0, 5,  1, true},
    {F_GAME_SPEED,        'S', "Multipliers", "Global Game Speed",           1, 8,  1, false},
    {F_FREE_PLANTING,     'T', "In-Level Cheats", "Free Planting (0 Sun Cost)", 0, 1, 0, true},
    {F_AUTO_COLLECT,      'T', "In-Level Cheats", "Auto-Collect Sun & Coins", 0, 1, 0, true},
    {F_GOD_MODE,          'T', "In-Level Cheats", "God Mode (Invincible Plants)", 0, 1, 0, true},
    {F_INFINITE_PLANTFOOD,'T', "In-Level Cheats", "Infinite Plant Food",     0, 1, 0, true},
    {F_PLANT_EVERYWHERE,  'T', "In-Level Cheats", "Plant Everywhere",        0, 1, 0, false},
    {F_SHOVEL_REFUND,     'T', "In-Level Cheats", "100% Shovel Refund",      0, 1, 0, false},
    {F_KILL_ALL,          'B', "In-Level Cheats", "Kill All Zombies",        0, 1, 0, true},
    {F_INSTANT_WIN,       'B', "In-Level Cheats", "Instant Win Level",       0, 1, 0, false},
    {F_COIN_MULT,         'S', "Profile & Currencies", "Coin Multiplier",    1, 20, 1, true},
    {F_ADD_COINS,         'B', "Profile & Currencies", "Add 50,000 Coins",   0, 1, 0, true},
    {F_ADD_GEMS,          'B', "Profile & Currencies", "Add 500 Gems",       0, 1, 0, true},
    {F_ADD_SPROUTS,       'B', "Profile & Currencies", "Add 50 Sprouts",     0, 1, 0, true},
    {F_IRON_MULT,         'S', "Profile & Currencies", "Iron Hands Multiplier", 1, 20, 1, true},
    {F_ADD_IRON,          'B', "Profile & Currencies", "Add 100 Iron Hands", 0, 1, 0, true},
    {F_FREE_SHOP,         'T', "Profile & Currencies", "Free Shop / Spend Gems = 0", 0, 1, 0, true},
    {F_UNLOCK_ALL,        'T', "Profile & Currencies", "Unlock All Plants & Costumes", 0, 1, 0, false},
};

static std::atomic<int> g_val[F_COUNT];
static std::atomic<int> g_pending[F_COUNT];       // one-shot button requests
static std::atomic<bool> g_hooksReady{false};
static std::atomic<int> g_hooksInstalled{0};
static std::string g_status = "waiting for libPVZ2.so ...";
static pthread_mutex_t g_statusLock = PTHREAD_MUTEX_INITIALIZER;
static uintptr_t g_base = 0;

static void setStatus(const std::string& s) {
    pthread_mutex_lock(&g_statusLock);
    g_status = s;
    pthread_mutex_unlock(&g_statusLock);
    LOGI("%s", s.c_str());
}

static inline int V(int id) { return g_val[id].load(std::memory_order_relaxed); }
template <typename T> static inline T& FLD(void* obj, uintptr_t off) {
    return *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(obj) + off);
}
static inline uintptr_t A(uintptr_t off) { return g_base + off; }

// --------------------------------------------------------------------------------------
// Game helpers (game thread only)
// --------------------------------------------------------------------------------------
static void* timeMgr() { return g_base ? *reinterpret_cast<void**>(A(off::g_TimeMgr)) : nullptr; }

static void* playerInfo() {
    void* mgr = *reinterpret_cast<void**>(A(off::g_PlayerInfoMgr));
    if (!mgr) return nullptr;
    void** vtbl = *reinterpret_cast<void***>(mgr);
    if (!vtbl) return nullptr;
    using Get = void* (*)(void*);
    return reinterpret_cast<Get>(vtbl[off::PlayerInfoMgr_vt_Get / sizeof(void*)])(mgr);
}

// --------------------------------------------------------------------------------------
// Hooks
// --------------------------------------------------------------------------------------
// Board ----------------------------------------------------------------------------------
static void (*o_Board_AddSun)(void*, int);
static void h_Board_AddSun(void* board, int amount) {
    int m = V(F_SUN_MULT);
    if (amount > 0 && m > 1) {
        long long v = (long long)amount * m;
        amount = v > 0x3fffffff ? 0x3fffffff : (int)v;
    }
    o_Board_AddSun(board, amount);
}

static bool (*o_Board_SpendSun)(void*, int);
static bool h_Board_SpendSun(void* board, int amount) {
    if (V(F_FREE_PLANTING)) amount = 0;
    return o_Board_SpendSun(board, amount);
}

static bool (*o_Board_HasEnoughSun)(void*, int);
static bool h_Board_HasEnoughSun(void* board, int cost) {
    if (V(F_FREE_PLANTING)) return true;
    return o_Board_HasEnoughSun(board, cost);
}

static void (*o_PlayerInfo_AddCoins)(void*, int);
static void (*o_PlayerInfo_AddGems)(void*, int, bool);
static void (*o_PlayerInfo_AddSprouts)(void*, int);
static void (*o_PlayerInfo_AddTickets)(void*, int, bool);
static void (*o_Zombie_TakeDamage)(void*, void*);

static std::atomic<float> g_killAllUntil{-1.0f};

static void runPendingActions() {
    void* pi = nullptr;
    if (g_pending[F_ADD_COINS].exchange(0) && (pi = playerInfo()))
        o_PlayerInfo_AddCoins(pi, 50000);
    if (g_pending[F_ADD_GEMS].exchange(0) && (pi = playerInfo()))
        o_PlayerInfo_AddGems(pi, 500, true);
    if (g_pending[F_ADD_SPROUTS].exchange(0) && (pi = playerInfo()))
        o_PlayerInfo_AddSprouts(pi, 50);
    if (g_pending[F_ADD_IRON].exchange(0) && (pi = playerInfo()))
        o_PlayerInfo_AddTickets(pi, 100, true);
}

static void (*o_Board_Update)(void*);
static void h_Board_Update(void* board) {
    if (board) {
        if (V(F_INFINITE_PLANTFOOD)) {
            int& pf = FLD<int>(board, off::Board_fld_plantfoodCnt);
            if (pf < 3) pf = 3;
        }
        if (g_pending[F_KILL_ALL].exchange(0)) {
            void* tm = timeMgr();
            // Every zombie runs Zombie::Update during the next frames; kill each one there.
            if (tm) g_killAllUntil.store(FLD<float>(tm, off::TimeMgr_fld_now) + 0.25f);
        }
        runPendingActions();
    }
    o_Board_Update(board);
}

// SeedPacket -----------------------------------------------------------------------------
static float (*o_SeedPacket_GetCooldownDuration)(void*);
static float h_SeedPacket_GetCooldownDuration(void* sp) {
    float d = o_SeedPacket_GetCooldownDuration(sp);
    if (V(F_INSTANT_RECHARGE)) return 0.0f;
    int m = V(F_RECHARGE_MULT);
    if (m > 1 && d > 0.0f) d /= (float)m;
    return d;
}

static void (*o_SeedPacket_UpdateCooldown)(void*);
static void h_SeedPacket_UpdateCooldown(void* sp) {
    if (sp && V(F_INSTANT_RECHARGE)) {
        void* tm = timeMgr();
        float& end = FLD<float>(sp, off::SeedPacket_fld_cooldownEnd);
        // FLT_MAX marks a packet the game disabled on purpose; leave it alone.
        if (tm && end < 1.0e30f) {
            float now = FLD<float>(tm, off::TimeMgr_fld_now);
            if (end > now) end = now;
        }
    }
    o_SeedPacket_UpdateCooldown(sp);
}

static void (*o_SeedPacket_UpdateAffordable)(void*, int);
static void h_SeedPacket_UpdateAffordable(void* sp, int sun) {
    if (V(F_FREE_PLANTING)) sun = 0x3fffffff;
    o_SeedPacket_UpdateAffordable(sp, sun);
}

// Zombie ---------------------------------------------------------------------------------
static void h_Zombie_TakeDamage(void* z, void* info) {
    if (!info) { o_Zombie_TakeDamage(z, info); return; }
    float& dmg = FLD<float>(info, off::DamageInfo_fld_damage);
    const float saved = dmg;
    if (saved > 0.0f) {
        if (V(F_ONE_HIT_KILL)) dmg = 9999999.0f;
        else if (V(F_DAMAGE_MULT) > 1) dmg = saved * (float)V(F_DAMAGE_MULT);
    }
    o_Zombie_TakeDamage(z, info);
    dmg = saved;  // the caller may reuse the same DamageInfo for splash targets
}

static void (*o_Zombie_Update)(void*);
static void h_Zombie_Update(void* z) {
    void* tm = timeMgr();
    if (!z || !tm) { o_Zombie_Update(z); return; }
    float now = FLD<float>(tm, off::TimeMgr_fld_now);
    if (now < g_killAllUntil.load()) {
        alignas(16) unsigned char di[off::DamageInfo_size + 0x40];
        memset(di, 0, sizeof(di));  // same zero-initialised layout the game builds in Zombie::Heal
        FLD<float>(di, off::DamageInfo_fld_damage) = 99999999.0f;
        o_Zombie_TakeDamage(z, di);
    }
    int sp = V(F_ZOMBIE_SPEED);
    if (sp == 1) { o_Zombie_Update(z); return; }
    float& dt = FLD<float>(tm, off::TimeMgr_fld_dt);
    const float saved = dt;
    dt = saved * (float)sp;
    o_Zombie_Update(z);
    dt = saved;
}

// Plant ----------------------------------------------------------------------------------
static void (*o_Plant_TakeDamage)(void*, void*);
static void h_Plant_TakeDamage(void* p, void* info) {
    if (V(F_GOD_MODE)) return;
    o_Plant_TakeDamage(p, info);
}

static void (*o_Plant_Update)(void*);
static void h_Plant_Update(void* p) {
    int m = V(F_PLANT_SPEED);
    void* tm = timeMgr();
    if (m <= 1 || !p || !tm) { o_Plant_Update(p); return; }
    float& launch = FLD<float>(p, off::Plant_fld_launchTime);
    const float before = launch;
    float& dt = FLD<float>(tm, off::TimeMgr_fld_dt);
    const float savedDt = dt;
    dt = savedDt * (float)m;
    o_Plant_Update(p);
    dt = savedDt;
    // The plant scheduled its next action: pull the absolute launch time closer.
    float now = FLD<float>(tm, off::TimeMgr_fld_now);
    if (launch != before && launch > now && launch < 1.0e30f)
        launch = now + (launch - now) / (float)m;
}

// PlayerInfo -----------------------------------------------------------------------------
static void h_PlayerInfo_AddCoins(void* pi, int amount) {
    int m = V(F_COIN_MULT);
    if (amount > 0 && m > 1) {
        long long v = (long long)amount * m;
        amount = v > 0x3fffffff ? 0x3fffffff : (int)v;
    }
    o_PlayerInfo_AddCoins(pi, amount);
}

static void h_PlayerInfo_AddTickets(void* pi, int amount, bool flag) {
    int m = V(F_IRON_MULT);
    if (amount > 0 && m > 1) {
        long long v = (long long)amount * m;
        amount = v > 0x3fffffff ? 0x3fffffff : (int)v;
    }
    o_PlayerInfo_AddTickets(pi, amount, flag);
}

// Collectable ----------------------------------------------------------------------------
// Auto-collect = what a tap does: Collectable vtbl[0x198] fires the event that
// Board::OnCollectableCollected (0xa9c5cc) handles (award + fly to bank).
static void (*o_Collectable_Update)(void*);
static void h_Collectable_Update(void* c) {
    o_Collectable_Update(c);
    if (!c || !V(F_AUTO_COLLECT)) return;
    uint32_t flags = FLD<uint32_t>(c, off::Collectable_fld_flags);
    if (flags & (0x10 | 0x20 | 0x40)) return;               // destroying / collected / not collectable
    if (FLD<int>(c, off::Collectable_fld_state) == 1) return;  // already collected
    int mv = FLD<int>(c, off::Collectable_fld_moveState);
    if (mv >= 3) return;                                     // already flying to a bank
    void** vtbl = *reinterpret_cast<void***>(c);
    reinterpret_cast<void (*)(void*)>(vtbl[off::Collectable_vt_Activate / sizeof(void*)])(c);
}

static void (*o_PlayerInfo_SpendGems)(void*, int);
static void h_PlayerInfo_SpendGems(void* pi, int amount) {
    if (V(F_FREE_SHOP)) amount = 0;
    o_PlayerInfo_SpendGems(pi, amount);
}

static void (*o_PlayerInfo_SpendCoins)(void*, int);
static void h_PlayerInfo_SpendCoins(void* pi, int amount) {
    if (V(F_FREE_SHOP)) amount = 0;
    o_PlayerInfo_SpendCoins(pi, amount);
}

// --------------------------------------------------------------------------------------
// Base address + build-id
// --------------------------------------------------------------------------------------
struct FindCtx { uintptr_t base; std::string buildId; };

static int phdrCb(struct dl_phdr_info* info, size_t, void* data) {
    auto* ctx = static_cast<FindCtx*>(data);
    if (!info->dlpi_name) return 0;
    const char* n = strrchr(info->dlpi_name, '/');
    n = n ? n + 1 : info->dlpi_name;
    if (strcmp(n, "libPVZ2.so") != 0) return 0;
    // dlpi_addr is the load bias: runtime address = dlpi_addr + p_vaddr (handles PIE correctly).
    ctx->base = info->dlpi_addr;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr)& ph = info->dlpi_phdr[i];
        if (ph.p_type != PT_NOTE) continue;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(info->dlpi_addr + ph.p_vaddr);
        const uint8_t* end = p + ph.p_memsz;
        while (p + sizeof(ElfW(Nhdr)) <= end) {
            auto* nh = reinterpret_cast<const ElfW(Nhdr)*>(p);
            const uint8_t* name = p + sizeof(ElfW(Nhdr));
            const uint8_t* desc = name + ((nh->n_namesz + 3) & ~3u);
            if (nh->n_type == NT_GNU_BUILD_ID && nh->n_namesz == 4 && memcmp(name, "GNU", 4) == 0) {
                char hex[3];
                for (uint32_t k = 0; k < nh->n_descsz; k++) {
                    snprintf(hex, sizeof(hex), "%02x", desc[k]);
                    ctx->buildId += hex;
                }
            }
            p = desc + ((nh->n_descsz + 3) & ~3u);
        }
    }
    return 1;
}

// libSnowie.so patches libPVZ2.so with And64InlineHook. When its replacement is within
// +-128 MB it writes ONE `B replacement` and its trampoline resumes at target+4; else it writes
// [NOP] LDR X17,#8 / BR X17 / .quad. A second inline patch at the same address would overwrite
// the instructions Snowie resumes into, and the game crashes on the first call (v1 bug on
// Plant::Update and Plant::TakeDamage). So when the target is already patched, hook Snowie's
// replacement instead: game -> Snowie stub -> our hook -> Snowie logic -> original.
static uintptr_t resolveChained(uintptr_t addr, const char* name) {
    for (int depth = 0; depth < 4; depth++) {
        const uint32_t* p = reinterpret_cast<const uint32_t*>(addr);
        uint32_t i0 = p[0];
        uintptr_t next = 0;
        if ((i0 & 0xFC000000u) == 0x14000000u) {                 // B imm26
            int64_t imm = (int64_t)(int32_t)(i0 << 6) >> 6;
            next = addr + imm * 4;
        } else {
            int k = (i0 == 0xD503201Fu) ? 1 : 0;                  // optional NOP for alignment
            if (p[k] == 0x58000051u && p[k + 1] == 0xD61F0220u)   // LDR X17,#8 ; BR X17
                next = *reinterpret_cast<const uintptr_t*>(&p[k + 2]);
        }
        if (!next) return addr;
        LOGI("%s: target %p already patched (libSnowie?), chaining at %p", name,
             reinterpret_cast<void*>(addr), reinterpret_cast<void*>(next));
        addr = next;
    }
    return addr;
}

template <typename F>
static bool hook(uintptr_t off, F replace, F* orig, const char* name) {
    void* addr = reinterpret_cast<void*>(resolveChained(A(off), name));
    int r = DobbyHook(addr, reinterpret_cast<dobby_dummy_func_t>(replace),
                      reinterpret_cast<dobby_dummy_func_t*>(orig));
    if (r != 0 || *orig == nullptr) {
        LOGE("hook %s @%p failed (%d)", name, addr, r);
        return false;
    }
    g_hooksInstalled++;
    LOGI("hooked %s @%p", name, addr);
    return true;
}

static void* initThread(void*) {
    // Rule 2: wait for libPVZ2.so and libSnowie.so, then give Snowie time to finish its hooks.
    void* h = nullptr;
    for (int i = 0; i < 600 && !(h = dlopen("libPVZ2.so", RTLD_NOLOAD)); i++) usleep(100000);
    if (!h) { setStatus("libPVZ2.so not loaded - mod disabled"); return nullptr; }
    void* s = nullptr;
    for (int i = 0; i < 100 && !(s = dlopen("libSnowie.so", RTLD_NOLOAD)); i++) usleep(100000);
    LOGI("libPVZ2=%p libSnowie=%p", h, s);
    sleep(3);

    FindCtx ctx{0, ""};
    dl_iterate_phdr(phdrCb, &ctx);
    if (!ctx.base) { setStatus("libPVZ2.so base not found - mod disabled"); return nullptr; }
    g_base = ctx.base;
    if (ctx.buildId != off::kBuildId) {
        setStatus("libPVZ2.so build-id mismatch (" + ctx.buildId + ") - hooks NOT installed");
        return nullptr;
    }

    hook(off::Board_Update, h_Board_Update, &o_Board_Update, "Board::Update");
    hook(off::Board_AddSun, h_Board_AddSun, &o_Board_AddSun, "Board::AddSun");
    hook(off::Board_SpendSun, h_Board_SpendSun, &o_Board_SpendSun, "Board::SpendSun");
    hook(off::Board_HasEnoughSun, h_Board_HasEnoughSun, &o_Board_HasEnoughSun, "Board::HasEnoughSun");
    hook(off::SeedPacket_GetCooldownDuration, h_SeedPacket_GetCooldownDuration,
         &o_SeedPacket_GetCooldownDuration, "SeedPacket::GetCooldownDuration");
    hook(off::SeedPacket_UpdateCooldown, h_SeedPacket_UpdateCooldown,
         &o_SeedPacket_UpdateCooldown, "SeedPacket::UpdateCooldown");
    hook(off::SeedPacket_UpdateAffordable, h_SeedPacket_UpdateAffordable,
         &o_SeedPacket_UpdateAffordable, "SeedPacket::UpdateAffordable");
    hook(off::Zombie_TakeDamage, h_Zombie_TakeDamage, &o_Zombie_TakeDamage, "Zombie::TakeDamage");
    hook(off::Zombie_Update, h_Zombie_Update, &o_Zombie_Update, "Zombie::Update");
    hook(off::Plant_TakeDamage, h_Plant_TakeDamage, &o_Plant_TakeDamage, "Plant::TakeDamage");
    hook(off::Plant_Update, h_Plant_Update, &o_Plant_Update, "Plant::Update");
    hook(off::PlayerInfo_AddCoins, h_PlayerInfo_AddCoins, &o_PlayerInfo_AddCoins, "PlayerInfo::AddCoins");
    hook(off::PlayerInfo_SpendGems, h_PlayerInfo_SpendGems, &o_PlayerInfo_SpendGems, "PlayerInfo::SpendGems");
    hook(off::PlayerInfo_SpendCoins, h_PlayerInfo_SpendCoins, &o_PlayerInfo_SpendCoins, "PlayerInfo::SpendCoins");
    hook(off::PlayerInfo_AddTickets, h_PlayerInfo_AddTickets, &o_PlayerInfo_AddTickets, "PlayerInfo::AddTickets");
    hook(off::Collectable_Update, h_Collectable_Update, &o_Collectable_Update, "Collectable::Update");
    // Called, not hooked:
    o_PlayerInfo_AddGems = reinterpret_cast<void (*)(void*, int, bool)>(A(off::PlayerInfo_AddGems));
    o_PlayerInfo_AddSprouts = reinterpret_cast<void (*)(void*, int)>(A(off::PlayerInfo_AddSprouts));

    g_hooksReady = true;
    char buf[160];
    snprintf(buf, sizeof(buf), "active: %d hooks, libPVZ2 @ %p%s", g_hooksInstalled.load(),
             reinterpret_cast<void*>(g_base), s ? ", chained after libSnowie" : "");
    setStatus(buf);
    return nullptr;
}

// --------------------------------------------------------------------------------------
// JNI
// --------------------------------------------------------------------------------------
static jobjectArray JNICALL nFeatures(JNIEnv* env, jclass) {
    const int n = sizeof(kFeatures) / sizeof(kFeatures[0]);
    jobjectArray arr = env->NewObjectArray(n, env->FindClass("java/lang/String"), nullptr);
    for (int i = 0; i < n; i++) {
        const Feature& f = kFeatures[i];
        char buf[256];
        snprintf(buf, sizeof(buf), "%c|%d|%s|%s|%d|%d|%d|%d", f.kind, f.id, f.category, f.label,
                 f.min, f.max, f.def, f.supported ? 1 : 0);
        jstring js = env->NewStringUTF(buf);
        env->SetObjectArrayElement(arr, i, js);
        env->DeleteLocalRef(js);
    }
    return arr;
}

static const Feature* findFeature(int id) {
    for (const auto& f : kFeatures) if (f.id == id) return &f;
    return nullptr;
}

static void JNICALL nSetValue(JNIEnv*, jclass, jint id, jint value) {
    const Feature* f = findFeature(id);
    if (!f || !f->supported) return;
    if (value < f->min) value = f->min;
    if (value > f->max) value = f->max;
    g_val[id].store(value);
}

static void JNICALL nTrigger(JNIEnv*, jclass, jint id) {
    const Feature* f = findFeature(id);
    if (!f || !f->supported || f->kind != 'B') return;
    g_pending[id].store(1);  // consumed by Board::Update on the game thread
}

static jstring JNICALL nStatus(JNIEnv* env, jclass) {
    pthread_mutex_lock(&g_statusLock);
    std::string s = g_status;
    pthread_mutex_unlock(&g_statusLock);
    return env->NewStringUTF(s.c_str());
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
    for (const auto& f : kFeatures) g_val[f.id].store(f.def);
    jclass cls = env->FindClass("com/altverz/mod/ModMenu");
    if (!cls) { env->ExceptionClear(); return JNI_ERR; }
    static const JNINativeMethod m[] = {
        {"nativeFeatures", "()[Ljava/lang/String;", reinterpret_cast<void*>(nFeatures)},
        {"nativeSetValue", "(II)V", reinterpret_cast<void*>(nSetValue)},
        {"nativeTrigger", "(I)V", reinterpret_cast<void*>(nTrigger)},
        {"nativeStatus", "()Ljava/lang/String;", reinterpret_cast<void*>(nStatus)},
    };
    if (env->RegisterNatives(cls, m, sizeof(m) / sizeof(m[0])) != 0) return JNI_ERR;
    pthread_t t;
    pthread_create(&t, nullptr, initThread, nullptr);
    pthread_detach(t);
    return JNI_VERSION_1_6;
}
