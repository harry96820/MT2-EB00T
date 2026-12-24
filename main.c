/*
 * OpenWMMT-PSP — Native PSP Engine (Asset-Free)
 *
 * This executable contains ZERO copyrighted game data.
 * It loads user-converted binary meshes (.bzm) at runtime from:
 *   data/cars/s30.bzm
 *   data/cars/fd3s.bzm
 *   data/cars/bnr32.bzm
 *   data/cars/z33.bzm
 *   data/cars/traffic.bzm
 * placed next to EBOOT.PBP inside your PSP/GAME/OpenWMMT/ folder.
 *
 * Controls:
 *   Analog Nub / D-Pad L/R : Steer (or switch car/track on Title)
 *   Cross (X)              : Throttle / Start Race
 *   Square                 : Brake
 *   Select                 : Switch Track (C1 / New Belt Line) on Title
 *   Start                  : Start / Return to Title
 */

#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <psppower.h>
#include <pspiofilemgr.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

PSP_MODULE_INFO("OpenWMMT", 0, 0, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define BUF_WIDTH  512
#define SCR_WIDTH  480
#define SCR_HEIGHT 272
#define PI_F       3.14159265f

#define BZM_MAGIC  0x314D5A42u /* "BZM1" little-endian */
#define MAX_BZM_VERTS 18000

static unsigned int __attribute__((aligned(16))) gu_list[262144];

/* Exit callback */
static int running = 1;
int exit_callback(int arg1, int arg2, void *common) { running = 0; return 0; }
int callback_thread(SceSize args, void *argp) {
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}
void setup_callbacks(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

/* Vertex formats */
typedef struct {
    unsigned int color;
    float x, y, z;
} ColorVertex;

typedef struct {
    unsigned int color;
    short x, y, z;
} Vert2D;

typedef struct {
    ColorVertex *verts;
    int vert_count;
    int loaded;
    char name[24];
} BzmMesh;

static inline unsigned int rgb_abgr(int r, int g, int b, int a) {
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    if (a < 0) a = 0; if (a > 255) a = 255;
    return ((unsigned int)a << 24) |
           ((unsigned int)b << 16) |
           ((unsigned int)g << 8)  |
           ((unsigned int)r);
}

/* ==================== RUNTIME .BZM LOADER ==================== */
/*
 * .bzm binary format (little-endian):
 *   Offset 0 : uint32 magic = "BZM1" (0x314D5A42)
 *   Offset 4 : uint32 vert_count (multiple of 3, <= MAX_BZM_VERTS)
 *   Offset 8 : vert_count * { uint32 abgr; float x; float y; float z; }
 */
static void load_bzm(BzmMesh *out, const char *path, const char *label) {
    memset(out, 0, sizeof(*out));
    strncpy(out->name, label, sizeof(out->name) - 1);

    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return;

    unsigned int header[2] = { 0, 0 };
    if (sceIoRead(fd, header, sizeof(header)) != (int)sizeof(header)) {
        sceIoClose(fd);
        return;
    }
    if (header[0] != BZM_MAGIC || header[1] == 0 || header[1] > MAX_BZM_VERTS || (header[1] % 3) != 0) {
        sceIoClose(fd);
        return;
    }

    int bytes = (int)(header[1] * sizeof(ColorVertex));
    ColorVertex *buf = (ColorVertex *)malloc((size_t)bytes);
    if (!buf) {
        sceIoClose(fd);
        return;
    }

    int got = sceIoRead(fd, buf, bytes);
    sceIoClose(fd);
    if (got != bytes) {
        free(buf);
        return;
    }

    out->verts = buf;
    out->vert_count = (int)header[1];
    out->loaded = 1;
}

static void free_bzm(BzmMesh *m) {
    if (m->verts) { free(m->verts); m->verts = NULL; }
    m->vert_count = 0;
    m->loaded = 0;
}

/* ==================== 2D GU UI + 5x7 FONT ==================== */
static void draw_rect_2d(int x, int y, int w, int h, unsigned int col) {
    if (w <= 0 || h <= 0) return;
    Vert2D *v = (Vert2D *)sceGuGetMemory(2 * sizeof(Vert2D));
    v[0].color = col; v[0].x = (short)x;       v[0].y = (short)y;       v[0].z = 0;
    v[1].color = col; v[1].x = (short)(x + w); v[1].y = (short)(y + h); v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
}

static void draw_gradient_rect_2d(int x, int y, int w, int h, unsigned int top_col, unsigned int bot_col) {
    Vert2D *v = (Vert2D *)sceGuGetMemory(4 * sizeof(Vert2D));
    v[0].color = top_col; v[0].x = (short)x;       v[0].y = (short)y;       v[0].z = 0;
    v[1].color = top_col; v[1].x = (short)(x + w); v[1].y = (short)y;       v[1].z = 0;
    v[2].color = bot_col; v[2].x = (short)x;       v[2].y = (short)(y + h); v[2].z = 0;
    v[3].color = bot_col; v[3].x = (short)(x + w); v[3].y = (short)(y + h); v[3].z = 0;
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, 0, v);
}

static const unsigned char *get_glyph(char c) {
    static const unsigned char g_space[7] = {0,0,0,0,0,0,0};
    static const unsigned char g_bang[7]  = {4,4,4,4,4,0,4};
    static const unsigned char g_lpar[7]  = {2,4,8,8,8,4,2};
    static const unsigned char g_rpar[7]  = {8,4,2,2,2,4,8};
    static const unsigned char g_plus[7]  = {0,4,4,31,4,4,0};
    static const unsigned char g_minus[7] = {0,0,0,31,0,0,0};
    static const unsigned char g_dot[7]   = {0,0,0,0,0,0,4};
    static const unsigned char g_slash[7] = {1,2,2,4,8,8,16};
    static const unsigned char g_colon[7] = {0,4,0,0,0,4,0};
    static const unsigned char g_lbr[7]   = {14,8,8,8,8,8,14};
    static const unsigned char g_rbr[7]   = {14,2,2,2,2,2,14};
    static const unsigned char g_us[7]    = {0,0,0,0,0,0,31};
    static const unsigned char g_dig[10][7] = {
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},      {14,17,1,6,8,16,31},
        {31,2,4,2,1,17,14},     {2,6,10,18,31,2,2},     {31,16,30,1,1,17,14},
        {6,8,16,30,17,17,14},   {31,1,2,4,8,8,8},       {14,17,17,14,17,17,14},
        {14,17,17,15,1,2,12},
    };
    static const unsigned char g_alpha[26][7] = {
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
        {28,18,17,17,17,18,28}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
        {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
        {7,2,2,2,18,18,12},     {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
        {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30},   {31,4,4,4,4,4,4},       {17,17,17,17,17,17,14},
        {17,17,17,17,17,10,4},  {17,17,17,21,21,27,17}, {17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4},     {31,1,2,4,8,16,31},
    };
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') return g_alpha[c - 'A'];
    if (c >= '0' && c <= '9') return g_dig[c - '0'];
    switch (c) {
        case '!': return g_bang; case '(': return g_lpar; case ')': return g_rpar;
        case '+': return g_plus; case '-': return g_minus; case '.': return g_dot;
        case '/': return g_slash; case ':': return g_colon; case '[': return g_lbr;
        case ']': return g_rbr; case '_': return g_us; default: return g_space;
    }
}

static void draw_text_2d(int x, int y, const char *s, int scale, unsigned int col) {
    if (!s) return;
    int cx = x, cy = y;
    for (; *s; s++) {
        if (*s == '\n') { cx = x; cy += 9 * scale; continue; }
        const unsigned char *g = get_glyph(*s);
        for (int row = 0; row < 7; row++) {
            unsigned char bits = g[row];
            for (int ci = 0; ci < 5; ci++) {
                if (bits & (1 << (4 - ci))) {
                    draw_rect_2d(cx + ci * scale, cy + row * scale, scale, scale, col);
                }
            }
        }
        cx += 6 * scale;
    }
}

static void draw_text_centered(int y, const char *s, int scale, unsigned int col) {
    if (!s) return;
    int len = (int)strlen(s);
    draw_text_2d((SCR_WIDTH - len * 6 * scale) / 2, y, s, scale, col);
}

/* ==================== 3D PRIMITIVES ==================== */
static void draw_quad_3d(float x0, float y0, float z0,
                         float x1, float y1, float z1,
                         float x2, float y2, float z2,
                         float x3, float y3, float z3,
                         unsigned int col) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(6 * sizeof(ColorVertex));
    v[0] = (ColorVertex){col, x0, y0, z0};
    v[1] = (ColorVertex){col, x1, y1, z1};
    v[2] = (ColorVertex){col, x2, y2, z2};
    v[3] = (ColorVertex){col, x0, y0, z0};
    v[4] = (ColorVertex){col, x2, y2, z2};
    v[5] = (ColorVertex){col, x3, y3, z3};
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 6, 0, v);
}

