/* SPDX-License-Identifier: MIT */

#include "pal/hardware_os.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <mntent.h>

#include <sys/statvfs.h>

#include "../support/test_framework.h"
#include "../support/test_helpers.h"

/* Include the translation unit to exercise its static helpers directly. */
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../../src/platform/linux-common/hardware.c"

static void test_valid_mount(void)
{
    struct mntent entry = {0};

    entry.mnt_fsname = "/dev/sda1";
    entry.mnt_dir = "/";
    entry.mnt_type = "ext4";
    TEST_CHECK(is_valid_mount(&entry));

    entry.mnt_fsname = "/dev/mapper/vg-root";
    entry.mnt_dir = "/home";
    TEST_CHECK(is_valid_mount(&entry));

    entry.mnt_fsname = "/dev/loop0";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_fsname = "tmpfs";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_fsname = "/dev/sda1";
    entry.mnt_type = "fuse";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_type = "fuse.sshfs";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_type = "erofs";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_type = "ext4";
    entry.mnt_dir = "/boot";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_dir = "/boot/efi";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_dir = "/bootloader";
    TEST_CHECK(is_valid_mount(&entry));

    entry.mnt_dir = "/run/user/1000";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_dir = "/var/lib";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_dir = "/varbackup";
    TEST_CHECK(is_valid_mount(&entry));

    entry.mnt_dir = "/mnt/wslg/distro";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_dir = "/apex";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_dir = "/bootstrap-apex";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_dir = "/.";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_dir = "/mnt/data";
    TEST_CHECK(is_valid_mount(&entry));

#ifndef __ANDROID__
    entry.mnt_fsname = "overlay";
    entry.mnt_dir = "/";
    entry.mnt_type = "overlay";
    TEST_CHECK(is_valid_mount(&entry));

    entry.mnt_dir = "/mnt/overlay";
    TEST_CHECK(!is_valid_mount(&entry));

    entry.mnt_fsname = "rootfs";
    entry.mnt_dir = "/";
    entry.mnt_type = "rootfs";
    TEST_CHECK(!is_valid_mount(&entry));
#endif
}

static void test_mount_directory(void)
{
    char dir_template[] = "/tmp/textfetch-mount-XXXXXX";
    char *dir_path = mkdtemp(dir_template);

    TEST_CHECK(dir_path != NULL);
    if (dir_path != NULL) {
        TEST_CHECK(is_mount_directory(dir_path));
        TEST_CHECK(rmdir(dir_path) == 0);
    }

    char *file_path = test_write_temp_file("mount\n");
    TEST_CHECK(file_path != NULL);
    if (file_path != NULL) {
        TEST_CHECK(!is_mount_directory(file_path));
        unlink(file_path);
        free(file_path);
    }

    TEST_CHECK(!is_mount_directory("/nonexistent/textfetch-mount"));
    TEST_CHECK(!is_mount_directory(NULL));
}

static void test_mount_dedup_set(void)
{
    string_set_t *seen = strset_create(4);
    TEST_CHECK(seen != NULL);
    if (!seen) {
        return;
    }

    TEST_CHECK(!strset_contains(seen, "/dev/block/dm-5"));
    TEST_CHECK(strset_add(seen, "/dev/block/dm-5"));
    TEST_CHECK(strset_contains(seen, "/dev/block/dm-5"));
    TEST_CHECK(!strset_add(seen, "/dev/block/dm-5"));

    strset_destroy(seen);
}

static void test_print_disk(void)
{
    struct statvfs fs = {0};
    struct mntent entry = {0};
    test_capture_t capture = {0};

    entry.mnt_type = "ext4";

    fs.f_frsize = 4096;
    fs.f_blocks = 1000;
    fs.f_bfree = 500;

    TEST_CHECK(test_capture_begin(&capture));
    hw_print_disk("/test", &fs, &entry);
    char *output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "Disk (/test): 1.95 MiB / 3.91 MiB (50%) [ext4]\n");
    free(output);

    fs.f_frsize = 0;
    fs.f_blocks = 0;
    fs.f_bfree = 0;
    entry.mnt_type = "xfs";

    TEST_CHECK(test_capture_begin(&capture));
    hw_print_disk("/empty", &fs, &entry);
    output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "Disk (/empty): 0.00 B / 0.00 B (0%) [xfs]\n");
    free(output);
}

