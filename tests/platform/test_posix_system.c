/* SPDX-License-Identifier: MIT */

#include "pal/system_os.h"

#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../support/test_framework.h"

/* The platform sources only need the shared data block. */
sys_internal_data_t sys_data;

/* Include the translation unit to exercise its static helpers directly. */
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../../src/platform/posix/system.c"

static void test_format_uptime(void)
{
    char buffer[64];

    sys_data.uptime = 0;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "00:00:00");

    sys_data.uptime = 59;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "00:00:59");

    sys_data.uptime = 60;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "00:01:00");

    sys_data.uptime = 3599;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "00:59:59");

    sys_data.uptime = 3600;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "01:00:00");

    sys_data.uptime = 86399;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "23:59:59");

    sys_data.uptime = 86400;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "1 days, 00:00:00");

    sys_data.uptime = 90061;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "1 days, 01:01:01");

    sys_data.uptime = 2678400;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "31 days, 00:00:00");

    sys_data.uptime = 123456789;
    sys_format_uptime(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "1428 days, 21:33:09");
}

static void test_identity(void)
{
    char buffer[256] = {0};

    sys_get_identity(buffer, sizeof(buffer));
    TEST_CHECK(strlen(buffer) > 0);
    TEST_STR_NOT_CONTAINS(buffer, "\n");

    memset(buffer, 0, sizeof(buffer));
    buffer[0] = 'X';
    sys_get_identity(buffer, 0);
    TEST_STR_EQ(buffer, "X");

    sys_get_identity(NULL, sizeof(buffer));
}

static void test_identity_environment(void)
{
    char buffer[256] = {0};

    if (geteuid() != getuid()) {
        return;
    }

    setenv("USER", "env-user", 1);
    setenv("LOGNAME", "logname-user", 1);
    sys_get_identity(buffer, sizeof(buffer));
    TEST_STR_EQ(buffer, "env-user");

    setenv("USER", "bad:name", 1);
    sys_get_identity(buffer, sizeof(buffer));
    TEST_CHECK(strcmp(buffer, "bad:name") != 0);

    unsetenv("USER");
    unsetenv("LOGNAME");
}

static void test_identity_rejects_stale_root(void)
{
    char buffer[256] = {0};

    if (geteuid() == 0 || access("/etc/passwd", R_OK) != 0) {
        return;
    }

    setenv("USER", "root", 1);
    unsetenv("LOGNAME");
    sys_get_identity(buffer, sizeof(buffer));
    TEST_CHECK(strcmp(buffer, "root") != 0);

    unsetenv("USER");
}

static void test_passwd_uid_name(void)
{
    char buffer[256] = {0};
    char truncated[4] = {0};
    char one[1] = {'X'};
    struct passwd *root = getpwnam("root");

    if (root == NULL || access("/etc/passwd", R_OK) != 0) {
        return;
    }

    TEST_CHECK(sys_passwd_uid_name(root->pw_uid, buffer, sizeof(buffer)));
    TEST_STR_EQ(buffer, root->pw_name);
    TEST_STR_NOT_CONTAINS(buffer, "\n");
    TEST_STR_NOT_CONTAINS(buffer, ":");

    TEST_CHECK(sys_passwd_uid_name(root->pw_uid, truncated, sizeof(truncated)));
    TEST_CHECK(strlen(truncated) <= sizeof(truncated) - 1);

    TEST_CHECK(!sys_passwd_uid_name(root->pw_uid, one, sizeof(one)));
    TEST_CHECK(one[0] == '\0');

    TEST_CHECK(!sys_passwd_uid_name(root->pw_uid, NULL, sizeof(buffer)));
    TEST_CHECK(!sys_passwd_uid_name(root->pw_uid, buffer, 0));

    uid_t missing = (uid_t)-1;
    if (getpwuid(missing) == NULL) {
        TEST_CHECK(!sys_passwd_uid_name(missing, buffer, sizeof(buffer)));
    }
}

int main(void)
{
    test_format_uptime();
    test_identity();
    test_identity_environment();
    test_identity_rejects_stale_root();
    test_passwd_uid_name();

    return test_finish("posix_system");
}
