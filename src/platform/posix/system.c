/* SPDX-License-Identifier: MIT */

#include "pal/system_os.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <errno.h>
#include <inttypes.h>

#include <pwd.h>
#include <unistd.h>

#include <sys/types.h>

#include "defs.h"
#include "sys_utils.h"

/**
 * Validates a user name read from the environment.
 *
 * Environment variables are not trusted input, so only conservative POSIX
 * user name characters are accepted. Anything else falls back to the account
 * database.
 *
 * @param value Candidate user name.
 * @param buf_size Capacity of the destination buffer.
 * @return true when the value is safe to print as a user name.
 */
static bool sys_identity_env_name(const char *value, const size_t buf_size)
{
    if (value == NULL || value[0] == '\0' || strlen(value) >= buf_size) {
        return false;
    }

    for (const unsigned char *cursor = (const unsigned char *)value; *cursor != '\0'; cursor++) {
        if (!isalnum(*cursor) && *cursor != '.' && *cursor != '_' && *cursor != '-' &&
            *cursor != '+' && *cursor != '$') {
            return false;
        }
    }

    return true;
}

/**
 * Looks up a user name in /etc/passwd and returns its numeric UID.
 *
 * This is a local-only check used to reject stale environment values (for
 * example USER=root inherited by a non-root container). It deliberately does
 * not consult NSS, so directory-service users are reported as "not found"
 * and remain eligible for the environment fast path.
 *
 * @param name User name to find.
 * @param out_uid Destination for the UID from the matching entry.
 * @return true when the name exists in /etc/passwd.
 */
static bool sys_passwd_name_uid(const char *name, uid_t *out_uid)
{
    FILE *fp = NULL;
    char line[LINE_BUFFER] = {0};
    bool found = false;

    if (name == NULL || out_uid == NULL) {
        return false;
    }

    fp = fopen("/etc/passwd", "r");
    if (fp == NULL) {
        return false;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *password_sep = strchr(line, ':');
        if (password_sep == NULL) {
            continue;
        }

        size_t name_len = (size_t)(password_sep - line);
        if (name_len != strlen(name) || strncmp(line, name, name_len) != 0) {
            continue;
        }

        char *uid_start = strchr(password_sep + 1, ':');
        if (uid_start == NULL) {
            continue;
        }
        uid_start++;

        errno = 0;
        char *end = NULL;
        uintmax_t value = strtoumax(uid_start, &end, 10);
        if (errno == 0 && end != uid_start && *end == ':' && value <= (uintmax_t)(uid_t)-1) {
            *out_uid = (uid_t)value;
            found = true;
        }
        break;
    }

    if (fclose(fp) != 0) {
        V_PRINTF("[ERROR] fclose /etc/passwd failed: %s\n", strerror(errno));
    }

    return found;
}

/**
 * Looks up a user name in /etc/passwd by numeric UID.
 *
 * This local-only lookup lets static builds resolve local accounts without
 * pulling in the NSS dlopen machinery used by getpwuid(). Directory-service
 * users that exist only in NSS are reported as "not found".
 *
 * @param uid User ID to find.
 * @param out_buf Destination for the user name.
 * @param buf_size Capacity of @p out_buf.
 * @return true when the UID exists in /etc/passwd and was copied.
 */
static bool sys_passwd_uid_name(uid_t uid, char *out_buf, size_t buf_size)
{
    FILE *fp = NULL;
    char line[LINE_BUFFER] = {0};
    bool found = false;

    if (out_buf == NULL || buf_size == 0) {
        return false;
    }

    out_buf[0] = '\0';

    fp = fopen("/etc/passwd", "r");
    if (fp == NULL) {
        return false;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *name_sep = strchr(line, ':');
        if (name_sep == NULL) {
            continue;
        }

        char *uid_start = strchr(name_sep + 1, ':');
        if (uid_start == NULL) {
            continue;
        }
        uid_start++;

        errno = 0;
        char *end = NULL;
        uintmax_t value = strtoumax(uid_start, &end, 10);
        if (errno != 0 || end == uid_start || *end != ':' || value != (uintmax_t)uid) {
            continue;
        }

        size_t name_len = (size_t)(name_sep - line);
        if (name_len >= buf_size) {
            name_len = buf_size - 1;
        }
        memcpy(out_buf, line, name_len);
        out_buf[name_len] = '\0';
        found = (name_len > 0);
        break;
    }

    if (fclose(fp) != 0) {
        V_PRINTF("[ERROR] fclose /etc/passwd failed: %s\n", strerror(errno));
    }

    return found;
}

