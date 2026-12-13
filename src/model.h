#ifndef OFHA_MODEL_H
#define OFHA_MODEL_H

#include "config.h"
#include "json.h"

#include <stdbool.h>
#include <stddef.h>

bool model_apply_state(DashboardConfig *config, const Json *state, bool live_update);

#endif
