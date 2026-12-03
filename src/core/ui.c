/* SPDX-License-Identifier: MIT */

#include "ui.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/utsname.h>

#include "sys_utils.h"

#define COLOR_BOLD "\x1b[1m"
#define COLOR_RESET "\x1b[0m"

/* Static staging area large enough for the typical multi-line hardware block. */
#define DEFER_STATIC_SIZE 4096

static char defer_static[DEFER_STATIC_SIZE];
static char *defer_buffer = defer_static;
static size_t defer_length = 0;
static size_t defer_capacity = sizeof(defer_static);
static bool defer_active = false;

/**
 * Resolves the ANSI escape sequence based on the current color configuration.
 *
 * @param ansi_code The raw ANSI color string (e.g., "\033[31m").
 * @return The ANSI sequence if colors are enabled, or an empty string otherwise.
 */
static const char *get_color(const char *ansi_code);

/**
 * Resets the deferred buffer and releases heap storage when it was grown.
 */
static void defer_release(void)
{
    if (defer_buffer != defer_static) {
        free(defer_buffer);
    }

    defer_buffer = defer_static;
    defer_capacity = sizeof(defer_static);
    defer_length = 0;
}

/**
 * Ensures that the deferred buffer can hold @p extra more bytes.
 *
 * @param extra Number of additional bytes required, including the terminator.
 * @return true when the buffer has enough capacity, false on allocation failure.
 */
static bool defer_reserve(const size_t extra)
{
    if (extra > (size_t)-1 - defer_length) {
        return false;
    }

    size_t required = defer_length + extra;
    if (required <= defer_capacity) {
        return true;
    }

    size_t new_capacity = defer_capacity;
    while (new_capacity < required) {
        if (new_capacity > (size_t)-1 / 2) {
            new_capacity = required;
            break;
        }
        new_capacity *= 2;
    }

    char *grown = NULL;
    if (defer_buffer == defer_static) {
        grown = malloc(new_capacity);
        if (grown != NULL) {
            memcpy(grown, defer_static, defer_length);
        }
    } else {
        grown = realloc(defer_buffer, new_capacity);
    }

    if (grown == NULL) {
        return false;
    }

    defer_buffer = grown;
    defer_capacity = new_capacity;
    return true;
}

/**
 * Appends one formatted ui_print_info() line to the deferred buffer.
 *
 * @param label The property name.
 * @param information The property value.
 * @return true when the line was buffered, false when it must be printed directly.
 */
static bool defer_print_info(const char *label, const char *information)
{
    const char *bold = get_color(COLOR_BOLD);
    const char *reset = get_color(COLOR_RESET);

    int needed = snprintf(NULL, 0, "%s%s%s: %s\n", bold, label, reset, information);
    if (needed < 0) {
        return false;
    }

    size_t needed_size = (size_t)needed + 1;
    if (!defer_reserve(needed_size)) {
        return false;
    }

    snprintf(defer_buffer + defer_length, defer_capacity - defer_length, "%s%s%s: %s\n", bold,
             label, reset, information);
    defer_length += (size_t)needed;
    return true;
}

void ui_render_header(const char *username, const char *nodename)
{
    printf("%s%s@%s%s\n", get_color(COLOR_BOLD), username, nodename, get_color(COLOR_RESET));

    size_t print_len = strlen(username) + strlen(nodename) + 1;

    for (size_t i = 0; i < print_len; i++) {
        putchar('-');
    }
    printf("\n");
}

void ui_print_info(const char *label, const char *information)
{
    if (defer_active && defer_print_info(label, information)) {
        return;
    }

    printf("%s%s%s: %s\n", get_color(COLOR_BOLD), label, get_color(COLOR_RESET), information);
}

void ui_defer_begin(void)
{
    defer_release();
    defer_active = true;
}

void ui_defer_end(void) { defer_active = false; }

void ui_defer_flush(void)
{
    if (defer_length > 0) {
        fwrite(defer_buffer, 1, defer_length, stdout);
    }

    defer_release();
}

void ui_print_help(const char *prog_name)
{
    printf("%sUsage:%s %s [OPTIONS]\n\n", get_color(COLOR_BOLD), get_color(COLOR_RESET), prog_name);
    printf("%sOutput Formatting:%s\n", get_color(COLOR_BOLD), get_color(COLOR_RESET));
    printf("  -h, --human-readable   print sizes in human readable format "
           "(default)\n");
    printf("  -k, --kibibytes        force kibibytes\n");
    printf("  -m, --mebibytes        force mebibytes\n");
    printf("  -g, --gibibytes        force gibibytes\n\n");
    printf("%sOptions:%s\n", get_color(COLOR_BOLD), get_color(COLOR_RESET));
    printf("  -v, --verbose          explain what is being done\n");
    printf("      --no-color         disable color output\n\n");
    printf("%sSystem:%s\n", get_color(COLOR_BOLD), get_color(COLOR_RESET));
    printf("      --help             display this help and exit\n");
    printf("  -V, --version          output version information and exit\n");
}

void ui_print_version(const char *app_version)
{
    struct utsname sys_info = {0};

    if (uname(&sys_info) != 0) {
        V_PRINTF("[ERROR] uname failed: %s\n", strerror(errno));
    }

    if (strlen(sys_info.machine) > 0) {
        printf("textfetch v%s (%s)\n", app_version, sys_info.machine);
    } else {
        printf("textfetch v%s\n", app_version);
    }
}

static const char *get_color(const char *ansi_code) { return cfg_get_color() ? ansi_code : ""; }
