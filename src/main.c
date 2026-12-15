#include "bus.h"
#include "sessiond.h"
#include <dbus/dbus.h>

#include <stdio.h>
#include <string.h>

static const char service_name[] = "org.astia.Session";

static int parse_options(int argc, char** argv, const char** runtime_root) {
    for (int index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--runtime-root") == 0 && index + 1 < argc) {
            *runtime_root = argv[++index];
            continue;
        }

        fprintf(stderr, "sessiond: unknown argument '%s'\n", argv[index]);
        return -1;
    }

    return 0;
}

int main(int argc, char** argv) {
    const char* runtime_root = "/run/user";

    if (parse_options(argc, argv, &runtime_root) != 0)
        return 2;

    DBusError error;

    dbus_error_init(&error);

    DBusConnection* connection = dbus_bus_get(DBUS_BUS_SYSTEM, &error);

    if (connection == NULL) {
        fprintf(stderr, "sessiond: cannot connect to the system bus: %s\n",
                error.message != NULL ? error.message : "unknown error");
        dbus_error_free(&error);
        return 1;
    }

    dbus_connection_set_exit_on_disconnect(connection, 0);

    int result = dbus_bus_request_name(connection, service_name,
                                       DBUS_NAME_FLAG_DO_NOT_QUEUE, &error);

    if (result != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
        fprintf(stderr, "sessiond: cannot own %s: %s\n", service_name,
                error.message != NULL ? error.message : "name already taken");
        dbus_error_free(&error);
        dbus_connection_unref(connection);
        return 1;
    }

    struct sessiond daemon;

    sessiond_init(&daemon, runtime_root);

    fprintf(stderr, "sessiond: serving %s on %s\n", service_name, "/org/astia/Session");

    while (dbus_connection_read_write(connection, -1)) {
        DBusMessage* message;

        while ((message = dbus_connection_pop_message(connection)) != NULL) {
            bus_handle(connection, &daemon, message);
            dbus_message_unref(message);
        }
    }

    dbus_connection_unref(connection);

    return 0;
}
