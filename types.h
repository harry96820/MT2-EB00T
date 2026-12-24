#ifndef OPENWMMT2_TYPES_H
#define OPENWMMT2_TYPES_H

#include <stdint.h>

#define OWM_MAGIC 0x314D574F /* "OWM1" - OpenWMMT2 full-poly car/prop mesh */
#define OWS_MAGIC 0x3153574F /* "OWS1" - OpenWMMT2 spatially-chunked stage */

#define OWS_MAX_CHUNKS 256

typedef struct {
    float x, y, z;
} vec3_t;

/* PSP GU vertex format: GU_COLOR_8888 | GU_VERTEX_32BITF (16 bytes) */
typedef struct {
    uint32_t color; /* ABGR */
    float x, y, z;
} __attribute__((packed)) psp_vert_t;

/* In-memory full-poly mesh (cars, wheels, props) */
typedef struct {
    uint32_t vert_count;
    float min_x, max_x;
    float min_y, max_y;
    float min_z, max_z;
    psp_vert_t *verts;
    int loaded;
} owm_mesh_t;

/* Spatial chunk inside a converted WMMT2 stage (Area01..Area18) */
typedef struct {
    float min_x, max_x;
    float min_y, max_y;
    float min_z, max_z;
    uint32_t vert_offset;
    uint32_t vert_count;
} ows_chunk_hdr_t;

typedef struct {
    uint32_t chunk_count;
    uint32_t total_verts;
    float min_x, max_x;
    float min_y, max_y;
    float min_z, max_z;
    float spawn_x, spawn_y, spawn_z;
    ows_chunk_hdr_t *chunks;
    psp_vert_t *verts;
    int loaded;
} ows_stage_t;

typedef struct {
    const char *id;
    const char *label;
    const char *body_path;
    const char *wheel_path;
    float wheelbase;
    float max_speed_kmh;
    int gears;
} car_spec_t;

typedef struct {
    vec3_t pos;
    float yaw;          /* radians, 0 = +Z */
    float speed;        /* m/s */
    float steer;        /* -1..1 */
    float slip_angle;   /* radians */
    int gear;           /* 1..6 */
    float rpm;          /* 0..1 */
    int on_ground;
    int free_cam;       /* 0 = chase car on stage, 1 = free-fly stage inspector */
    vec3_t cam_pos;
    float cam_yaw;
    float cam_pitch;
} game_state_t;

#endif
