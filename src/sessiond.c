#include "sessiond.h"

#include <sys/stat.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static struct sessiond_user* find_user(struct sessiond* daemon, unsigned uid) {
    for (unsigned index = 0; index < SESSIOND_MAX_USERS; ++index) {
        if (daemon->users[index].used && daemon->users[index].uid == uid)
            return &daemon->users[index];
    }

    return NULL;
}

static struct sessiond_session* find_session(struct sessiond* daemon, const char* id) {
    for (unsigned index = 0; index < SESSIOND_MAX_SESSIONS; ++index) {
        if (daemon->sessions[index].used && strcmp(daemon->sessions[index].id, id) == 0)
            return &daemon->sessions[index];
    }

    return NULL;
}

static int runtime_dir_path(const struct sessiond* daemon, unsigned uid, char* out,
                            size_t out_size) {
    int written = snprintf(out, out_size, "%s/%u", daemon->runtime_root, uid);

    return written > 0 && (size_t) written < out_size ? 0 : -1;
}

/// Creates <runtime_root>/<uid> on the first session of a user.  A directory
/// that is already there is reused: another component may have prepared it.
static int prepare_runtime_dir(const struct sessiond* daemon, unsigned uid, char* error,
                               size_t error_size) {
    char path[SESSIOND_PATH_MAX];

    if (runtime_dir_path(daemon, uid, path, sizeof path) != 0) {
        snprintf(error, error_size, "runtime directory path is too long");
        return -1;
    }

    if (mkdir(path, 0700) != 0 && errno != EEXIST) {
        snprintf(error, error_size, "cannot create %s: %s", path, strerror(errno));
        return -1;
    }

    if (chmod(path, 0700) != 0) {
        snprintf(error, error_size, "cannot chmod %s: %s", path, strerror(errno));
        return -1;
    }

    if (geteuid() == 0 && chown(path, uid, uid) != 0) {
        snprintf(error, error_size, "cannot chown %s: %s", path, strerror(errno));
        return -1;
    }

    return 0;
}

static void release_runtime_dir(const struct sessiond* daemon, unsigned uid) {
    char path[SESSIOND_PATH_MAX];

    if (runtime_dir_path(daemon, uid, path, sizeof path) == 0)
        rmdir(path);
}

void sessiond_init(struct sessiond* daemon, const char* runtime_root) {
    memset(daemon, 0, sizeof *daemon);
    daemon->runtime_root = runtime_root;
}

const struct sessiond_session* sessiond_create(struct sessiond* daemon, unsigned uid,
                                               const char* tty, const char* seat,
                                               char* error, size_t error_size) {
    if (tty == NULL || tty[0] == '\0' || strlen(tty) >= SESSIOND_TTY_MAX) {
        snprintf(error, error_size, "invalid tty name");
        return NULL;
    }
    if (seat == NULL || strlen(seat) >= SESSIOND_SEAT_MAX) {
        snprintf(error, error_size, "invalid seat name");
        return NULL;
    }

    struct sessiond_session* slot = NULL;
    for (unsigned index = 0; index < SESSIOND_MAX_SESSIONS; ++index) {
        if (!daemon->sessions[index].used) {
            slot = &daemon->sessions[index];
            break;
        }
    }
    if (slot == NULL) {
        snprintf(error, error_size, "session table is full");
        return NULL;
    }

    struct sessiond_user* user = find_user(daemon, uid);
    if (user == NULL) {
        for (unsigned index = 0; index < SESSIOND_MAX_USERS; ++index) {
            if (!daemon->users[index].used) {
                user = &daemon->users[index];
                break;
            }
        }
        if (user == NULL) {
            snprintf(error, error_size, "user table is full");
            return NULL;
        }
    }

    if (user->sessions == 0 && prepare_runtime_dir(daemon, uid, error, error_size) != 0)
        return NULL;

    memset(slot, 0, sizeof *slot);
    slot->used = 1;
    snprintf(slot->id, sizeof slot->id, "s%u", ++daemon->next_id);
    slot->uid = uid;
    snprintf(slot->tty, sizeof slot->tty, "%s", tty);
    snprintf(slot->seat, sizeof slot->seat, "%s", seat);

    user->used = 1;
    user->uid  = uid;
    ++user->sessions;

    return slot;
}

int sessiond_release(struct sessiond* daemon, const char* id) {
    struct sessiond_session* session = id == NULL ? NULL : find_session(daemon, id);
    if (session == NULL)
        return -1;

    struct sessiond_user* user = find_user(daemon, session->uid);

    session->used = 0;

    if (user != NULL && user->sessions > 0 && --user->sessions == 0) {
        release_runtime_dir(daemon, user->uid);
        user->used = 0;
    }

    return 0;
}

unsigned sessiond_list(const struct sessiond*          daemon,
                       const struct sessiond_session** entries, unsigned capacity) {
    unsigned count = 0;

    for (unsigned index = 0; index < SESSIOND_MAX_SESSIONS; ++index) {
        if (!daemon->sessions[index].used)
            continue;
        if (count < capacity)
            entries[count] = &daemon->sessions[index];
        ++count;
    }

    return count < capacity ? count : capacity;
}

int sessiond_env(const struct sessiond* daemon, const struct sessiond_session* session,
                 struct sessiond_env* env) {
    int written = snprintf(env->runtime_dir, sizeof env->runtime_dir, "%s/%u",
                           daemon->runtime_root, session->uid);
    if (written <= 0 || (size_t) written >= sizeof env->runtime_dir)
        return -1;

    written = snprintf(env->bus_address, sizeof env->bus_address, "unix:path=%s/%u/bus",
                       daemon->runtime_root, session->uid);
    if (written <= 0 || (size_t) written >= sizeof env->bus_address)
        return -1;

    snprintf(env->session_id, sizeof env->session_id, "%s", session->id);

    return 0;
}