static void draw_box(float cx, float cy, float cz, float sx, float sy, float sz, unsigned int col) {
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    unsigned int side = rgb_abgr(((col & 0xFF) * 7) / 10, (((col >> 8) & 0xFF) * 7) / 10, (((col >> 16) & 0xFF) * 7) / 10, 255);
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(30 * sizeof(ColorVertex));
    int i = 0;
    #define TRI(ax,ay,az, bx,by,bz, dx,dy,dz, cc) \
        v[i++] = (ColorVertex){cc, cx+(ax), cy+(ay), cz+(az)}; \
        v[i++] = (ColorVertex){cc, cx+(bx), cy+(by), cz+(bz)}; \
        v[i++] = (ColorVertex){cc, cx+(dx), cy+(dy), cz+(dz)};
    TRI(-hx, hy, -hz,  hx, hy, -hz,  hx, hy,  hz, col);
    TRI(-hx, hy, -hz,  hx, hy,  hz, -hx, hy,  hz, col);
    TRI(-hx,-hy, -hz, -hx, hy, -hz,  hx, hy, -hz, side);
    TRI(-hx,-hy, -hz,  hx, hy, -hz,  hx,-hy, -hz, side);
    TRI(-hx,-hy,  hz,  hx,-hy,  hz,  hx, hy,  hz, side);
    TRI(-hx,-hy,  hz,  hx, hy,  hz, -hx, hy,  hz, side);
    TRI(-hx,-hy, -hz, -hx,-hy,  hz, -hx, hy,  hz, side);
    TRI(-hx,-hy, -hz, -hx, hy,  hz, -hx, hy, -hz, side);
    TRI( hx,-hy, -hz,  hx, hy,  hz,  hx,-hy,  hz, side);
    TRI( hx,-hy, -hz,  hx, hy, -hz,  hx, hy,  hz, side);
    #undef TRI
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, i, 0, v);
}

