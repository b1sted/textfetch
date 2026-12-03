/* SPDX-License-Identifier: MIT */

#include "pal/system_os.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <dirent.h>
#include <errno.h>
#include <unistd.h>

#include <sys/sysinfo.h>
#include <sys/utsname.h>

#include "defs.h"
#include "sys_utils.h"
#include "system.h"

/* Virtual filesystem path exposing one directory per process. */
#define PROC_PATH "/proc/"

/* Snapshot of the system load averages and task counts. */
#define LOADAVG_PATH "/proc/loadavg"

/* Status file exposing the PID namespace mapping of the current process. */
#define SELF_STATUS_PATH "/proc/self/status"

/* Field listing one PID per nested PID namespace, innermost last. */
#define NSPID_FIELD "NSpid:"

/* sysinfo.procs is a 16-bit field; UINT16_MAX marks a saturated counter. */
#define SYSINFO_PROCS_LIMIT UINT16_MAX

/**
 * Counts the processes visible through /proc.
 *
 * @param out_count Destination for the number of process directories.
 * @return true when the directory was read without errors.
 */
static bool sys_count_processes(uint32_t *out_count)
{
    if (out_count == NULL) {
        return false;
    }

    *out_count = 0;

    DIR *proc_dir = opendir(PROC_PATH);
    if (proc_dir == NULL) {
        V_PRINTF("[ERROR] opendir %s failed: %s\n", PROC_PATH, strerror(errno));
        return false;
    }

    uint32_t count = 0;
    errno = 0;
    struct dirent *entry = NULL;
    while ((entry = readdir(proc_dir)) != NULL) {
        if (util_is_numeric_string(entry->d_name)) {
            count++;
        }
    }

    bool ok = (errno == 0);
    if (!ok) {
        V_PRINTF("[ERROR] readdir %s failed: %s\n", PROC_PATH, strerror(errno));
    }

    if (closedir(proc_dir) != 0) {
        V_PRINTF("[ERROR] closedir %s failed: %s\n", PROC_PATH, strerror(errno));
        ok = false;
    }

    *out_count = count;
    return ok;
}

/**
 * Reads the total number of threads in the system.
 *
 * The fourth field of /proc/loadavg is "running/total", where "total" is the
 * kernel task counter (one task per thread, process leaders included). Unlike
 * the 16-bit sysinfo.procs field, this counter does not overflow on large
 * systems.
 *
 * @param out_count Destination for the total thread count.
 * @return true when the value was read and parsed successfully.
 */
static bool sys_read_total_threads(uint32_t *out_count)
{
    if (out_count == NULL) {
        return false;
    }

    *out_count = 0;

    FILE *file = fopen(LOADAVG_PATH, "r");
    if (file == NULL) {
        if (errno == EACCES || errno == EPERM) {
            V_PRINTF("[INFO] %s is restricted: %s\n", LOADAVG_PATH, strerror(errno));
        } else {
            V_PRINTF("[ERROR] fopen %s failed: %s\n", LOADAVG_PATH, strerror(errno));
        }
        return false;
    }

    char line[SMALL_BUFFER] = {0};
    bool read_ok = (fgets(line, sizeof(line), file) != NULL);

    if (fclose(file) != 0) {
        V_PRINTF("[ERROR] fclose %s failed: %s\n", LOADAVG_PATH, strerror(errno));
        return false;
    }

    if (!read_ok) {
        V_PRINTF("[ERROR] reading %s failed\n", LOADAVG_PATH);
        return false;
    }

    /* The only slash separates the runnable and total task counts. */
    const char *slash = strchr(line, '/');
    if (slash == NULL) {
        V_PRINTF("[ERROR] parsing %s failed\n", LOADAVG_PATH);
        return false;
    }

    errno = 0;
    char *end = NULL;
    uintmax_t total = strtoumax(slash + 1, &end, 10);
    if (errno != 0 || end == slash + 1 || (*end != '\0' && !isspace((unsigned char)*end)) ||
        total > UINT32_MAX) {
        V_PRINTF("[ERROR] parsing %s failed\n", LOADAVG_PATH);
        return false;
    }

    *out_count = (uint32_t)total;
    return true;
}

