#include "bus.h"

#include <stdio.h>
#include <string.h>

static const char interface_name[] = "org.astia.Session";
static const char object_path[]    = "/org/astia/Session";

struct reader {
    DBusMessageIter iter;
    int             ok;
};

static struct reader reader_open(DBusMessage* message) {
    struct reader reader;

    memset(&reader, 0, sizeof reader);
    reader.ok = dbus_message_iter_init(message, &reader.iter) ? 1 : 0;

    return reader;
}

static unsigned reader_uint32(struct reader* reader) {
    dbus_uint32_t value = 0;

    if (!reader->ok || dbus_message_iter_get_arg_type(&reader->iter) != DBUS_TYPE_UINT32)
        return 0;

    dbus_message_iter_get_basic(&reader->iter, &value);
    dbus_message_iter_next(&reader->iter);

    return value;
}

static const char* reader_string(struct reader* reader) {
    const char* value = NULL;

    if (!reader->ok || dbus_message_iter_get_arg_type(&reader->iter) != DBUS_TYPE_STRING)
        return NULL;

    dbus_message_iter_get_basic(&reader->iter, &value);
    dbus_message_iter_next(&reader->iter);

    return value;
}

static void send_error(DBusConnection* connection, DBusMessage* message,
                       const char* text) {
    DBusMessage* reply = dbus_message_new_error(message, "org.astia.Session.Error", text);
    if (reply == NULL)
        return;

    dbus_connection_send(connection, reply, NULL);
    dbus_message_unref(reply);
}

static void append_env(DBusMessageIter* iter, const struct sessiond_env* env) {
    DBusMessageIter array;

    dbus_message_iter_open_container(iter, DBUS_TYPE_ARRAY, "{ss}", &array);

    const struct {
        const char* key;
        const char* value;
    } entries[] = {
        {"XDG_RUNTIME_DIR", env->runtime_dir},
        {"DBUS_SESSION_BUS_ADDRESS", env->bus_address},
        {"XDG_SESSION_ID", env->session_id},
    };

    for (size_t index = 0; index < sizeof entries / sizeof entries[0]; ++index) {
        DBusMessageIter entry;

        dbus_message_iter_open_container(&array, DBUS_TYPE_DICT_ENTRY, NULL, &entry);

        const char* key   = entries[index].key;
        const char* value = entries[index].value;

        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &value);

        dbus_message_iter_close_container(&array, &entry);
    }

    dbus_message_iter_close_container(iter, &array);
}

static void handle_create(DBusConnection* connection, struct sessiond* daemon,
                          DBusMessage* message) {
    struct reader reader = reader_open(message);

    unsigned uid = reader_uint32(&reader);

    const char* tty  = reader_string(&reader);
    const char* seat = reader_string(&reader);

    char error[SESSIOND_ERROR_MAX] = "invalid arguments";

    if (tty == NULL || seat == NULL) {
        send_error(connection, message, error);
        return;
    }

    const struct sessiond_session* session =
        sessiond_create(daemon, uid, tty, seat, error, sizeof error);

    if (session == NULL) {
        send_error(connection, message, error);
        return;
    }

    struct sessiond_env env;

    if (sessiond_env(daemon, session, &env) != 0) {
        send_error(connection, message, "runtime path is too long");
        sessiond_release(daemon, session->id);
        return;
    }

    DBusMessage* reply = dbus_message_new_method_return(message);
    if (reply == NULL)
        return;

    DBusMessageIter iter;

    dbus_message_iter_init_append(reply, &iter);

    const char* id = session->id;

    dbus_message_iter_append_basic(&iter, DBUS_TYPE_STRING, &id);
    append_env(&iter, &env);

    dbus_connection_send(connection, reply, NULL);
    dbus_message_unref(reply);
}

static void handle_release(DBusConnection* connection, struct sessiond* daemon,
                           DBusMessage* message) {
    struct reader reader = reader_open(message);

    const char* id = reader_string(&reader);

    if (id == NULL || sessiond_release(daemon, id) != 0) {
        send_error(connection, message, "unknown session");
        return;
    }

    DBusMessage* reply = dbus_message_new_method_return(message);
    if (reply == NULL)
        return;

    DBusMessageIter iter;

    dbus_message_iter_init_append(reply, &iter);

    dbus_bool_t released = 1;

    dbus_message_iter_append_basic(&iter, DBUS_TYPE_BOOLEAN, &released);

    dbus_connection_send(connection, reply, NULL);
    dbus_message_unref(reply);
}

static void handle_list(DBusConnection* connection, struct sessiond* daemon,
                        DBusMessage* message) {
    const struct sessiond_session* entries[SESSIOND_MAX_SESSIONS];

    unsigned count = sessiond_list(daemon, entries, SESSIOND_MAX_SESSIONS);

    DBusMessage* reply = dbus_message_new_method_return(message);
    if (reply == NULL)
        return;

    DBusMessageIter iter;

    dbus_message_iter_init_append(reply, &iter);

    DBusMessageIter array;

    dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "(sssu)", &array);

    for (unsigned index = 0; index < count; ++index) {
        DBusMessageIter entry;

        dbus_message_iter_open_container(&array, DBUS_TYPE_STRUCT, NULL, &entry);

        const char*   id   = entries[index]->id;
        const char*   tty  = entries[index]->tty;
        const char*   seat = entries[index]->seat;
        dbus_uint32_t uid  = entries[index]->uid;

        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &id);
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &tty);
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &seat);
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_UINT32, &uid);

        dbus_message_iter_close_container(&array, &entry);
    }

    dbus_message_iter_close_container(&iter, &array);

    dbus_connection_send(connection, reply, NULL);
    dbus_message_unref(reply);
}

void bus_handle(DBusConnection* connection, struct sessiond* daemon,
                DBusMessage* message) {
    if (dbus_message_get_type(message) != DBUS_MESSAGE_TYPE_METHOD_CALL)
        return;

    if (dbus_message_get_path(message) == NULL ||
        strcmp(dbus_message_get_path(message), object_path) != 0)
        return;

    if (dbus_message_is_method_call(message, interface_name, "CreateSession")) {
        handle_create(connection, daemon, message);
        return;
    }

    if (dbus_message_is_method_call(message, interface_name, "ReleaseSession")) {
        handle_release(connection, daemon, message);
        return;
    }

    if (dbus_message_is_method_call(message, interface_name, "ListSessions")) {
        handle_list(connection, daemon, message);
        return;
    }
}
