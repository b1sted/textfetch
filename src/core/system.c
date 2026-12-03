/* SPDX-License-Identifier: MIT */

#define _POSIX_C_SOURCE 200809L

#include "system.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "defs.h"
#include "profile.h"
#include "sys_utils.h"
#include "ui.h"

#include "pal/system_os.h"

/* Definition of the global system data instance with cached system stats. */
sys_internal_data_t sys_data;

void sys_print_header(void)
{
    char username[SYS_USER_MAX] = {0};

    TF_PROFILE_SCOPE("sys.identity", sys_get_identity(username, SYS_USER_MAX));
    ui_render_header(username, sys_data.nodename);
}

void sys_print_info(void)
{
    char os_buf[LINE_BUFFER] = {0};
    TF_PROFILE_SCOPE("sys.distro", sys_get_distro(os_buf, LINE_BUFFER));

    char device_buf[LINE_BUFFER] = {0};
    TF_PROFILE_SCOPE("sys.model", sys_get_model_name(device_buf, LINE_BUFFER));

    char uptime_buf[LINE_BUFFER] = {0};
    TF_PROFILE_SCOPE("sys.uptime", sys_format_uptime(uptime_buf, LINE_BUFFER));

    ui_print_info("OS", os_buf);
    if (device_buf[0] != '\0') {
        ui_print_info("Device", device_buf);
    }
    ui_print_info("Kernel", sys_data.release);
    ui_print_info("Uptime", uptime_buf);

    if (sys_data.threads_system_wide) {
        char threads_buf[SMALL_BUFFER] = {0};
        if (sys_data.threads_saturated) {
            snprintf(threads_buf, SMALL_BUFFER, "%" PRIu32 "+ (system-wide)", sys_data.threads);
        } else {
            snprintf(threads_buf, SMALL_BUFFER, "%" PRIu32 " (system-wide)", sys_data.threads);
        }
        if (sys_data.procs > 0) {
            char procs_buf[SMALL_BUFFER] = {0};
            snprintf(procs_buf, SMALL_BUFFER, "%" PRIu32, sys_data.procs);
            ui_print_info("Processes", procs_buf);
        }
        ui_print_info("Threads", threads_buf);
    } else {
        char procs_buf[SMALL_BUFFER] = {0};
        if (sys_data.threads > 0) {
            snprintf(procs_buf, SMALL_BUFFER, "%" PRIu32 " (%" PRIu32 " threads)", sys_data.procs,
                     sys_data.threads);
        } else {
            snprintf(procs_buf, SMALL_BUFFER, "%" PRIu32, sys_data.procs);
        }
        ui_print_info("Processes", procs_buf);
    }
}