/**
 * Checks whether an NSpid line belongs to a nested PID namespace.
 *
 * Since Linux 4.1, /proc/self/status exposes one PID per PID namespace in the
 * NSpid field, ordered from the root namespace to the current one. More than
 * one numeric token therefore means the process runs in a nested namespace.
 *
 * @param line A single line from /proc/self/status.
 * @return true when the line contains two or more PIDs.
 */
static bool sys_nspid_line_is_nested(const char *line)
{
    if (line == NULL) {
        return false;
    }

    const char *cursor = line;
    while (isspace((unsigned char)*cursor)) {
        cursor++;
    }

    const size_t field_len = strlen(NSPID_FIELD);
    if (strncmp(cursor, NSPID_FIELD, field_len) != 0) {
        return false;
    }
    cursor += field_len;

    uint32_t count = 0;
    while (*cursor != '\0') {
        while (isspace((unsigned char)*cursor)) {
            cursor++;
        }
        if (!isdigit((unsigned char)*cursor)) {
            break;
        }
        count++;
        while (isdigit((unsigned char)*cursor)) {
            cursor++;
        }
    }

    return count > 1;
}

/**
 * Detects whether the current process runs in a nested PID namespace.
 *
 * @return true when /proc/self/status reports more than one NSpid value.
 */
static bool sys_pid_namespace_is_nested(void)
{
    FILE *file = fopen(SELF_STATUS_PATH, "r");
    if (file == NULL) {
        V_PRINTF("[INFO] fopen %s failed: %s\n", SELF_STATUS_PATH, strerror(errno));
        return false;
    }

    char line[MEDIUM_BUFFER] = {0};
    bool nested = false;
    while (fgets(line, sizeof(line), file) != NULL) {
        const char *cursor = line;
        while (isspace((unsigned char)*cursor)) {
            cursor++;
        }
        if (strncmp(cursor, NSPID_FIELD, strlen(NSPID_FIELD)) == 0) {
            nested = sys_nspid_line_is_nested(line);
            break;
        }
    }

    if (fclose(file) != 0) {
        V_PRINTF("[ERROR] fclose %s failed: %s\n", SELF_STATUS_PATH, strerror(errno));
    }

    return nested;
}

/**
 * Applies process and thread counters for a nested PID namespace.
 *
 * The process list is limited to the container, while /proc/loadavg and
 * sysinfo() report host-wide task totals. Keep the counters separate so the
 * output never pairs a container process count with a host thread count.
 *
 * @param procs Visible process count.
 * @param have_total Whether /proc/loadavg supplied total_threads.
 * @param total_threads Host-wide task count from /proc/loadavg.
 * @param sysinfo_threads Task total reported by sysinfo(), or zero.
 * @param sysinfo_saturated Whether sysinfo_threads hit the 16-bit limit.
 */
static void sys_apply_container_task_stats(uint32_t procs, bool have_total, uint32_t total_threads,
                                           uint32_t sysinfo_threads, bool sysinfo_saturated)
{
    sys_data.procs = procs;
    sys_data.threads = 0;
    sys_data.threads_system_wide = false;
    sys_data.threads_saturated = false;

    if (have_total) {
        sys_data.threads = total_threads;
        sys_data.threads_system_wide = true;
        return;
    }

    if (sysinfo_threads > 0) {
        sys_data.threads = sysinfo_threads;
        sys_data.threads_system_wide = true;
        sys_data.threads_saturated = sysinfo_saturated;
    }
}

/**
 * Populates the process and thread counters.
 *
 * A process is a top-level /proc entry, while threads are all kernel tasks and
 * therefore include one thread per process. Full counters are available only
 * when both /proc/loadavg and the process list are visible. Running as root or
 * from an adb shell makes them readable, so the normal path needs no extra
 * probe or helper process.
 *
 * Inside a container /proc only exposes the container's processes, while
 * /proc/loadavg and sysinfo() often report host-wide task totals. The NSpid
 * field detects that mismatch so the two counters are never mixed.
 *
 * Android mounts /proc with hidepid and blocks /proc/loadavg for ordinary
 * apps. There the visible process count and the system-wide task counter are
 * not comparable, so the task counter is reported alone instead of being
 * paired with a partial process count.
 *
 * @param sysinfo_threads Task total reported by sysinfo(), or zero.
 */
