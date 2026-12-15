#define _DEFAULT_SOURCE
#include "sessiond.h"
#include <sys/stat.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, \
                    #condition);                                             \
            ++failures;                                                      \
        }                                                                    \
    } while (0)

static int dir_exists(const char* path) {
    struct stat status;

    return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

int main(void) {
    char root[] = "/tmp/sessiond-test.XXXXXX";

    if (mkdtemp(root) == NULL) {
        perror("mkdtemp");
        return 1;
    }

    struct sessiond daemon;

    sessiond_init(&daemon, root);

    char error[SESSIOND_ERROR_MAX];

    const struct sessiond_session* first =
        sessiond_create(&daemon, 1000, "tty1", "seat0", error, sizeof error);
    CHECK(first != NULL);
    CHECK(first != NULL && strcmp(first->id, "s1") == 0);

    char path[SESSIOND_PATH_MAX];

    snprintf(path, sizeof path, "%s/1000", root);
    CHECK(dir_exists(path));

    struct stat status;

    CHECK(stat(path, &status) == 0 && (status.st_mode & 07777) == 0700);

    const struct sessiond_session* second =
        sessiond_create(&daemon, 1000, "tty2", "seat0", error, sizeof error);
    CHECK(second != NULL);
    CHECK(second != NULL && strcmp(second->id, "s2") == 0);

    CHECK(sessiond_release(&daemon, "s1") == 0);
    CHECK(dir_exists(path));

    CHECK(sessiond_release(&daemon, "s2") == 0);
    CHECK(!dir_exists(path));

    CHECK(sessiond_release(&daemon, "s2") == -1);
    CHECK(sessiond_create(&daemon, 1001, "", "seat0", error, sizeof error) == NULL);

    char long_seat[SESSIOND_SEAT_MAX + 1];

    memset(long_seat, 'x', sizeof long_seat - 1);
    long_seat[sizeof long_seat - 1] = '\0';
    CHECK(sessiond_create(&daemon, 1001, "tty1", long_seat, error, sizeof error) == NULL);

    char long_tty[SESSIOND_TTY_MAX + 1];

    memset(long_tty, 'x', sizeof long_tty - 1);
    long_tty[sizeof long_tty - 1] = '\0';
    CHECK(sessiond_create(&daemon, 1001, long_tty, "seat0", error, sizeof error) == NULL);

    const struct sessiond_session* kept =
        sessiond_create(&daemon, 1002, "ttyS0", "serial0", error, sizeof error);
    CHECK(kept != NULL);

    struct sessiond_env env;

    CHECK(kept != NULL && sessiond_env(&daemon, kept, &env) == 0);
    CHECK(strncmp(env.runtime_dir, root, strlen(root)) == 0);
    CHECK(strcmp(env.bus_address, "unix:path=") != 0 &&
          strstr(env.bus_address, "/1002/bus") != NULL);
    CHECK(strcmp(env.session_id, kept->id) == 0);

    const struct sessiond_session* entries[SESSIOND_MAX_SESSIONS];

    CHECK(sessiond_list(&daemon, entries, SESSIOND_MAX_SESSIONS) == 1);
    CHECK(entries[0] == kept);

    unsigned created = 1;

    while (sessiond_create(&daemon, 2000 + created, "tty1", "seat0", error,
                           sizeof error) != NULL)
        ++created;

    CHECK(created > 1);
    CHECK(sessiond_create(&daemon, 2000, "tty1", "seat0", error, sizeof error) == NULL);

    snprintf(path, sizeof path, "%s/1002", root);
    CHECK(sessiond_release(&daemon, kept->id) == 0);
    CHECK(!dir_exists(path));

    rmdir(root);

    if (failures != 0)
        fprintf(stderr, "%d check(s) failed\n", failures);

    return failures == 0 ? 0 : 1;
}
