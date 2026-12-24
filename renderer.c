#include "renderer.h"
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <math.h>

#define BUF_WIDTH  512
#define SCR_WIDTH  480
#define SCR_HEIGHT 272
#define MAX_DRAW_DIST_SQ (220.0f * 220.0f)

static unsigned int __attribute__((aligned(16))) g_list[262144];
static void *g_fbp0 = (void *)0;
static void *g_fbp1 = (void *)(BUF_WIDTH * SCR_HEIGHT * 4);
static void *g_zbp  = (void *)(BUF_WIDTH * SCR_HEIGHT * 4 * 2);

void renderer_init(void) {
    sceGuInit();
    sceGuStart(GU_DIRECT, g_list);

    sceGuDrawBuffer(GU_PSM_8888, g_fbp0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, g_fbp1, BUF_WIDTH);
    sceGuDepthBuffer(g_zbp, BUF_WIDTH);

    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuFrontFace(GU_CW);
    sceGuShadeModel(GU_SMOOTH);
    sceGuDisable(GU_CULL_FACE); /* Two-sided for converted arcade strips */
    sceGuDisable(GU_TEXTURE_2D);

    /* Night Tokyo expressway atmosphere */
    sceGuFog(55.0f, 220.0f, 0x00181210);
    sceGuEnable(GU_FOG);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void renderer_shutdown(void) {
    sceGuTerm();
}

void renderer_begin_frame(const game_state_t *gs) {
    sceGuStart(GU_DIRECT, g_list);

    sceGuClearColor(0x00181210);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(62.0f, 16.0f / 9.0f, 0.5f, 360.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();

    ScePspFVector3 eye = { gs->cam_pos.x, gs->cam_pos.y, gs->cam_pos.z };
    ScePspFVector3 target;
    ScePspFVector3 up = { 0.0f, 1.0f, 0.0f };

    if (gs->free_cam) {
        target.x = eye.x + sinf(gs->cam_yaw) * cosf(gs->cam_pitch) * 10.0f;
        target.y = eye.y + sinf(gs->cam_pitch) * 10.0f;
        target.z = eye.z + cosf(gs->cam_yaw) * cosf(gs->cam_pitch) * 10.0f;
    } else {
        target.x = gs->pos.x + sinf(gs->yaw) * 6.0f;
        target.y = gs->pos.y + 1.15f;
        target.z = gs->pos.z + cosf(gs->yaw) * 6.0f;
    }

    sceGumLookAt(&eye, &target, &up);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
}

static int chunk_in_range(const ows_chunk_hdr_t *ch, float cx, float cz) {
    float dx = 0.0f, dz = 0.0f;
    if (cx < ch->min_x) dx = ch->min_x - cx;
    else if (cx > ch->max_x) dx = cx - ch->max_x;
    if (cz < ch->min_z) dz = ch->min_z - cz;
    else if (cz > ch->max_z) dz = cz - ch->max_z;
    return (dx * dx + dz * dz) <= MAX_DRAW_DIST_SQ;
}

int renderer_draw_stage(const ows_stage_t *stage, const game_state_t *gs) {
    if (!stage || !stage->loaded) return 0;

    int drawn_tris = 0;
    sceGumLoadIdentity();

    for (uint32_t c = 0; c < stage->chunk_count; c++) {
        const ows_chunk_hdr_t *ch = &stage->chunks[c];
        if (!chunk_in_range(ch, gs->cam_pos.x, gs->cam_pos.z)) continue;
        if (ch->vert_count == 0) continue;

        sceGumDrawArray(GU_TRIANGLES,
                        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        (int)ch->vert_count, NULL,
                        &stage->verts[ch->vert_offset]);
        drawn_tris += (int)(ch->vert_count / 3);
    }
    return drawn_tris;
}

static void draw_mesh_at(const owm_mesh_t *m, float tx, float ty, float tz, float yaw, float roll) {
    if (!m || !m->loaded || m->vert_count == 0) return;
    ScePspFVector3 p = { tx, ty, tz };
    sceGumLoadIdentity();
    sceGumTranslate(&p);
    sceGumRotateY(yaw);
    if (fabsf(roll) > 0.001f) sceGumRotateZ(roll);
    sceGumDrawArray(GU_TRIANGLES,
                    GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    (int)m->vert_count, NULL, m->verts);
}

void renderer_draw_car(const owm_mesh_t *body, const owm_mesh_t *wheel, const game_state_t *gs) {
    float body_roll = -gs->steer * (gs->speed * 0.0014f);
    draw_mesh_at(body, gs->pos.x, gs->pos.y, gs->pos.z, gs->yaw, body_roll);

    if (wheel && wheel->loaded) {
        /* 4 wheel positions relative to car origin */
        static const float wx[4] = { -0.82f, 0.82f, -0.82f, 0.82f };
        static const float wz[4] = {  1.30f, 1.30f, -1.28f, -1.28f };
        float cy = cosf(gs->yaw), sy = sinf(gs->yaw);
        for (int i = 0; i < 4; i++) {
            float px = gs->pos.x + wx[i] * cy + wz[i] * sy;
            float pz = gs->pos.z - wx[i] * sy + wz[i] * cy;
            float wyaw = gs->yaw + (i < 2 ? gs->steer * 0.35f : 0.0f);
            draw_mesh_at(wheel, px, gs->pos.y + 0.32f, pz, wyaw, 0.0f);
        }
    }
}

void renderer_end_frame(void) {
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}