static void test_print_memory(void)
{
    mem_info_t mem = {
        .ram_size = 1024ULL * 1024ULL * 1024ULL,
        .ram_used = 512ULL * 1024ULL * 1024ULL,
        .swap_size = 2ULL * 1024ULL * 1024ULL * 1024ULL,
        .swap_used = 0,
    };
    test_capture_t capture = {0};

    TEST_CHECK(test_capture_begin(&capture));
    hw_print_mem_info(MEM_RAM, &mem);
    char *output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "RAM: 0.50 GiB / 1.00 GiB (50%)\n");
    free(output);

    TEST_CHECK(test_capture_begin(&capture));
    hw_print_mem_info(MEM_SWAP, &mem);
    output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "Swap: 0.00 GiB / 2.00 GiB (0%)\n");
    free(output);

    mem.swap_size = 0;
    mem.swap_used = 0;

    TEST_CHECK(test_capture_begin(&capture));
    hw_print_mem_info(MEM_SWAP, &mem);
    output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "Swap: Unused\n");
    free(output);

    mem.swap_size = 2ULL * 1024ULL * 1024ULL * 1024ULL;

    TEST_CHECK(test_capture_begin(&capture));
    hw_print_mem_info((mem_flags_t)(MEM_RAM | MEM_SWAP), &mem);
    output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "RAM: 0.50 GiB / 1.00 GiB (50%)\n"
                        "Swap: 0.00 GiB / 2.00 GiB (0%)\n");
    free(output);

    TEST_CHECK(test_capture_begin(&capture));
    hw_print_mem_info((mem_flags_t)0, &mem);
    output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "");
    free(output);
}

static void test_meminfo_parsing(void)
{
    char without_available[] = "MemTotal:       1000 kB\n"
                               "MemFree:         100 kB\n"
                               "Buffers:          50 kB\n"
                               "Cached:          200 kB\n"
                               "SReclaimable:     50 kB\n"
                               "SwapTotal:       500 kB\n"
                               "SwapFree:        200 kB\n";
    mem_info_t mem = {0};
    mem_flags_t flags = 0;

    FILE *fp = fmemopen(without_available, strlen(without_available), "r");
    TEST_CHECK(fp != NULL);
    if (fp) {
        hw_parse_meminfo(fp, &mem, &flags);
        fclose(fp);
    }

    TEST_CHECK((flags & MEM_RAM) != 0);
    TEST_CHECK(mem.ram_size == 1000ULL * BYTES_PER_KIB);
    TEST_CHECK(mem.ram_used == 600ULL * BYTES_PER_KIB);
    TEST_CHECK((flags & MEM_SWAP) != 0);
    TEST_CHECK(mem.swap_used == 300ULL * BYTES_PER_KIB);

    char with_available[] = "MemTotal:       1000 kB\n"
                            "MemAvailable:    250 kB\n"
                            "MemFree:         100 kB\n"
                            "Buffers:          50 kB\n"
                            "Cached:          200 kB\n";
    memset(&mem, 0, sizeof(mem));
    flags = 0;

    fp = fmemopen(with_available, strlen(with_available), "r");
    TEST_CHECK(fp != NULL);
    if (fp) {
        hw_parse_meminfo(fp, &mem, &flags);
        fclose(fp);
    }

    TEST_CHECK((flags & MEM_RAM) != 0);
    TEST_CHECK(mem.ram_used == 750ULL * BYTES_PER_KIB);
    TEST_CHECK((flags & MEM_SWAP) == 0);
    TEST_CHECK(mem.swap_size == 0);
    TEST_CHECK(mem.swap_used == 0);

    char no_swap[] = "MemTotal:       1000 kB\n"
                     "MemFree:         100 kB\n"
                     "Buffers:          50 kB\n"
                     "Cached:          200 kB\n"
                     "SReclaimable:     50 kB\n"
                     "SwapTotal:         0 kB\n"
                     "SwapFree:          0 kB\n";
    memset(&mem, 0, sizeof(mem));
    flags = 0;

    fp = fmemopen(no_swap, strlen(no_swap), "r");
    TEST_CHECK(fp != NULL);
    if (fp) {
        hw_parse_meminfo(fp, &mem, &flags);
        fclose(fp);
    }

    TEST_CHECK((flags & MEM_SWAP) != 0);
    TEST_CHECK(mem.swap_size == 0);
    TEST_CHECK(mem.swap_used == 0);

    test_capture_t capture = {0};
    TEST_CHECK(test_capture_begin(&capture));
    hw_print_mem_info((mem_flags_t)(flags & MEM_SWAP), &mem);
    char *output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_EQ(output, "Swap: Unused\n");
    free(output);
}

static void test_actual_memory(void)
{
    test_capture_t capture = {0};

    TEST_CHECK(test_capture_begin(&capture));
    hw_get_mem_info();
    char *output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    TEST_STR_CONTAINS(output, "RAM: ");
    free(output);
}

static void test_actual_drives(void)
{
    test_capture_t capture = {0};

    TEST_CHECK(test_capture_begin(&capture));
    hw_get_drives_info();
    char *output = test_capture_end(&capture);
    TEST_CHECK(output != NULL);
    if (output && output[0] != '\0') {
        TEST_STR_CONTAINS(output, "Disk (");
    }
    free(output);
}

int main(void)
{
    test_valid_mount();
    test_mount_directory();
    test_mount_dedup_set();
    test_print_disk();
    test_print_memory();
    test_meminfo_parsing();
    test_actual_memory();
    test_actual_drives();

    return test_finish("linux_common_hardware");
}
