#ifndef OPENWMMT2_RW_ASSET_H
#define OPENWMMT2_RW_ASSET_H

#include "types.h"

int  owm_load(const char *path, owm_mesh_t *out);
void owm_free(owm_mesh_t *mesh);

int  ows_load(const char *path, ows_stage_t *out);
void ows_free(ows_stage_t *stage);

/* Returns 1 and writes ground Y if (x, z) is above a stage triangle near ref_y. */
int  ows_sample_ground(const ows_stage_t *stage, float x, float ref_y, float z, float *out_y);

#endif
