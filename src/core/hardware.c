/* SPDX-License-Identifier: MIT */

#define _POSIX_C_SOURCE 200809L

#include "hardware.h"
#include "defs.h"
#include "profile.h"
#include "sys_utils.h"
#include "ui.h"

#include "pal/hardware_os.h"

void hw_print_info(void)
{
    TF_PROFILE_SCOPE("hw.cpu", hw_get_cpu_info());
    TF_PROFILE_SCOPE("hw.gpu", hw_get_gpu_info());
    TF_PROFILE_SCOPE("hw.mem", hw_get_mem_info());
    TF_PROFILE_SCOPE("hw.drives", hw_get_drives_info());
    TF_PROFILE_SCOPE("hw.battery", hw_get_bat_info());
}
