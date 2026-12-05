/*
 * DEKI FOOTBALL STREET
 * Point d'entree PSP : callbacks systeme, boucle de jeu, mesure du framerate.
 */
#include <pspkernel.h>
#include <psprtc.h>
#include "config.h"
#include "input.h"
#include "audio.h"
#include "render.h"
#include "ui.h"

PSP_MODULE_INFO("DekiFootballStreet", 0, 0, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);

static volatile int running = 1;

static int exit_callback(int arg1, int arg2, void *common)
{
    (void)arg1; (void)arg2; (void)common;
    running = 0;
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void)
{
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

int main(int argc, char *argv[])
{
    (void)argc; (void)argv;
    setup_callbacks();
    input_init();
    render_init();

    u64 tick_prev, tick_now;
    u32 tick_res = sceRtcGetTickResolution();
    sceRtcGetCurrentTick(&tick_prev);
    audio_init((unsigned int)tick_prev);
    ui_init((unsigned int)tick_prev);
    {
        /* date locale : defis du jour */
        ScePspDateTime t;
        if (sceRtcGetCurrentClockLocalTime(&t) >= 0) ui_set_date(t.year, t.month, t.day);
    }

    float fps = 60.0f, fps_acc = 0.0f;
    int fps_frames = 0;

    while (running) {
        sceRtcGetCurrentTick(&tick_now);
        float dt = (float)(tick_now - tick_prev) / (float)tick_res;
        tick_prev = tick_now;
        if (dt > 0.05f) dt = 0.05f;      /* evite les sauts apres une pause systeme */
        if (dt <= 0.0f) dt = 1.0f / 60.0f;

        fps_acc += dt;
        fps_frames++;
        if (fps_acc >= 0.5f) {
            fps = fps_frames / fps_acc;
            fps_acc = 0.0f;
            fps_frames = 0;
        }

        InputState in;
        input_poll(&in);
        ui_update(&in, dt);
        ui_draw(dt, fps);
    }

    audio_shutdown();
    render_shutdown();
    sceKernelExitGame();
    return 0;
}
