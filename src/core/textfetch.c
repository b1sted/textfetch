/* SPDX-License-Identifier: MIT */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>

#include <getopt.h>
#include <unistd.h>

#include "config.h"
#include "hardware.h"
#include "pal/terminal_os.h"
#include "profile.h"
#include "sys_utils.h"
#include "system.h"
#include "terminal.h"
#include "ui.h"

int main(int argc, char *argv[])
{
    static struct option long_options[] = {{"human-readable", no_argument, NULL, 'h'},
                                           {"kibibytes", no_argument, NULL, 'k'},
                                           {"mebibytes", no_argument, NULL, 'm'},
                                           {"gibibytes", no_argument, NULL, 'g'},
                                           {"verbose", no_argument, NULL, 'v'},
                                           {"no-color", no_argument, NULL, 1001},
                                           {"help", no_argument, NULL, 1002},
                                           {"version", no_argument, NULL, 'V'},
                                           {0, 0, 0, 0}};

    const char *prog_name = (argc > 0 && argv[0] != NULL) ? argv[0] : "textfetch";

    if (isatty(STDOUT_FILENO) && getenv("NO_COLOR") == NULL) {
        cfg_set_color(true);
    }

    opterr = 0;

    int opt = 0;
    while ((opt = getopt_long(argc, argv, "hkmgvV", long_options, NULL)) != -1) {
        switch (opt) {
        case 'h':
            util_set_output_unit(UNIT_AUTO);
            break;
        case 'k':
            util_set_output_unit(UNIT_KIB);
            break;
        case 'm':
            util_set_output_unit(UNIT_MIB);
            break;
        case 'g':
            util_set_output_unit(UNIT_GIB);
            break;
        case 'v':
            cfg_set_verbose();
            break;
        case 1001:
            cfg_set_color(false);
            break;
        case 1002:
            ui_print_help(prog_name);
            exit(EXIT_SUCCESS);
        case 'V':
            ui_print_version(cfg_version_string);
            exit(EXIT_SUCCESS);
        default:
            fprintf(stderr, "[ERROR] Unknown option. Try '%s --help' for more information\n",
                    prog_name);
            exit(EXIT_FAILURE);
        }
    }

    /* Start the shell probe before the slower system and hardware scans. */
    TF_PROFILE_SCOPE("term.prepare", term_prepare_shell());

    TF_PROFILE_SCOPE("sys.init", sys_init());
    TF_PROFILE_SCOPE("sys.header", sys_print_header());
    TF_PROFILE_SCOPE("sys.info", sys_print_info());

    ui_defer_begin();
    TF_PROFILE_SCOPE("hw.info", hw_print_info());
    ui_defer_end();

    TF_PROFILE_SCOPE("term.info", term_print_info());
    ui_defer_flush();

    return 0;
}
