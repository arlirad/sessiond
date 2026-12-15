#pragma once

#include <stddef.h>

enum {
    SESSIOND_MAX_SESSIONS = 32,
    SESSIOND_MAX_USERS    = 16,
    SESSIOND_ID_MAX       = 16,
    SESSIOND_TTY_MAX      = 64,
    SESSIOND_SEAT_MAX     = 32,
    SESSIOND_ERROR_MAX    = 128,
    SESSIOND_PATH_MAX     = 128,
};

/// One tty a user is logged in on.
struct sessiond_session {
    int      used;
    char     id[SESSIOND_ID_MAX];
    unsigned uid;
    char     tty[SESSIOND_TTY_MAX];
    char     seat[SESSIOND_SEAT_MAX];
};

/// Per-user state: every session of a user shares one runtime directory and
/// one session bus, so the directory lives until the last session is gone.
struct sessiond_user {
    int      used;
    unsigned uid;
    unsigned sessions;
};

struct sessiond {
    struct sessiond_session sessions[SESSIOND_MAX_SESSIONS];
    struct sessiond_user    users[SESSIOND_MAX_USERS];
    unsigned                next_id;
    const char*             runtime_root;
};

/// Environment handed to login; the bus address points at the user's bus.
struct sessiond_env {
    char runtime_dir[SESSIOND_PATH_MAX];
    char bus_address[SESSIOND_PATH_MAX];
    char session_id[SESSIOND_ID_MAX];
};

void sessiond_init(struct sessiond* daemon, const char* runtime_root);

/// Registers one session on `tty`.  The first session of a user creates
/// <runtime_root>/<uid> (0700, owned by the user when running as root).
/// Returns the new session or NULL with `error` filled in.
const struct sessiond_session* sessiond_create(struct sessiond* daemon, unsigned uid,
                                               const char* tty, const char* seat,
                                               char* error, size_t error_size);

/// Drops one session; the last session of a user removes the runtime
/// directory.  Returns 0, or -1 for an unknown id.
int sessiond_release(struct sessiond* daemon, const char* id);

/// Copies the live sessions into `entries` (up to `capacity`) and returns how
/// many were written.
unsigned sessiond_list(const struct sessiond*          daemon,
                       const struct sessiond_session** entries, unsigned capacity);

/// Formats the environment for `session`.
int sessiond_env(const struct sessiond* daemon, const struct sessiond_session* session,
                 struct sessiond_env* env);
