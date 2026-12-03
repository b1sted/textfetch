/* SPDX-License-Identifier: MIT */

#include "ui.h"

#include <string.h>

#include "../support/test_framework.h"
#include "../support/test_helpers.h"
#include "config.h"

static char *capture_void_call(void (*callback)(void))
{
    test_capture_t capture = {0};
    if (!test_capture_begin(&capture)) {
        return NULL;
    }

    callback();

    return test_capture_end(&capture);
}

static void call_print_info(void) { ui_print_info("OS", "Linux"); }

static void call_print_info_empty(void) { ui_print_info("Label", ""); }

static void call_render_header(void) { ui_render_header("user", "host"); }

static void call_render_header_empty(void) { ui_render_header("", ""); }

static void call_print_help(void) { ui_print_help("textfetch"); }

static void call_print_version(void) { ui_print_version("1.2.3"); }

static void call_defer_ordered(void)
{
    ui_defer_begin();
    ui_print_info("CPU", "first");
    ui_print_info("RAM", "second");
    ui_defer_end();

    ui_print_info("Shell", "bash");
    ui_defer_flush();
}

static void call_defer_color(void)
{
    ui_defer_begin();
    ui_print_info("CPU", "first");
    ui_defer_end();
    ui_defer_flush();
}

static void call_defer_repeated(void)
{
    ui_defer_begin();
    ui_print_info("CPU", "one");
    ui_defer_end();
    ui_defer_flush();

    ui_defer_begin();
    ui_print_info("RAM", "two");
    ui_defer_end();
    ui_defer_flush();
}

static void call_defer_large(void)
{
    static char information[8192];

    memset(information, 'x', 7000);
    information[7000] = '\0';

    ui_defer_begin();
    ui_print_info("Label", information);
    ui_defer_end();
    ui_defer_flush();
}

static void test_print_info(void)
{
    cfg_set_color(false);

    char *output = capture_void_call(call_print_info);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "OS: Linux\n");
    free(output);

    output = capture_void_call(call_print_info_empty);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "Label: \n");
    free(output);
}

static void test_render_header(void)
{
    cfg_set_color(false);

    char *output = capture_void_call(call_render_header);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "user@host\n---------\n");
    free(output);

    output = capture_void_call(call_render_header_empty);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "@\n-\n");
    free(output);
}

static void test_help(void)
{
    cfg_set_color(false);

    char *output = capture_void_call(call_print_help);
    TEST_CHECK(output != NULL);

    TEST_STR_CONTAINS(output, "Usage: textfetch [OPTIONS]");
    TEST_STR_CONTAINS(output, "Output Formatting:");
    TEST_STR_CONTAINS(output, "-h, --human-readable");
    TEST_STR_CONTAINS(output, "-k, --kibibytes");
    TEST_STR_CONTAINS(output, "-m, --mebibytes");
    TEST_STR_CONTAINS(output, "-g, --gibibytes");
    TEST_STR_CONTAINS(output, "-v, --verbose");
    TEST_STR_CONTAINS(output, "--no-color");
    TEST_STR_CONTAINS(output, "--help");
    TEST_STR_CONTAINS(output, "-V, --version");

    free(output);
}

static void test_version(void)
{
    cfg_set_color(false);

    char *output = capture_void_call(call_print_version);
    TEST_CHECK(output != NULL);

    TEST_STR_CONTAINS(output, "textfetch v1.2.3");
    if (output) {
        TEST_CHECK(output[strlen(output) - 1] == '\n');
    }

    free(output);
}

static void test_color_output(void)
{
    cfg_set_color(true);

    char *output = capture_void_call(call_print_info);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "\x1b[1mOS\x1b[0m: Linux\n");
    free(output);

    output = capture_void_call(call_render_header);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "\x1b[1muser@host\x1b[0m\n---------\n");
    free(output);

    output = capture_void_call(call_print_help);
    TEST_CHECK(output != NULL);
    TEST_STR_CONTAINS(output, "\x1b[1mUsage:\x1b[0m");
    free(output);

    cfg_set_color(false);
    output = capture_void_call(call_print_info);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "OS: Linux\n");
    free(output);
}

static void test_defer_order(void)
{
    cfg_set_color(false);

    char *output = capture_void_call(call_defer_ordered);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "Shell: bash\nCPU: first\nRAM: second\n");
    free(output);
}

static void test_defer_color(void)
{
    cfg_set_color(true);

    char *output = capture_void_call(call_defer_color);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "\x1b[1mCPU\x1b[0m: first\n");
    free(output);

    cfg_set_color(false);
}

static void test_defer_repeated(void)
{
    cfg_set_color(false);

    char *output = capture_void_call(call_defer_repeated);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "CPU: one\nRAM: two\n");
    free(output);
}

static void test_defer_large(void)
{
    cfg_set_color(false);

    char *output = capture_void_call(call_defer_large);
    TEST_CHECK(output != NULL);
    if (output != NULL) {
        TEST_CHECK(strlen(output) == 7 + 7000 + 1);
        TEST_CHECK(strncmp(output, "Label: xxx", 10) == 0);
        TEST_CHECK(output[strlen(output) - 1] == '\n');
    }
    free(output);
}

int main(void)
{
    test_print_info();
    test_render_header();
    test_help();
    test_version();
    test_color_output();
    test_defer_order();
    test_defer_color();
    test_defer_repeated();
    test_defer_large();

    return test_finish("ui");
}
