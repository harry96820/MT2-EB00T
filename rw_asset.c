#include "rw_asset.h"
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>
#include <math.h>

/* OWM1 binary layout:
 * [0..3]   uint32 magic = "OWM1"
 * [4..7]   uint32 vert_count (multiple of 3)
 * [8..31]  float min_x, max_x, min_y, max_y, min_z, max_z
 * [32..]   vert_count * psp_vert_t (16 bytes each)
 */
int owm_load(const char *path, owm_mesh_t *out) {
    memset(out, 0, sizeof(*out));
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return 0;

    uint32_t hdr[8];
    if (sceIoRead(fd, hdr, sizeof(hdr)) != (int)sizeof(hdr)) {
        sceIoClose(fd);
        return 0;
    }
    if (hdr[0] != OWM_MAGIC || hdr[1] == 0 || hdr[1] > 60000 || (hdr[1] % 3) != 0) {
        sceIoClose(fd);
        return 0;
    }

    uint32_t vcount = hdr[1];
    uint32_t bytes  = vcount * (uint32_t)sizeof(psp_vert_t);
    psp_vert_t *buf = (psp_vert_t *)memalign(16, bytes);
    if (!buf) {
        sceIoClose(fd);
        return 0;
    }
    if (sceIoRead(fd, buf, bytes) != (int)bytes) {
        free(buf);
        sceIoClose(fd);
        return 0;
    }
    sceIoClose(fd);

    memcpy(&out->min_x, &hdr[2], sizeof(float) * 6);
    out->vert_count = vcount;
    out->verts      = buf;
    out->loaded     = 1;
    return 1;
}

void owm_free(owm_mesh_t *mesh) {
    if (mesh->verts) {
        free(mesh->verts);
        mesh->verts = NULL;
    }
    memset(mesh, 0, sizeof(*mesh));
}

/* OWS1 binary layout:
 * [0..3]   uint32 magic = "OWS1"
 * [4..7]   uint32 chunk_count
 * [8..11]  uint32 total_verts
 * [12..35] float min_x, max_x, min_y, max_y, min_z, max_z
 * [36..47] float spawn_x, spawn_y, spawn_z
 * [48..]   chunk_count * ows_chunk_hdr_t (32 bytes each)
 * [...]    total_verts * psp_vert_t (16 bytes each)
 */
int ows_load(const char *path, ows_stage_t *out) {
    memset(out, 0, sizeof(*out));
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return 0;

    uint32_t hdr[12];
    if (sceIoRead(fd, hdr, sizeof(hdr)) != (int)sizeof(hdr)) {
        sceIoClose(fd);
        return 0;
    }
    if (hdr[0] != OWS_MAGIC || hdr[1] == 0 || hdr[1] > OWS_MAX_CHUNKS || hdr[2] == 0 || hdr[2] > 450000) {
        sceIoClose(fd);
        return 0;
    }

    uint32_t ccount = hdr[1];
    uint32_t vcount = hdr[2];
    ows_chunk_hdr_t *chunks = (ows_chunk_hdr_t *)malloc(ccount * sizeof(ows_chunk_hdr_t));
    psp_vert_t *verts = (psp_vert_t *)memalign(16, vcount * sizeof(psp_vert_t));
    if (!chunks || !verts) {
        if (chunks) free(chunks);
        if (verts) free(verts);
        sceIoClose(fd);
        return 0;
    }

    int cbytes = (int)(ccount * sizeof(ows_chunk_hdr_t));
    int vbytes = (int)(vcount * sizeof(psp_vert_t));
    if (sceIoRead(fd, chunks, cbytes) != cbytes || sceIoRead(fd, verts, vbytes) != vbytes) {
        free(chunks);
        free(verts);
        sceIoClose(fd);
        return 0;
    }
    sceIoClose(fd);

    memcpy(&out->min_x, &hdr[3], sizeof(float) * 6);
    memcpy(&out->spawn_x, &hdr[9], sizeof(float) * 3);
    out->chunk_count = ccount;
    out->total_verts = vcount;
    out->chunks      = chunks;
    out->verts       = verts;
    out->loaded      = 1;
    return 1;
}

void ows_free(ows_stage_t *stage) {
    if (stage->chunks) { free(stage->chunks); stage->chunks = NULL; }
    if (stage->verts)  { free(stage->verts);  stage->verts  = NULL; }
    memset(stage, 0, sizeof(*stage));
}

int ows_sample_ground(const ows_stage_t *stage, float x, float ref_y, float z, float *out_y) {
    if (!stage || !stage->loaded) return 0;

    int found = 0;
    float best_y = -1e9f;

    for (uint32_t c = 0; c < stage->chunk_count; c++) {
        const ows_chunk_hdr_t *ch = &stage->chunks[c];
        if (x < ch->min_x || x > ch->max_x || z < ch->min_z || z > ch->max_z) continue;

        uint32_t end = ch->vert_offset + ch->vert_count;
        if (end > stage->total_verts) continue;

        for (uint32_t i = ch->vert_offset; i + 2 < end; i += 3) {
            const psp_vert_t *a = &stage->verts[i];
            const psp_vert_t *b = &stage->verts[i + 1];
            const psp_vert_t *d = &stage->verts[i + 2];

            /* Only consider mostly upward-facing road/deck triangles */
            float ux = b->x - a->x, uy = b->y - a->y, uz = b->z - a->z;
            float vx = d->x - a->x, vy = d->y - a->y, vz = d->z - a->z;
            float ny = uz * vx - ux * vz;
            float nx = uy * vz - uz * vy;
            float nz = ux * vy - uy * vx;
            float nlen2 = nx * nx + ny * ny + nz * nz;
            if (nlen2 < 1e-4f || (ny * ny) < 0.25f * nlen2) continue;

            /* 2D barycentric test in XZ plane */
            float v0x = d->x - a->x, v0z = d->z - a->z;
            float v1x = b->x - a->x, v1z = b->z - a->z;
            float v2x = x - a->x,    v2z = z - a->z;
            float denom = v0x * v1z - v1x * v0z;
            if (fabsf(denom) < 1e-5f) continue;

            float inv = 1.0f / denom;
            float u = (v2x * v1z - v1x * v2z) * inv;
            float v = (v0x * v2z - v2x * v0z) * inv;
            if (u >= -0.02f && v >= -0.02f && (u + v) <= 1.02f) {
                float y = a->y + u * (d->y - a->y) + v * (b->y - a->y);
                /* Prefer surface closest below or slightly above current car height */
                if (y <= ref_y + 2.5f && y >= ref_y - 6.0f && y > best_y) {
                    best_y = y;
                    found = 1;
                }
            }
        }
    }

    if (found && out_y) *out_y = best_y;
    return found;
}
