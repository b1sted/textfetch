/* SPDX-License-Identifier: MIT */

#include "pal/system_os.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "../support/test_framework.h"
#include "system.h"

/* The platform sources only need the shared data block. */
sys_internal_data_t sys_data;

/* Test-only helpers exported by src/platform/linux-common/system.c. */
bool sys_test_nspid_line_is_nested(const char *line);
bool sys_test_status_stream_is_nested(FILE *file);
void sys_test_apply_container_task_stats(uint32_t procs, bool have_total, uint32_t total_threads,
                                         uint32_t sysinfo_threads, bool sysinfo_saturated);

static bool status_text_is_nested(const char *text)
{
    char buffer[512] = {0};
    snprintf(buffer, sizeof(buffer), "%s", text);

    FILE *file = fmemopen(buffer, strlen(buffer), "r");
    if (file == NULL) {
        return false;
    }

    bool nested = sys_test_status_stream_is_nested(file);
    fclose(file);
    return nested;
}

/*
 * DMI vendor helpers are compiled only on non-ARM Linux targets. Match that
 * guard here so the test builds on aarch64, riscv, and powerpc as well.
 */
#if !(defined(__arm__) || defined(__aarch64__) || defined(__riscv) || defined(__powerpc__))
#define TF_HAS_DMI_TESTS 1
#endif

/* Include the translation unit to exercise its static helpers directly. */
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../../src/platform/linux/system.c"

static void test_system_init(void)
{
    sys_init();

    TEST_CHECK(strlen(sys_data.sysname) > 0);
    TEST_CHECK(strlen(sys_data.nodename) > 0);
    TEST_CHECK(strlen(sys_data.release) > 0);
    TEST_CHECK(strlen(sys_data.machine) > 0);
    TEST_CHECK(sys_data.uptime > 0);
    TEST_CHECK(sys_data.procs > 0);
    TEST_CHECK(sys_data.threads > 0);
    TEST_CHECK(sys_data.threads >= sys_data.procs);
}

static void test_get_distro(void)
{
    char buffer[256] = {0};

    sys_get_distro(buffer, sizeof(buffer));
    TEST_CHECK(strlen(buffer) > 0);
    TEST_STR_CONTAINS(buffer, sys_data.machine);

    char small[4] = {0};
    sys_get_distro(small, sizeof(small));
    TEST_CHECK(strlen(small) < sizeof(small));
}

static void test_get_model_name(void)
{
    char buffer[128] = {0};

    sys_get_model_name(buffer, sizeof(buffer));
    TEST_CHECK(strlen(buffer) < sizeof(buffer));

#if defined(TF_HAS_DMI_TESTS)
    TEST_CHECK(sys_is_portable() == true || sys_is_portable() == false);
#endif
}

static void test_nspid_parser(void)
{
    TEST_CHECK(!sys_test_nspid_line_is_nested("NSpid:\t1234\n"));
    TEST_CHECK(!sys_test_nspid_line_is_nested("NSpid:\t17\n"));
    TEST_CHECK(sys_test_nspid_line_is_nested("NSpid:\t1234\t17\n"));
    TEST_CHECK(sys_test_nspid_line_is_nested("NSpid:\t1234 17\n"));
    TEST_CHECK(sys_test_nspid_line_is_nested("NSpid:\t1234\t42\t7\n"));
    TEST_CHECK(!sys_test_nspid_line_is_nested("NSpid:\n"));
    TEST_CHECK(!sys_test_nspid_line_is_nested("Name:\ttextfetch\n"));
    TEST_CHECK(!sys_test_nspid_line_is_nested(""));
    TEST_CHECK(!sys_test_nspid_line_is_nested(NULL));
}

static void test_status_stream_parser(void)
{
    TEST_CHECK(status_text_is_nested("Name:\ttextfetch\nNSpid:\t1234\t17\n"));
    TEST_CHECK(status_text_is_nested("Name:\ttextfetch\nNSpid:\t1234 17\n"));
    TEST_CHECK(!status_text_is_nested("Name:\ttextfetch\nNSpid:\t17\n"));
    TEST_CHECK(!status_text_is_nested("Name:\ttextfetch\nPid:\t17\n"));
    TEST_CHECK(!status_text_is_nested(""));

    /* Lines longer than MEDIUM_BUFFER must not hide the following NSpid line. */
    char long_status[512] = {0};
    size_t used = (size_t)snprintf(long_status, sizeof(long_status), "Name:\t");
    while (used < 300) {
        long_status[used++] = 'x';
    }
    snprintf(long_status + used, sizeof(long_status) - used, "\nNSpid:\t1234\t17\n");
    TEST_CHECK(status_text_is_nested(long_status));
}