static void draw_car(const BzmMesh *mesh, float x, float y, float z, float yaw, float roll, unsigned int fallback_col) {
    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    ScePspFVector3 pos = { x, y, z };
    sceGumTranslate(&pos);
    sceGumRotateY(yaw);
    sceGumRotateZ(roll);

    if (mesh && mesh->loaded && mesh->verts) {
        sceGumRotateY(PI_F);
        sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        mesh->vert_count, 0, (const void *)mesh->verts);
    } else {
        /* Placeholder wireframe-style block when data/cars/*.bzm isn't provided yet */
        draw_box(0.0f, 0.42f, 0.0f, 1.80f, 0.56f, 4.30f, fallback_col);
        draw_box(0.0f, 0.90f, 0.15f, 1.42f, 0.44f, 2.00f, rgb_abgr(26, 36, 54, 255));
        draw_box(-0.62f, 0.46f, 2.16f, 0.34f, 0.12f, 0.06f, rgb_abgr(255, 42, 42, 255));
        draw_box( 0.62f, 0.46f, 2.16f, 0.34f, 0.12f, 0.06f, rgb_abgr(255, 42, 42, 255));
    }
    sceGumPopMatrix();
}

static float road_curve_x(float dist_m, int track_idx, float z_local) {
    float wz = dist_m - z_local;
    if (track_idx == 0) {
        /* C1 Inner Loop S-curves */
        return sinf(wz * 0.0085f) * 9.0f + sinf(wz * 0.020f) * 3.5f;
    }
    /* New Belt Line sweeping bends */
    return sinf(wz * 0.0048f) * 12.5f;
}

typedef enum { STATE_TITLE = 0, STATE_RACE = 1 } GameState;

#define NUM_CARS 4
#define NUM_TRAFFIC 5
static const char *CAR_LABELS[NUM_CARS] = { "S30", "FD3S", "BNR32", "Z33" };
static const char *CAR_PATHS[NUM_CARS]  = {
    "data/cars/s30.bzm",
    "data/cars/fd3s.bzm",
    "data/cars/bnr32.bzm",
    "data/cars/z33.bzm"
};
static const char *TRACK_NAMES[2] = { "C1 INNER LOOP", "NEW BELT LINE" };
static const float LANE_X[3] = { -2.85f, 0.0f, 2.85f };

