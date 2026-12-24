#ifndef OPENWMMT2_RENDERER_H
#define OPENWMMT2_RENDERER_H

#include "types.h"

void renderer_init(void);
void renderer_shutdown(void);
void renderer_begin_frame(const game_state_t *gs);
int  renderer_draw_stage(const ows_stage_t *stage, const game_state_t *gs);
void renderer_draw_car(const owm_mesh_t *body, const owm_mesh_t *wheel, const game_state_t *gs);
void renderer_end_frame(void);

#endif
