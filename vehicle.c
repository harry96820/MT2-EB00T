#include "vehicle.h"
#include "rw_asset.h"
#include <math.h>

#define PI_F 3.14159265f

static float read_stick_axis(unsigned char raw) {
    float v = ((float)raw - 128.0f) / 128.0f;
    if (fabsf(v) < 0.14f) return 0.0f;
    return v;
}

void vehicle_reset(game_state_t *gs, const ows_stage_t *stage) {
    if (stage && stage->loaded) {
        gs->pos.x = stage->spawn_x;
        gs->pos.y = stage->spawn_y + 0.2f;
        gs->pos.z = stage->spawn_z;
    } else {
        gs->pos.x = 0.0f;
        gs->pos.y = 0.0f;
        gs->pos.z = 0.0f;
    }
    gs->yaw        = 0.0f;
    gs->speed      = 0.0f;
    gs->steer      = 0.0f;
    gs->slip_angle = 0.0f;
    gs->gear       = 1;
    gs->rpm        = 0.15f;
    gs->on_ground  = 1;

    gs->cam_pos.x  = gs->pos.x;
    gs->cam_pos.y  = gs->pos.y + 4.5f;
    gs->cam_pos.z  = gs->pos.z - 11.0f;
    gs->cam_yaw    = gs->yaw;
    gs->cam_pitch  = -0.15f;
}