static void sys_get_task_stats(const uint32_t sysinfo_threads)
{
    sys_data.procs = 0;
    sys_data.threads = 0;
    sys_data.threads_system_wide = false;
    sys_data.threads_saturated = false;

    /*
     * sysinfo.procs is a 16-bit field. At its maximum the counter is saturated
     * (or truncated after wrapping), so the value is only a lower bound and
     * must not be reported as an exact task count.
     */
    bool sysinfo_saturated = (sysinfo_threads >= SYSINFO_PROCS_LIMIT);
    if (sysinfo_saturated) {
        V_PRINTF("[WARN] sysinfo task counter reached the 16-bit limit (%" PRIu32 ")\n",
                 sysinfo_threads);
    }

    uint32_t total_threads = 0;
    bool have_total = sys_read_total_threads(&total_threads);
    bool full_proc = (access("/proc/1", F_OK) == 0);
    bool nested_pid_ns = full_proc && sys_pid_namespace_is_nested();

    if (nested_pid_ns) {
        if (!sys_count_processes(&sys_data.procs)) {
            return;
        }
        sys_apply_container_task_stats(sys_data.procs, have_total, total_threads, sysinfo_threads,
                                       sysinfo_saturated);
        return;
    }

    if (have_total && full_proc) {
        if (!sys_count_processes(&sys_data.procs)) {
            return;
        }

        /* Every process has at least one thread; a smaller total means that the
         * process list and the task counter were sampled at different times. */
        if (total_threads >= sys_data.procs) {
            sys_data.threads = total_threads;
        } else {
            V_PRINTF("[ERROR] inconsistent task counters: %" PRIu32 " processes, %" PRIu32
                     " threads\n",
                     sys_data.procs, total_threads);
        }
        return;
    }

#if defined(__ANDROID__)
    /*
     * Without full /proc access, only sysinfo() exposes a system-wide task
     * count. Report it on its own; counting visible /proc entries here would
     * mix the caller's processes with the whole system.
     */
    (void)full_proc;
    if (sysinfo_threads > 0) {
        sys_data.threads = sysinfo_threads;
        sys_data.threads_system_wide = true;
        sys_data.threads_saturated = sysinfo_saturated;
    }
#else
    if (!sys_count_processes(&sys_data.procs)) {
        return;
    }

    if (full_proc && !sysinfo_saturated && sysinfo_threads > 0 &&
        sysinfo_threads >= sys_data.procs) {
        sys_data.threads = sysinfo_threads;
    }
#endif
}

#ifdef TF_TEST
bool sys_test_nspid_line_is_nested(const char *line);
void sys_test_apply_container_task_stats(uint32_t procs, bool have_total, uint32_t total_threads,
                                         uint32_t sysinfo_threads, bool sysinfo_saturated);

bool sys_test_nspid_line_is_nested(const char *line) { return sys_nspid_line_is_nested(line); }

void sys_test_apply_container_task_stats(uint32_t procs, bool have_total, uint32_t total_threads,
                                         uint32_t sysinfo_threads, bool sysinfo_saturated)
{
    sys_apply_container_task_stats(procs, have_total, total_threads, sysinfo_threads,
                                   sysinfo_saturated);
}
#endif

void sys_init(void)
{
    const char *fallback = "unknown";
    struct utsname uts = {0};
    struct sysinfo si = {0};

    bool uname_ok = (uname(&uts) == 0);
    if (!uname_ok) {
        V_PRINTF("[ERROR] uname failed: %s\n", strerror(errno));
    }

    snprintf(sys_data.sysname, sizeof(sys_data.sysname), "%s", uname_ok ? uts.sysname : fallback);
    snprintf(sys_data.nodename, sizeof(sys_data.nodename), "%s",
             uname_ok ? uts.nodename : fallback);
    snprintf(sys_data.release, sizeof(sys_data.release), "%s", uname_ok ? uts.release : fallback);
    snprintf(sys_data.machine, sizeof(sys_data.machine), "%s", uname_ok ? uts.machine : fallback);

    bool sysinfo_ok = (sysinfo(&si) == 0);
    if (!sysinfo_ok) {
        V_PRINTF("[ERROR] sysinfo failed: %s\n", strerror(errno));
    }

    sys_data.uptime = sysinfo_ok ? (uint64_t)si.uptime : 0;

    sys_get_task_stats(sysinfo_ok ? (uint32_t)si.procs : 0);
}
