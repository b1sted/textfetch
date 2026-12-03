/* SPDX-License-Identifier: MIT */

#include "pal/system_os.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <sys/system_properties.h>

#include "defs.h"
#include "sys_utils.h"

static bool str_contains_ci(const char *haystack, const char *needle)
{
    if (!haystack || !needle) {
        return false;
    }

    size_t needle_len = strlen(needle);
    if (needle_len == 0) {
        return true;
    }

    for (const char *pos = haystack; *pos != '\0'; pos++) {
        if (strncasecmp(pos, needle, needle_len) == 0) {
            return true;
        }
    }

    return false;
}

void sys_get_distro(char *out_buf, const size_t buf_size)
{
    if (!out_buf || buf_size == 0) {
        V_PRINTF("[ERROR] %s: invalid arguments\n", __func__);
        return;
    }

    char android_version[PROP_VALUE_MAX] = "Unknown";

    if (__system_property_get("ro.build.version.release", android_version) <= 0) {
        V_PRINTF("[WARNING] Could not read version, using 'Unknown'\n");
        snprintf(android_version, sizeof(android_version), "%s", "Unknown");
    }

    snprintf(out_buf, buf_size, "Android %s %s", android_version, sys_data.machine);
}

void sys_get_model_name(char *out_buf, const size_t buf_size)
{
    if (!out_buf || buf_size == 0) {
        V_PRINTF("[ERROR] %s: invalid arguments\n", __func__);
        return;
    }

    char brand_buf[PROP_VALUE_MAX] = {0};
    char model_buf[PROP_VALUE_MAX] = {0};
    char name_buf[PROP_VALUE_MAX] = {0};

    const char *fallback = "Unknown";

    if (__system_property_get("ro.product.brand", brand_buf) <= 0) {
        V_PRINTF("[WARNING] Could not read brand, using 'Unknown'\n");
        snprintf(brand_buf, sizeof(brand_buf), "%s", fallback);
    }

    if (__system_property_get("ro.product.model", model_buf) <= 0) {
        V_PRINTF("[WARNING] Could not read model, using 'Unknown'\n");
        snprintf(model_buf, sizeof(model_buf), "%s", fallback);
    }

    if (__system_property_get("ro.product.name", name_buf) <= 0) {
        V_PRINTF("[WARNING] Could not read name, using 'Unknown'\n");
        snprintf(name_buf, sizeof(name_buf), "%s", fallback);
    }

    bool brand_in_model = str_contains_ci(model_buf, brand_buf);
    bool model_is_name = (strcmp(model_buf, name_buf) == 0);
    bool brand_is_model = (strcasecmp(brand_buf, model_buf) == 0);

    if (brand_is_model) {
        snprintf(out_buf, buf_size, "%s", model_buf);
    } else if (brand_in_model) {
        snprintf(out_buf, buf_size, "%s (%s)", model_buf, name_buf);
    } else if (model_is_name) {
        snprintf(out_buf, buf_size, "%s %s", brand_buf, model_buf);
    } else {
        snprintf(out_buf, buf_size, "%s %s (%s)", brand_buf, model_buf, name_buf);
    }
}
