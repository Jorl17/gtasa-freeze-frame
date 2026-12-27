/* Runs the add-on against the game's own bytes of the frame loop, with stand-ins for the functions it calls. Build with
 * the image base 0x400000, so that g_space covers the addresses of the game. Argument: the path of gta_sa.exe. */
#include <windows.h>
static int g_test_key;
static SHORT test_key(int key) { return key == VK_F6 && g_test_key ? (SHORT)0x8000 : 0; }
static HWND test_window(void) { return NULL; }
static DWORD test_window_process(HWND w, DWORD *p) { (void)w; *p = GetCurrentProcessId(); return 1; }
#define GetAsyncKeyState test_key
#define GetForegroundWindow test_window
#define GetWindowThreadProcessId test_window_process
#include "freeze_frame.c"

static unsigned char g_space[0x900000];
static int g_pause_in_timer, g_pause_in_process, g_pause_in_audio, g_pause_in_ragdolls, g_failures;
#define PAUSE (*(volatile unsigned char *)CODE_PAUSE)
#define STEP (*(volatile float *)TIME_STEP)
static void timer(void) { g_pause_in_timer = PAUSE; STEP = PAUSE ? 0.0f : 0.83f; }
static int g_light_calls, g_script_light_calls;
static void add_light(Light l) { g_light_calls++; g_script_light_calls += l.range == 7.0f; }
static void draw_light(float x, float range) {
    Light l = {0, {x, 2, 3}, {0, 0, 1}, range, 1, 0.5f, 0.25f, 0, 1, NULL};
    ((AddLight)ADD_LIGHT)(l);
}
/* One light that is added with the world, and stops in a freeze. */
static void process(void) { g_pause_in_process = PAUSE; if (!PAUSE) draw_light(10, 7); }
static void __fastcall audio(void *engine) { g_pause_in_audio = PAUSE; if ((uintptr_t)engine != 0xB6BC90) g_failures++; }
/* Proper Ragdoll moves the bodies from the call that sets the lights for the time of day, unless the game is paused. */
static void ragdolls(void *world) { g_pause_in_ragdolls = PAUSE; if (world != (void *)0x1234) g_failures++; }
static void nothing(void) {}
static void jump_to(uintptr_t at, void *f) { unsigned char *c = (unsigned char *)at; c[0] = 0xE9; *(int32_t *)(c + 1) = (int32_t)((unsigned char *)f - (c + 5)); }
static void check_lights(const char *what, int calls, int script_calls) {
    g_light_calls = g_script_light_calls = 0;
    ((void (*)(void))0x53E968)();
    draw_light(50, 20);
    int ok = g_light_calls == calls && g_script_light_calls == script_calls;
    printf("%s  %s (%d lights, %d of the world)\n", ok ? "ok  " : "FAIL", what, g_light_calls, g_script_light_calls);
    if (!ok) g_failures++;
}
static void check(const char *what, int paused, int pause_when_drawing) {
    ((void (*)(void))0x53E968)();
    draw_light(50, 20); /* one that is added when the scene is drawn */
    int ok = g_pause_in_timer == paused && g_pause_in_process == paused && g_pause_in_audio == paused &&
             g_pause_in_ragdolls == paused &&
             PAUSE == pause_when_drawing && (pause_when_drawing || STEP > 0.001f);
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) g_failures++;
}
int main(int argc, char **argv) {
    uintptr_t from = (uintptr_t)g_space, to = from + sizeof g_space;
    if (argc < 2 || from > 0x53E000 || to < 0xC17040) { printf("bad layout %p\n", (void *)from); return 2; }
    DWORD old;
    VirtualProtect(g_space, sizeof g_space, PAGE_EXECUTE_READWRITE, &old);
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    fseek(f, 0x13dd68, SEEK_SET); /* where the code at 0x53E968 is in the file */
    if (fread((void *)0x53E968, 1, 0x34, f) != 0x34) return 2;
    fclose(f);
    *(unsigned char *)0x53E99C = 0x59; /* pop ecx, to remove the argument, and ret */
    *(unsigned char *)0x53E99D = 0xC3;
    *(void **)0xC17038 = (void *)0x1234;
    jump_to(0x561B10, timer); jump_to(0x727350, nothing); jump_to(0x719800, nothing);
    jump_to(ADD_LIGHT, add_light); jump_to(0x53BEE0, process); jump_to(0x507750, audio);
    jump_to(0x7354E0, ragdolls);
    install(GetModuleHandleA(NULL));
    void *volatile *player = (void *volatile *)PLAYER_PED;
    volatile unsigned char *menu = (volatile unsigned char *)MENU_ACTIVE;
    g_test_key = 1; check("key before a game is loaded does nothing", 0, 0);
    g_test_key = 0; *player = g_space; check("runs", 0, 0);
    g_test_key = 1; check("key freezes, and the scene is drawn unpaused", 1, 0);
    check("holding the key does not toggle again", 1, 0);
    g_test_key = 0; for (int i = 0; i < 1000; i++) ((void (*)(void))0x53E968)();
    check("stays frozen after 1000 frames", 1, 0);
    g_test_key = 1; check("key again: runs", 0, 0);
    g_test_key = 0; check("keeps running", 0, 0);
    g_test_key = 1; check("freezes a second time", 1, 0);
    g_test_key = 0; *menu = 1; check("the menu ends the freeze", 0, 0);
    *menu = 0; check("runs after the menu", 0, 0);
    check_lights("lights while running", 2, 1);
    g_test_key = 1; check_lights("first frozen frame: the light of the world stops", 1, 0);
    g_test_key = 0; check_lights("second frozen frame: it is added again", 2, 1);
    check_lights("third frozen frame: once, not more", 2, 1);
    g_test_key = 1; check_lights("running again: only the game adds it", 2, 1);
    g_test_key = 0; check_lights("still running", 2, 1);
    PAUSE = 1; check("a pause set by the game is left alone", 1, 1);
    printf("%d failures\n", g_failures);
    return g_failures != 0;
}