/**
 * Resolves the current user name from USER or LOGNAME without NSS.
 *
 * The environment is only consulted when the real and effective IDs match, so
 * sudo and setuid processes still resolve the account that owns the process.
 * Values that exist in /etc/passwd under a different UID are rejected, which
 * catches stale names inherited by containers.
 *
 * @param out_buf Destination for the user name.
 * @param buf_size Capacity of @p out_buf.
 * @return true when a usable environment user name was found.
 */
static bool sys_identity_from_env(char *out_buf, const size_t buf_size)
{
    static const char *const names[] = {"USER", "LOGNAME", NULL};
    uid_t uid = geteuid();

    for (size_t i = 0; names[i] != NULL; i++) {
        const char *value = getenv(names[i]);
        uid_t passwd_uid = 0;

        if (value == NULL || !sys_identity_env_name(value, buf_size)) {
            continue;
        }

        /* "root" always belongs to UID 0; reject it for any other account. */
        if (uid != 0 && strcmp(value, "root") == 0) {
            V_PRINTF("[WARNING] Ignoring %s=root for non-root UID %" PRIuMAX "\n", names[i],
                     (uintmax_t)uid);
            continue;
        }

        if (sys_passwd_name_uid(value, &passwd_uid) && passwd_uid != uid) {
            V_PRINTF("[WARNING] Ignoring %s=%s: UID %" PRIuMAX " does not match %" PRIuMAX "\n",
                     names[i], value, (uintmax_t)passwd_uid, (uintmax_t)uid);
            continue;
        }

        snprintf(out_buf, buf_size, "%s", value);
        return true;
    }

    return false;
}

void sys_get_identity(char *out_buf, const size_t buf_size)
{
    if (!out_buf || buf_size == 0) {
        V_PRINTF("[ERROR] %s: invalid arguments\n", __func__);
        return;
    }

    uid_t uid = geteuid();

    /*
     * Avoid an NSS lookup on the common path. USER/LOGNAME are cheap and are
     * normally correct for interactive and non-sudo invocations; the passwd
     * lookup remains the source of truth when the IDs differ or the value is
     * unsafe.
     */
    if (geteuid() == getuid() && sys_identity_from_env(out_buf, buf_size)) {
        return;
    }

#ifdef TF_STATIC
    /*
     * Static glibc cannot safely dlopen NSS modules, so resolve local accounts
     * directly and use a stable fallback for directory-service users.
     */
    if (sys_passwd_uid_name(uid, out_buf, buf_size)) {
        return;
    }

    V_PRINTF("[WARNING] no /etc/passwd entry for UID %" PRIuMAX "; using \"unknown\"\n",
             (uintmax_t)uid);
    snprintf(out_buf, buf_size, "unknown");
#else
    struct passwd *pwd = NULL;

    /* Prefer the local database, then fall back to NSS for directory users. */
    if (sys_passwd_uid_name(uid, out_buf, buf_size)) {
        return;
    }

    if ((pwd = getpwuid(uid)) == NULL) {
        V_PRINTF("[ERROR] getpwuid(%" PRIuMAX ") failed: %s\n", (uintmax_t)uid, strerror(errno));
        snprintf(out_buf, buf_size, "unknown");
        return;
    }

    snprintf(out_buf, buf_size, "%s", pwd->pw_name);
#endif
}

void sys_format_uptime(char *out_buf, const size_t buf_size)
{
    if (!out_buf || buf_size == 0) {
        V_PRINTF("[ERROR] %s: invalid arguments\n", __func__);
        return;
    }

    uint64_t t = sys_data.uptime;

    uint64_t days = t / 86400;
    t %= 86400;

    uint64_t hours = t / 3600;
    t %= 3600;

    uint64_t minutes = t / 60;
    uint64_t seconds = t % 60;

    if (days != 0) {
        snprintf(out_buf, buf_size, "%" PRIu64 " days, %02" PRIu64 ":%02" PRIu64 ":%02" PRIu64,
                 days, hours, minutes, seconds);
    } else {
        snprintf(out_buf, buf_size, "%02" PRIu64 ":%02" PRIu64 ":%02" PRIu64, hours, minutes,
                 seconds);
    }
}
