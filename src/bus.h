#pragma once

#include "sessiond.h"
#include <dbus/dbus.h>

/// Handles one message on the org.astia.Session interface.  Unknown messages
/// are ignored; method calls get a reply or an error.
void bus_handle(DBusConnection* connection, struct sessiond* daemon,
                DBusMessage* message);
