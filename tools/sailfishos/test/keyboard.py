#!/usr/bin/env python3
"""A stand-in for Maliit, the keyboard of SailfishOS. Started by run.py in a D-Bus session.

  keyboard.py PIPE SOCKET

It prints what the app asks for and reads from the named pipe what to do:
  text WORDS     type WORDS
  key NUMBER     press and release a key (Qt::Key)
  area X Y W H   the part of the screen that the keyboard covers
  hide           the player closed the keyboard
  ask METHOD     call METHOD of the app and print the answer
Needs PyGObject (python3-gi).
"""
import os
import sys

from gi.repository import Gio, GLib

SERVER = """<node><interface name="com.meego.inputmethod.uiserver1">
<method name="activateContext"/><method name="showInputMethod"/><method name="hideInputMethod"/>
<method name="updateWidgetInformation"><arg type="a{sv}" direction="in"/><arg type="b" direction="in"/></method>
<method name="appOrientationAboutToChange"><arg type="i" direction="in"/></method>
<method name="appOrientationChanged"><arg type="i" direction="in"/></method></interface></node>"""
ADDRESS = """<node><interface name="org.maliit.Server.Address">
<property name="address" type="s" access="read"/></interface></node>"""
KEY_PRESS, KEY_RELEASE = 6, 7  # QEvent::Type

apps = []


def on_call(_connection, _sender, _path, _interface, method, arguments, invocation):
    print("call", method, *arguments.unpack(), flush=True)
    invocation.return_value(None)


def on_connection(_server, connection):
    print("connected", flush=True)
    apps.append(connection)
    connection.register_object("/com/meego/inputmethod/uiserver1", Gio.DBusNodeInfo.new_for_xml(SERVER).interfaces[0], on_call, None, None)
    return True


def call(method, arguments=None):
    def on_reply(connection, result):
        print("answer", method, *connection.call_finish(result).unpack(), flush=True)
    apps[-1].call(None, "/com/meego/inputmethod/inputcontext", "com.meego.inputmethod.inputcontext1", method, arguments,
                  None, Gio.DBusCallFlags.NONE, 5000, None, on_reply)


def on_input(pipe, _condition):
    for line in os.read(pipe, 65536).decode("utf-8").splitlines():
        run_command(line)
    return True


def run_command(line):
    command, _, value = line.partition(" ")
    if command == "text":
        call("commitString", GLib.Variant("(siii)", (value, 0, 0, -1)))
    elif command == "key":
        for event in (KEY_PRESS, KEY_RELEASE):
            call("keyEvent", GLib.Variant("(iiisbiy)", (event, int(value, 0), 0, "", False, 1, 0)))
    elif command == "area":
        call("updateInputMethodArea", GLib.Variant("(iiii)", tuple(map(int, value.split()))))
    elif command == "hide":
        call("imInitiatedHide")
    elif command == "ask":
        call(value)


def main():
    pipe_path, socket_path = sys.argv[1:]
    server = Gio.DBusServer.new_sync(f"unix:path={socket_path}", Gio.DBusServerFlags.NONE, Gio.dbus_generate_guid(), None, None)
    server.connect("new-connection", on_connection)
    server.start()
    bus = Gio.bus_get_sync(Gio.BusType.SESSION)
    bus.register_object("/org/maliit/server/address", Gio.DBusNodeInfo.new_for_xml(ADDRESS).interfaces[0], None,
                        lambda *_: GLib.Variant("s", server.get_client_address()), None)
    Gio.bus_own_name_on_connection(bus, "org.maliit.server", Gio.BusNameOwnerFlags.NONE, None, None)
    GLib.io_add_watch(os.open(pipe_path, os.O_RDWR), GLib.IO_IN, on_input)
    print("ready", flush=True)
    GLib.MainLoop().run()


if __name__ == "__main__":
    main()
