#include <pspkernel.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <psppower.h>
#include <pspdisplay.h>
#include <psprtc.h>
#include <stdio.h>
#include <string.h>

#include "types.h"
#include "rw_asset.h"
#include "vehicle.h"
#include "renderer.h"

PSP_MODULE_INFO("OpenWMMT2", 0, 0, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static int g_running = 1;

static int exit_callback(int arg1, int arg2, void *common) {
    (void)arg1; (void)arg2; (void)common;
    g_running = 0;
    return 0;
}

static int callback_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

static const car_spec_t kCars[] = {
    { "bnr32", "Skyline GT-R (BNR32)", "data/cars/bnr32_body.owm", "data/cars/bnr32_wheel.owm", 2.615f, 325.0f, 5 },
    { "s30",   "Fairlady Z (S30)",     "data/cars/s30_body.owm",   "data/cars/s30_wheel.owm",   2.305f, 330.0f, 5 },
    { "fd3s",  "RX-7 (FD3S)",          "data/cars/fd3s_body.owm",  "data/cars/fd3s_wheel.owm",  2.425f, 322.0f, 5 },
    { "z33",   "Fairlady Z (Z33)",     "data/cars/z33_body.owm",   "data/cars/z33_wheel.owm",   2.650f, 320.0f, 6 },
    { "bnr34", "Skyline GT-R (BNR34)", "data/cars/bnr34_body.owm", "data/cars/bnr34_wheel.owm", 2.665f, 335.0f, 6 },
};
#define NUM_CARS ((int)(sizeof(kCars) / sizeof(kCars[0])))

static const char *kStages[] = {
    "data/stage/area01.ows",
    "data/stage/area02.ows",
    "data/stage/area03.ows",
};
#define NUM_STAGES ((int)(sizeof(kStages) / sizeof(kStages[0])))

static void load_car_assets(int idx, owm_mesh_t *body, owm_mesh_t *wheel) {
    owm_free(body);
    owm_free(wheel);
    owm_load(kCars[idx].body_path, body);
    owm_load(kCars[idx].wheel_path, wheel);
    sceKernelDcacheWritebackAll();
}

static void load_stage_asset(int idx, ows_stage_t *stage) {
    ows_free(stage);
    ows_load(kStages[idx], stage);
    sceKernelDcacheWritebackAll();
}

int main(void) {
    scePowerSetClockFrequency(333, 333, 166);
    setup_callbacks();

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    int car_idx = 0;
    int stage_idx = 0;
    owm_mesh_t car_body;
    owm_mesh_t car_wheel;
    ows_stage_t stage;
    memset(&car_body, 0, sizeof(car_body));
    memset(&car_wheel, 0, sizeof(car_wheel));
    memset(&stage, 0, sizeof(stage));

    load_car_assets(car_idx, &car_body, &car_wheel);
    load_stage_asset(stage_idx, &stage);

    /* If no real converted assets are present, show clear asset instructions (NO fake road or box cars) */
    if (!car_body.loaded && !stage.loaded) {
        pspDebugScreenInit();
        pspDebugScreenPrintf("OpenWMMT2-PSP v0.1 (Clean-Room Engine)\n");
        pspDebugScreenPrintf("-------------------------------------\n\n");
        pspDebugScreenPrintf("No converted WMMT2 assets found in ./data/\n\n");
        pspDebugScreenPrintf("Expected files next to EBOOT.PBP:\n");
        pspDebugScreenPrintf("  data/cars/bnr32_body.owm\n");
        pspDebugScreenPrintf("  data/cars/bnr32_wheel.owm\n");
        pspDebugScreenPrintf("  data/stage/area01.ows\n\n");
        pspDebugScreenPrintf("Run convert_wmmt2_all.ps1 on your own WMMT2 dump\n");
        pspDebugScreenPrintf("and copy PSP_DATA\\data\\ next to EBOOT.PBP.\n\n");
        pspDebugScreenPrintf("Press START or HOME to exit.\n");
        while (g_running) {
            SceCtrlData pad;
            sceCtrlReadBufferPositive(&pad, 1);
            if (pad.Buttons & PSP_CTRL_START) break;
            sceDisplayWaitVblankStart();
        }
        sceKernelExitGame();
        return 0;
    }

    game_state_t gs;
    memset(&gs, 0, sizeof(gs));
    vehicle_reset(&gs, &stage);

    renderer_init();

    SceCtrlData pad, prev_pad;
    memset(&pad, 0, sizeof(pad));
    memset(&prev_pad, 0, sizeof(prev_pad));

    uint64_t last_tick = 0;
    uint32_t tick_res = sceRtcGetTickResolution();
    sceRtcGetCurrentTick(&last_tick);

    while (g_running) {
        prev_pad = pad;
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~prev_pad.Buttons;

        if (pressed & PSP_CTRL_LTRIGGER) {
            car_idx = (car_idx + NUM_CARS - 1) % NUM_CARS;
            load_car_assets(car_idx, &car_body, &car_wheel);
        }
        if (pressed & PSP_CTRL_RTRIGGER && !gs.free_cam) {
            car_idx = (car_idx + 1) % NUM_CARS;
            load_car_assets(car_idx, &car_body, &car_wheel);
        }
        if (pressed & PSP_CTRL_SELECT) {
            int next_stage = (stage_idx + 1) % NUM_STAGES;
            ows_stage_t test;
            if (ows_load(kStages[next_stage], &test)) {
                ows_free(&stage);
                stage = test;
                stage_idx = next_stage;
                sceKernelDcacheWritebackAll();
                vehicle_reset(&gs, &stage);
            }
        }

        uint64_t now_tick = 0;
        sceRtcGetCurrentTick(&now_tick);
        float dt = (float)(now_tick - last_tick) / (float)tick_res;
        last_tick = now_tick;
        if (dt <= 0.0f || dt > 0.08f) dt = 1.0f / 60.0f;

        vehicle_update(&gs, &kCars[car_idx], &stage, &pad, &prev_pad, dt);

        renderer_begin_frame(&gs);
        renderer_draw_stage(&stage, &gs);
        renderer_draw_car(&car_body, &car_wheel, &gs);
        renderer_end_frame();
    }

    renderer_shutdown();
    owm_free(&car_body);
    owm_free(&car_wheel);
    ows_free(&stage);
    sceKernelExitGame();
    return 0;
}