void vehicle_update(game_state_t *gs, const car_spec_t *car, const ows_stage_t *stage,
                    const SceCtrlData *pad, const SceCtrlData *prev_pad, float dt) {
    unsigned int pressed = pad->Buttons & ~prev_pad->Buttons;

    /* Square toggles between driving on the real stage and free-fly stage inspection */
    if (pressed & PSP_CTRL_SQUARE) {
        gs->free_cam = !gs->free_cam;
        if (gs->free_cam) {
            gs->cam_pos.x = gs->pos.x - sinf(gs->yaw) * 14.0f;
            gs->cam_pos.y = gs->pos.y + 10.0f;
            gs->cam_pos.z = gs->pos.z - cosf(gs->yaw) * 14.0f;
            gs->cam_yaw   = gs->yaw;
            gs->cam_pitch = -0.25f;
        }
    }

    /* Triangle resets back to stage spawn point */
    if (pressed & PSP_CTRL_TRIANGLE) {
        vehicle_reset(gs, stage);
        return;
    }

    float stick_x = read_stick_axis(pad->Lx);
    float stick_y = read_stick_axis(pad->Ly);

    if (gs->free_cam) {
        /* Free-fly camera to inspect the entire WMMT2 RenderWare stage */
        float turn = 0.0f;
        if (pad->Buttons & PSP_CTRL_LEFT)  turn -= 1.0f;
        if (pad->Buttons & PSP_CTRL_RIGHT) turn += 1.0f;
        gs->cam_yaw   += (stick_x * 1.9f + turn * 1.5f) * dt;
        gs->cam_pitch -= stick_y * 1.2f * dt;
        if (gs->cam_pitch > 1.2f)  gs->cam_pitch = 1.2f;
        if (gs->cam_pitch < -1.2f) gs->cam_pitch = -1.2f;

        float fly_spd = (pad->Buttons & PSP_CTRL_RTRIGGER) ? 140.0f : 42.0f;
        float fx = sinf(gs->cam_yaw) * cosf(gs->cam_pitch);
        float fy = sinf(gs->cam_pitch);
        float fz = cosf(gs->cam_yaw) * cosf(gs->cam_pitch);

        if (pad->Buttons & PSP_CTRL_CROSS) {
            gs->cam_pos.x += fx * fly_spd * dt;
            gs->cam_pos.y += fy * fly_spd * dt;
            gs->cam_pos.z += fz * fly_spd * dt;
        }
        if (pad->Buttons & PSP_CTRL_CIRCLE) {
            gs->cam_pos.x -= fx * fly_spd * dt;
            gs->cam_pos.y -= fy * fly_spd * dt;
            gs->cam_pos.z -= fz * fly_spd * dt;
        }
        if (pad->Buttons & PSP_CTRL_UP)   gs->cam_pos.y += fly_spd * 0.7f * dt;
        if (pad->Buttons & PSP_CTRL_DOWN) gs->cam_pos.y -= fly_spd * 0.7f * dt;
        return;
    }

    /* Drive mode */
    float steer_in = stick_x;
    if (pad->Buttons & PSP_CTRL_LEFT)  steer_in = -1.0f;
    if (pad->Buttons & PSP_CTRL_RIGHT) steer_in =  1.0f;
    gs->steer += (steer_in - gs->steer) * (dt * 8.0f);

    float max_ms = car->max_speed_kmh / 3.6f;
    int gas   = (pad->Buttons & PSP_CTRL_CROSS) != 0;
    int brake = (pad->Buttons & PSP_CTRL_CIRCLE) != 0;

    if (gas) {
        float ratio = fabsf(gs->speed) / max_ms;
        float accel = 16.5f * (1.0f - 0.65f * ratio);
        if (accel < 3.0f) accel = 3.0f;
        gs->speed += accel * dt;
    } else if (brake) {
        if (gs->speed > 1.0f) gs->speed -= 28.0f * dt;
        else gs->speed -= 10.0f * dt;
    } else {
        /* Natural engine braking + aero drag */
        float drag = 4.2f + 0.0028f * gs->speed * fabsf(gs->speed);
        if (gs->speed > 0.0f) {
            gs->speed -= drag * dt;
            if (gs->speed < 0.0f) gs->speed = 0.0f;
        } else if (gs->speed < 0.0f) {
            gs->speed += drag * dt;
            if (gs->speed > 0.0f) gs->speed = 0.0f;
        }
    }

    if (gs->speed > max_ms) gs->speed = max_ms;
    if (gs->speed < -14.0f) gs->speed = -14.0f;

    /* Speed-sensitive arcade steering */
    float spd_fac = fabsf(gs->speed) / 28.0f;
    if (spd_fac > 1.0f) spd_fac = 1.0f;
    float dir = (gs->speed >= -0.1f) ? 1.0f : -1.0f;
    float yaw_rate = gs->steer * (1.35f - 0.55f * (fabsf(gs->speed) / max_ms)) * spd_fac * dir;
    gs->yaw += yaw_rate * dt;

    float target_slip = -gs->steer * spd_fac * 0.14f;
    gs->slip_angle += (target_slip - gs->slip_angle) * (dt * 7.0f);

    float move_yaw = gs->yaw + gs->slip_angle;
    float nx = gs->pos.x + sinf(move_yaw) * gs->speed * dt;
    float nz = gs->pos.z + cosf(move_yaw) * gs->speed * dt;

    float ground_y = gs->pos.y;
    if (ows_sample_ground(stage, nx, gs->pos.y, nz, &ground_y)) {
        gs->pos.x = nx;
        gs->pos.z = nz;
        gs->pos.y += (ground_y - gs->pos.y) * (dt * 18.0f);
        gs->on_ground = 1;
    } else {
        gs->pos.x = nx;
        gs->pos.z = nz;
        gs->on_ground = 0;
    }

    /* Automatic gear calculation */
    float kmh = fabsf(gs->speed) * 3.6f;
    float gear_span = car->max_speed_kmh / (float)car->gears;
    int g = (int)(kmh / gear_span) + 1;
    if (g < 1) g = 1;
    if (g > car->gears) g = car->gears;
    gs->gear = g;
    gs->rpm = 0.22f + 0.78f * fmodf(kmh, gear_span) / gear_span;
    if (gs->gear == car->gears && kmh >= car->max_speed_kmh - 2.0f) gs->rpm = 0.96f;

    /* Smooth chase camera */
    float cam_dist = 7.4f + (fabsf(gs->speed) / max_ms) * 1.4f;
    float target_cx = gs->pos.x - sinf(gs->yaw) * cam_dist;
    float target_cy = gs->pos.y + 2.65f;
    float target_cz = gs->pos.z - cosf(gs->yaw) * cam_dist;
    float k = dt * 8.5f;
    if (k > 1.0f) k = 1.0f;
    gs->cam_pos.x += (target_cx - gs->cam_pos.x) * k;
    gs->cam_pos.y += (target_cy - gs->cam_pos.y) * k;
    gs->cam_pos.z += (target_cz - gs->cam_pos.z) * k;
    gs->cam_yaw = gs->yaw;
}