int main(int argc, char *argv[]) {
    setup_callbacks();
    scePowerSetClockFrequency(333, 333, 166);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    /* Attempt to load user-supplied .bzm meshes from data/cars/ next to EBOOT.PBP */
    BzmMesh cars[NUM_CARS];
    BzmMesh traffic_mesh;
    int loaded_count = 0;
    for (int i = 0; i < NUM_CARS; i++) {
        load_bzm(&cars[i], CAR_PATHS[i], CAR_LABELS[i]);
        if (cars[i].loaded) loaded_count++;
    }
    load_bzm(&traffic_mesh, "data/cars/traffic.bzm", "TRAFFIC");
    if (traffic_mesh.loaded) loaded_count++;

    void *fbp0 = guGetStaticVramBuffer(BUF_WIDTH, SCR_HEIGHT, GU_PSM_8888);
    void *fbp1 = guGetStaticVramBuffer(BUF_WIDTH, SCR_HEIGHT, GU_PSM_8888);
    void *zbp  = guGetStaticVramBuffer(BUF_WIDTH, SCR_HEIGHT, GU_PSM_4444);

    sceGuInit();
    sceGuStart(GU_DIRECT, gu_list);
    sceGuDrawBuffer(GU_PSM_8888, fbp0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, fbp1, BUF_WIDTH);
    sceGuDepthBuffer(zbp, BUF_WIDTH);
    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(0, 65535);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_LEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuShadeModel(GU_SMOOTH);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_CLIP_PLANES);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    GameState state = STATE_TITLE;
    int car_idx = 0, track_idx = 0;
    float p_x = 0.0f, p_vx = 0.0f, p_steer = 0.0f, p_slip = 0.0f, p_roll = 0.0f;
    float p_speed_ms = 100.0f / 3.6f;
    float scroll_z = 0.0f;
    float traffic_z[NUM_TRAFFIC];
    float traffic_x[NUM_TRAFFIC];
    for (int i = 0; i < NUM_TRAFFIC; i++) {
        traffic_x[i] = LANE_X[(i * 2 + 1) % 3];
        traffic_z[i] = -70.0f - i * 68.0f;
    }

    SceCtrlData pad, prev_pad;
    memset(&prev_pad, 0, sizeof(prev_pad));
    const float dt = 1.0f / 60.0f;

    while (running) {
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~prev_pad.Buttons;
        prev_pad = pad;

        if (state == STATE_TITLE) {
            scroll_z += 30.0f * dt;
            if (pressed & (PSP_CTRL_RIGHT | PSP_CTRL_RTRIGGER)) car_idx = (car_idx + 1) % NUM_CARS;
            if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER))  car_idx = (car_idx + NUM_CARS - 1) % NUM_CARS;
            if (pressed & PSP_CTRL_SELECT) track_idx = (track_idx + 1) % 2;
            if (pressed & (PSP_CTRL_START | PSP_CTRL_CROSS)) {
                state = STATE_RACE;
                p_x = 0.0f; p_vx = 0.0f; p_steer = 0.0f; p_slip = 0.0f; p_roll = 0.0f;
                p_speed_ms = 110.0f / 3.6f;
            }
        } else {
            if (pressed & PSP_CTRL_START) state = STATE_TITLE;
            float steer_in = 0.0f;
            int ax = (int)pad.Lx - 128;
            if (ax < -28) steer_in = -1.0f;
            else if (ax > 28) steer_in = 1.0f;
            if (pad.Buttons & PSP_CTRL_LEFT)  steer_in = -1.0f;
            if (pad.Buttons & PSP_CTRL_RIGHT) steer_in = 1.0f;

            int gas_in   = (pad.Buttons & PSP_CTRL_CROSS) ? 1 : 0;
            int brake_in = (pad.Buttons & PSP_CTRL_SQUARE) ? 1 : 0;
            float max_ms = 285.0f / 3.6f;
            float ratio = fminf(1.0f, p_speed_ms / max_ms);
            if (gas_in)   p_speed_ms += 14.5f * (1.0f - ratio * ratio * 0.6f) * dt;
            else          p_speed_ms -= (1.5f + ratio * 3.5f) * dt;
            if (brake_in) p_speed_ms -= 24.0f * dt;
            if (p_speed_ms < 0.0f) p_speed_ms = 0.0f;
            if (p_speed_ms > max_ms) p_speed_ms = max_ms;

            int has_steer = (fabsf(steer_in) > 0.01f);
            p_steer += (steer_in - p_steer) * fminf(1.0f, dt * (has_steer ? 7.5f : 13.0f));
            p_vx += (p_steer * 7.2f - p_vx) * fminf(1.0f, dt * (has_steer ? 9.0f : 14.0f));
            p_x += p_vx * dt;
            if (p_x < -4.2f) { p_x = -4.2f; p_vx = 0.0f; }
            if (p_x >  4.2f) { p_x =  4.2f; p_vx = 0.0f; }
            p_slip += ((has_steer ? -p_steer * 0.11f : 0.0f) - p_slip) * fminf(1.0f, dt * 6.5f);
            p_roll = -p_slip * 0.15f;

            scroll_z += p_speed_ms * dt;
            for (int i = 0; i < NUM_TRAFFIC; i++) {
                traffic_z[i] += (p_speed_ms - 19.0f) * dt;
                if (traffic_z[i] > 22.0f) {
                    traffic_z[i] = -340.0f - (float)(rand() % 80);
                    traffic_x[i] = LANE_X[rand() % 3];
                }
                if (fabsf(traffic_z[i]) < 4.0f && fabsf(traffic_x[i] - p_x) < 1.6f) {
                    p_speed_ms *= 0.72f;
                    traffic_z[i] -= 10.0f;
                }
            }
        }

        /* ---- RENDER ---- */
        sceGuStart(GU_DIRECT, gu_list);
        sceGuClearColor(rgb_abgr(10, 16, 38, 255));
        sceGuClearDepth(65535);
        sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

        /* Night Tokyo expressway sky gradient */
        sceGuDisable(GU_DEPTH_TEST);
        sceGuDisable(GU_FOG);
        draw_gradient_rect_2d(0, 0, SCR_WIDTH, 148, rgb_abgr(4, 8, 22, 255), rgb_abgr(26, 36, 68, 255));

        /* 3D Road & Cars */
        sceGuEnable(GU_DEPTH_TEST);
        sceGuEnable(GU_FOG);
        sceGuFog(90.0f, 320.0f, rgb_abgr(22, 30, 56, 255));

        sceGumMatrixMode(GU_PROJECTION);
        sceGumLoadIdentity();
        sceGumPerspective(60.0f, 16.0f / 9.0f, 0.5f, 380.0f);

        float curve0 = road_curve_x(scroll_z, track_idx, 0.0f);
        float cam_x = (state == STATE_TITLE) ? 0.0f : p_x;
        ScePspFVector3 eye    = { cam_x + sinf(p_slip) * 5.45f, 1.88f, cosf(p_slip) * 5.45f };
        ScePspFVector3 center = { cam_x + (road_curve_x(scroll_z, track_idx, -24.0f) - curve0) * 0.4f, 1.05f, -24.0f };
        ScePspFVector3 up     = { 0.0f, 1.0f, 0.0f };
        sceGumMatrixMode(GU_VIEW);
        sceGumLoadIdentity();
        sceGumLookAt(&eye, &center, &up);
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDisable(GU_LIGHTING);

        float seg_len = 14.0f;
        float offset = fmodf(scroll_z, seg_len);
        int base_idx = (int)(scroll_z / seg_len);
        for (int i = -1; i < 22; i++) {
            float z0 = -i * seg_len + offset;
            float z1 = z0 - seg_len - 0.15f;
            float c0 = road_curve_x(scroll_z, track_idx, z0) - curve0;
            float c1 = road_curve_x(scroll_z, track_idx, z1) - curve0;
            draw_quad_3d(c0 - 5.5f, 0.0f, z0, c0 + 5.5f, 0.0f, z0,
                         c1 + 5.5f, 0.0f, z1, c1 - 5.5f, 0.0f, z1, rgb_abgr(22, 26, 36, 255));
            draw_quad_3d(c0 - 5.5f, 0.0f, z0, c0 - 5.5f, 1.3f, z0,
                         c1 - 5.5f, 1.3f, z1, c1 - 5.5f, 0.0f, z1, rgb_abgr(72, 80, 96, 255));
            draw_quad_3d(c0 + 5.5f, 0.0f, z0, c0 + 5.5f, 1.3f, z0,
                         c1 + 5.5f, 1.3f, z1, c1 + 5.5f, 0.0f, z1, rgb_abgr(72, 80, 96, 255));
            if (((base_idx + i) & 1) == 0) {
                draw_quad_3d(c0 - 1.5f, 0.02f, z0, c0 - 1.32f, 0.02f, z0,
                             c1 - 1.32f, 0.02f, z1, c1 - 1.5f, 0.02f, z1, rgb_abgr(235, 238, 245, 255));
                draw_quad_3d(c0 + 1.32f, 0.02f, z0, c0 + 1.5f, 0.02f, z0,
                             c1 + 1.5f, 0.02f, z1, c1 + 1.32f, 0.02f, z1, rgb_abgr(235, 238, 245, 255));
            }
        }

        draw_car(&cars[car_idx], cam_x, 0.0f, 0.0f, p_slip, p_roll, rgb_abgr(45, 118, 225, 255));
        if (state == STATE_RACE) {
            for (int i = 0; i < NUM_TRAFFIC; i++) {
                float tc = road_curve_x(scroll_z, track_idx, traffic_z[i]) - curve0;
                draw_car(&traffic_mesh, tc + traffic_x[i], 0.0f, traffic_z[i], 0.0f, 0.0f, rgb_abgr(180, 185, 195, 255));
            }
        }
        sceGuDisable(GU_FOG);

        /* ---- 2D HUD ---- */
        sceGuDisable(GU_DEPTH_TEST);
        unsigned int white  = rgb_abgr(255, 255, 255, 255);
        unsigned int yellow = rgb_abgr(255, 224, 90, 255);
        unsigned int cyan   = rgb_abgr(90, 224, 255, 255);
        unsigned int green  = rgb_abgr(40, 210, 110, 255);
        unsigned int panel  = rgb_abgr(8, 12, 24, 215);
        char buf[128];

        if (state == STATE_TITLE) {
            draw_rect_2d(0, 0, SCR_WIDTH, 38, rgb_abgr(150, 18, 26, 235));
            draw_rect_2d(0, 38, SCR_WIDTH, 2, yellow);
            draw_text_centered(12, "OPENWMMT PSP", 2, white);

            draw_rect_2d(24, 54, SCR_WIDTH - 48, 112, panel);
            snprintf(buf, sizeof(buf), "CAR   : %s  (%s)", CAR_LABELS[car_idx], cars[car_idx].loaded ? "BZM LOADED" : "PLACEHOLDER");
            draw_text_2d(36, 68, buf, 1, cars[car_idx].loaded ? green : yellow);
            snprintf(buf, sizeof(buf), "TRACK : %s", TRACK_NAMES[track_idx]);
            draw_text_2d(36, 86, buf, 1, cyan);
            snprintf(buf, sizeof(buf), "DATA  : %d / %d MESHES IN DATA/CARS/", loaded_count, NUM_CARS + 1);
            draw_text_2d(36, 106, buf, 1, (loaded_count > 0) ? green : white);
            draw_text_2d(36, 128, "L/R: SWITCH CAR   SELECT: TRACK", 1, rgb_abgr(195, 210, 235, 255));
            draw_text_2d(36, 144, "PUT .BZM FILES IN DATA/CARS/", 1, rgb_abgr(195, 210, 235, 255));

            draw_text_centered(238, "PRESS X OR START TO DRIVE", 2, yellow);
        } else {
            float kmh = p_speed_ms * 3.6f;
            int gear = 1 + (int)(kmh / 52.0f);
            if (gear > 6) gear = 6;
            draw_rect_2d(8, 8, 168, 20, panel);
            draw_text_2d(14, 14, TRACK_NAMES[track_idx], 1, cyan);
            draw_rect_2d(8, 232, 92, 32, panel);
            snprintf(buf, sizeof(buf), "G%d", gear);
            draw_text_2d(16, 240, buf, 2, yellow);
            draw_rect_2d(SCR_WIDTH - 134, 232, 126, 32, panel);
            snprintf(buf, sizeof(buf), "%3.0f KM/H", kmh);
            draw_text_2d(SCR_WIDTH - 126, 240, buf, 2, white);
        }

        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }

    for (int i = 0; i < NUM_CARS; i++) free_bzm(&cars[i]);
    free_bzm(&traffic_mesh);
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
