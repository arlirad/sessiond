# sessiond

Session manager for Astia. It is the small piece between `login` and the rest
of the system that logind normally provides:

- one registry of tty sessions (`org.astia.Session` on the system bus),
- a per-user runtime directory `/run/user/<uid>` (0700) that lives while the
  user has at least one session,
- the environment `login` hands to the shell: `XDG_RUNTIME_DIR`,
  `DBUS_SESSION_BUS_ADDRESS` (the per-user bus at `<runtime>/<uid>/bus`) and
  `XDG_SESSION_ID`.

`authd` decides *who* is logging in; `sessiond` decides *where* the session
lives and how long it stays.

## Interface

Service `org.astia.Session`, object `/org/astia/Session`:

| Method | Signature | Description |
| --- | --- | --- |
| `CreateSession` | `uss → sa{ss}` | Registers a session on a tty and returns its id plus the session environment. |
| `ReleaseSession` | `s → b` | Drops a session; the last session of a user removes the runtime directory. |
| `ListSessions` | `→ a(sssu)` | Live sessions as `(id, tty, seat, uid)`. |

## Build

Cross build against an Astia sysroot:

```sh
ASTIA_SYSROOT=/path/to/sysroot sh build.sh
```

Host tests (no Astia runtime, no D-Bus):

```sh
sh tests/run.sh
```
