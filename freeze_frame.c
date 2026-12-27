/* AppRecipes.FreezeFrame.asi: a key that freezes GTA San Andreas 1.0 US while the picture keeps being drawn, so that
 * graphics settings can be compared on one scene.
 *
 * The game has a pause flag, CTimer::m_CodePause, that stops the world, the clock and the sounds without opening the
 * menu. Proper Shaders shows its last frame again while the flag is set, or while the time step is close to 0, and then
 * a changed setting would not be visible. So in each frozen frame we set the flag before the game updates its timer,
 * and clear it, with a small time step, after the lights are set for the time of day and before the scene is drawn.
 * Proper Ragdoll moves the bodies from its hook on the call that sets those lights, unless the flag is set, so we clear
 * the flag only when that call has returned.
 *
 * The lights are added again in every frame, and the ones added by code that stops with the world would go out. We
 * record the lights of each frame, and in a freeze we add the ones that stopped. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "plugin_log.h"
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* GTA SA 1.0 US. */
#define TIMER_UPDATE_CALL 0x53E968u  /* in Idle: call CTimer::Update */
#define TIMER_UPDATE 0x561B10u
#define DAY_LIGHTS_CALL 0x53E997u    /* in Idle, after CGame::Process: call SetLightsWithTimeOfDayColour, cdecl */
#define CODE_PAUSE 0xB7CB48u         /* CTimer::m_CodePause (bool) */
#define TIME_STEP 0xB7CB5Cu          /* CTimer::ms_fTimeStep (float) */
#define MENU_ACTIVE 0xBA67A4u        /* FrontEndMenuManager.m_bMenuActive (bool) */
#define PLAYER_PED 0xB6F5F0u         /* FindPlayerPed(0), NULL before a game is loaded */
#define ADD_LIGHT 0x7000E0u          /* CPointLights::AddLight, cdecl */

#define DRAWING_TIME_STEP 0.01f /* above the limit under which Proper Shaders repeats its last frame */

typedef void (*TimerUpdate)(void);
typedef void (*DayLights)(void *world);

/* The arguments of CPointLights::AddLight, as they are on the stack. */
typedef struct {
    int type;
    float position[3], direction[3], range, red, green, blue;
    int fog, extra;
    void *entity;
} Light;
typedef void (*AddLight)(Light light);

#define MAX_LIGHTS 512
typedef struct {
    int count;
    struct {
        Light light;
        void *caller;
    } items[MAX_LIGHTS];
} Lights;

static TimerUpdate g_timer_update;
static DayLights g_day_lights;
static AddLight g_add_light;
static int g_key;
static int g_key_was_down;
static int g_frozen;
static int g_paused_by_us;
static int g_frozen_frames;     /* frames drawn since the freeze began */
static Lights g_lights;         /* added in the current frame */
static Lights g_running_lights; /* added in the last frame before the freeze */
static Lights g_stopped_lights; /* the ones of g_running_lights that were not added in the first frozen frame */
static char g_log[MAX_PATH];

static void log_line(const char *format, ...) {
    va_list args;
    va_start(args, format);
    plugin_log_v(g_log, format, args);
    va_end(args);
}

/* Replace the target of the call instruction at `at`. Returns the old target, or NULL if there is no call there. */
static void *replace_call(uintptr_t at, void *target) {
    unsigned char *code = (unsigned char *)at;
    if (code[0] != 0xE8) return NULL;
    int32_t *offset = (int32_t *)(code + 1);
    void *old_target = code + 5 + *offset;
    DWORD protection;
    if (!VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &protection)) return NULL;
    *offset = (int32_t)((unsigned char *)target - (code + 5));
    VirtualProtect(code, 5, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
    return old_target;
}

static void __cdecl add_light_hook(Light light) {
    if (g_lights.count < MAX_LIGHTS) {
        g_lights.items[g_lights.count].light = light;
        g_lights.items[g_lights.count].caller = __builtin_return_address(0);
        g_lights.count++;
    }
    g_add_light(light);
}

/* Proper Shaders replaces the start of AddLight with a jump to its own version. We put our function in between. */
static void hook_add_light(void) {
    unsigned char *code = (unsigned char *)ADD_LIGHT;
    if (g_add_light || code[0] != 0xE9) return;
    int32_t *offset = (int32_t *)(code + 1);
    DWORD protection;
    if (!VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &protection)) return;
    g_add_light = (AddLight)(void *)(code + 5 + *offset);
    *offset = (int32_t)((unsigned char *)(void *)add_light_hook - (code + 5));
    VirtualProtect(code, 5, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), code, 5);
    log_line("Recording the lights.");
}

static int same_light(const Light *a, const Light *b) {
    if ((a->type & 0xFF) != (b->type & 0xFF) || a->entity != b->entity) return 0;
    float distance = 0;
    for (int i = 0; i < 3; i++) distance += (a->position[i] - b->position[i]) * (a->position[i] - b->position[i]);
    return distance < 1.0f;
}