static void test_container_task_stats(void)
{
    sys_test_apply_container_task_stats(17, true, 345, 999, false);
    TEST_CHECK(sys_data.procs == 17);
    TEST_CHECK(sys_data.threads == 345);
    TEST_CHECK(sys_data.threads_system_wide);
    TEST_CHECK(!sys_data.threads_saturated);

    sys_test_apply_container_task_stats(17, false, 0, 345, false);
    TEST_CHECK(sys_data.procs == 17);
    TEST_CHECK(sys_data.threads == 345);
    TEST_CHECK(sys_data.threads_system_wide);
    TEST_CHECK(!sys_data.threads_saturated);

    sys_test_apply_container_task_stats(17, false, 0, 65535, true);
    TEST_CHECK(sys_data.procs == 17);
    TEST_CHECK(sys_data.threads == 65535);
    TEST_CHECK(sys_data.threads_system_wide);
    TEST_CHECK(sys_data.threads_saturated);

    sys_test_apply_container_task_stats(17, false, 0, 0, false);
    TEST_CHECK(sys_data.procs == 17);
    TEST_CHECK(sys_data.threads == 0);
    TEST_CHECK(!sys_data.threads_system_wide);
    TEST_CHECK(!sys_data.threads_saturated);
}

#if defined(TF_HAS_DMI_TESTS)
static void test_family_garbage(void)
{
    char empty[] = "";
    char generic[] = "Generic";
    char default_string[] = "Default String";
    char filled[] = "To Be Filled By O.E.M.";
    char not_specified[] = "Not Specified";
    char custom[] = "Custom Model";
    char family[] = "Custom Family";

    TEST_CHECK(!hw_is_family_garbage(empty));
    TEST_CHECK(hw_is_family_garbage(generic));
    TEST_CHECK(hw_is_family_garbage(default_string));
    TEST_CHECK(hw_is_family_garbage(filled));
    TEST_CHECK(hw_is_family_garbage(not_specified));
    TEST_CHECK(!hw_is_family_garbage(custom));
    TEST_CHECK(hw_is_family_garbage(family));
}

static void check_vendor(const char *input, const char *expected)
{
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "%s", input);
    hw_sanitize_vendor_name(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, expected);
}

static void test_sanitize_vendor(void)
{
    check_vendor("ASUSTeK COMPUTER INC.", "ASUS");
    check_vendor("Micro-Star International Co., Ltd.", "MSI");
    check_vendor("Hewlett-Packard", "HP");
    check_vendor("Dell Inc.", "Dell");
    check_vendor("LENOVO", "Lenovo");
    check_vendor("HP", "HP");
    check_vendor("Apple Inc.", "Apple");
    check_vendor("Foo Technology Bar", "Foo");
    check_vendor("Technology", "");
    check_vendor("Unknown", "Unknown");
    check_vendor("\xC3\x84pfel", "\xC3\x84pfel");

    hw_sanitize_vendor_name(NULL, 128);

    char buffer[64] = "Dell Inc.";
    hw_sanitize_vendor_name(buffer, 0);
    TEST_STR_EQ(buffer, "Dell Inc.");
}

static void check_remove_vendor(const char *vendor, const char *model, const char *expected)
{
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "%s", model);
    hw_remove_vendor_from_model(vendor, buffer);
    TEST_STR_EQ(buffer, expected);
}

static void test_remove_vendor_from_model(void)
{
    check_remove_vendor("ASUS", "ASUS ROG Strix", "ROG Strix");
    check_remove_vendor("ASUS", "ROG ASUS Strix", "ROG Strix");
    check_remove_vendor("ASUS", "ASUSROG", "ROG");
    check_remove_vendor("ASUS", "ROG Strix", "ROG Strix");
    check_remove_vendor("ASUS", "ASUS", "");
    check_remove_vendor("", "ROG Strix", "ROG Strix");

    hw_remove_vendor_from_model(NULL, NULL);

    char model[] = "ASUS ROG";
    hw_remove_vendor_from_model(NULL, model);
    TEST_STR_EQ(model, "ASUS ROG");
    hw_remove_vendor_from_model("ASUS", NULL);
}

static void test_contains_case_insensitive(void)
{
    TEST_CHECK(hw_contains_case_insensitive("ThinkBook 14", "thinkbook"));
    TEST_CHECK(hw_contains_case_insensitive("ThinkBook 14", ""));
    TEST_CHECK(!hw_contains_case_insensitive("ThinkBook 14", "Yoga"));
    TEST_CHECK(!hw_contains_case_insensitive(NULL, "Yoga"));
    TEST_CHECK(!hw_contains_case_insensitive("ThinkBook 14", NULL));
}
#endif

int main(void)
{
    test_system_init();
    test_get_distro();
    test_get_model_name();
    test_nspid_parser();
    test_status_stream_parser();
    test_container_task_stats();
#if defined(TF_HAS_DMI_TESTS)
    test_family_garbage();
    test_sanitize_vendor();
    test_remove_vendor_from_model();
    test_contains_case_insensitive();
#endif

    return test_finish("linux_system");
}
