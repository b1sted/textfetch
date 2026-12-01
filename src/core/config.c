/* SPDX-License-Identifier: MIT */

#include "config.h"

#include <stdbool.h>

/* Compiled application version string exposed to runtime consumers. */
const char cfg_version_string[] = APP_VERSION;

static struct {
    bool verbose : 1;
    bool color : 1;
} settings = {0, 0};

bool cfg_get_verbose(void) { return settings.verbose; }
void cfg_set_verbose(void) { settings.verbose = true; }

bool cfg_get_color(void) { return settings.color; }
void cfg_set_color(bool state) { settings.color = state; }
