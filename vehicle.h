#ifndef OPENWMMT2_VEHICLE_H
#define OPENWMMT2_VEHICLE_H

#include <pspctrl.h>
#include "types.h"

void vehicle_reset(game_state_t *gs, const ows_stage_t *stage);
void vehicle_update(game_state_t *gs, const car_spec_t *car, const ows_stage_t *stage,
                    const SceCtrlData *pad, const SceCtrlData *prev_pad, float dt);

#endif