static void log_light(const char *what, const Light *l, void *caller) {
    char module[MAX_PATH] = "?";
    HMODULE m = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)caller, &m))
        GetModuleFileNameA(m, module, sizeof module);
    const char *name = strrchr(module, '\\');
    log_line("%s light: type %d at %.1f %.1f %.1f, range %.1f, colour %.2f %.2f %.2f, entity %p, added by %s+0x%X", what,
             l->type & 0xFF, l->position[0], l->position[1], l->position[2], l->range, l->red, l->green, l->blue, l->entity,
             name ? name + 1 : module, (unsigned)((uintptr_t)caller - (uintptr_t)m));
}

/* At the start of a frame: take stock of the lights of the frame before. */
static void finish_lights(void) {
    if (!g_frozen_frames) {
        g_running_lights = g_lights;
    } else if (g_frozen_frames == 1) {
        g_stopped_lights.count = 0;
        for (int i = 0; i < g_running_lights.count; i++) {
            int found = 0;
            for (int j = 0; j < g_lights.count && !found; j++)
                found = same_light(&g_running_lights.items[i].light, &g_lights.items[j].light);
            if (!found) g_stopped_lights.items[g_stopped_lights.count++] = g_running_lights.items[i];
        }
        log_line("Lights: %d before the freeze, %d in the first frozen frame, %d stopped and are added again.",
                 g_running_lights.count, g_lights.count, g_stopped_lights.count);
        for (int i = 0; i < g_running_lights.count; i++)
            log_light("Before:", &g_running_lights.items[i].light, g_running_lights.items[i].caller);
        for (int i = 0; i < g_stopped_lights.count; i++)
            log_light("Stopped:", &g_stopped_lights.items[i].light, g_stopped_lights.items[i].caller);
    }
    g_lights.count = 0;
}

static int game_has_focus(void) {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

static void read_key(void) {
    int down = game_has_focus() && (GetAsyncKeyState(g_key) & 0x8000) != 0;
    int pressed = down && !g_key_was_down;
    g_key_was_down = down;
    int in_game = *(void *volatile *)PLAYER_PED != NULL && !*(volatile unsigned char *)MENU_ACTIVE;
    if (!in_game) {
        g_frozen = 0;
    } else if (pressed) {
        g_frozen = !g_frozen;
        log_line(g_frozen ? "Frozen." : "Running.");
    }
}

static void day_lights_hook(void *world) {
    g_day_lights(world);
    if (!g_paused_by_us) return;
    g_paused_by_us = 0;
    *(volatile unsigned char *)CODE_PAUSE = 0;
    *(volatile float *)TIME_STEP = DRAWING_TIME_STEP;
    /* The game empties its list of lights just before CGame::Process, so we add to the list of this frame. */
    for (int i = 0; g_frozen_frames > 1 && i < g_stopped_lights.count; i++) g_add_light(g_stopped_lights.items[i].light);
}

static void timer_update_hook(void) {
    /* We replace the second call on the first frame, when the other mods have placed their own hooks. */
    static int tried;
    if (!tried) {
        tried = 1;
        g_day_lights = (DayLights)replace_call(DAY_LIGHTS_CALL, (void *)day_lights_hook);
        log_line(g_day_lights ? "On." : "The call to SetLightsWithTimeOfDayColour is not where we expect it: off.");
    }
    if (g_day_lights) {
        hook_add_light();
        finish_lights();
        read_key();
        volatile unsigned char *code_pause = (volatile unsigned char *)CODE_PAUSE;
        if (g_frozen && !*code_pause) {
            *code_pause = 1;
            g_paused_by_us = 1;
        }
        g_frozen_frames = g_paused_by_us ? g_frozen_frames + 1 : 0;
    }
    g_timer_update();
}

static void install(HINSTANCE self) {
    char ini[MAX_PATH], path[MAX_PATH];
    DWORD n = GetModuleFileNameA(self, path, MAX_PATH);
    while (n > 0 && path[n - 1] != '\\') n--;
    path[n] = 0;
    snprintf(g_log, sizeof g_log, "%sAppRecipes.FreezeFrame.log", path);
    snprintf(ini, sizeof ini, "%sAppRecipes.FreezeFrame.ini", path);
    g_key = (int)GetPrivateProfileIntA("FreezeFrame", "Key", VK_F6, ini);

    const unsigned char *call = (const unsigned char *)TIMER_UPDATE_CALL;
    if (call[0] != 0xE8 || (uintptr_t)(call + 5) + *(const int32_t *)(call + 1) != TIMER_UPDATE) {
        log_line("The call to CTimer::Update is not where we expect it: off.");
        return;
    }
    g_timer_update = (TimerUpdate)TIMER_UPDATE;
    replace_call(TIMER_UPDATE_CALL, (void *)timer_update_hook);
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        install(self);
    }
    return TRUE;
}
