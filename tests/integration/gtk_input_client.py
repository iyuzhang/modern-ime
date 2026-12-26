"""A minimal GTK entry pair for the isolated installed-package input test."""

import sys

import gi

major = int(sys.argv[1])
gi.require_version("Gtk", f"{major}.0")
from gi.repository import GLib, Gtk

if major == 3:
    Gtk.init(None)

window = Gtk.Window()
window.set_title(f"Modern IME GTK {major}")
window.set_default_size(540, 130)
fields = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10)
plain = Gtk.Entry()
password = Gtk.Entry()
password.set_visibility(False)
password.set_input_purpose(Gtk.InputPurpose.PASSWORD)
if major == 3:
    fields.add(plain)
    fields.add(password)
    window.add(fields)
    window.show_all()
else:
    fields.append(plain)
    fields.append(password)
    window.set_child(fields)
    window.present()
plain.grab_focus()

loop = GLib.MainLoop()


def return_to_editor():
    if plain.get_text() or password.get_text():
        print("Unconfirmed input was written during the focus transfer.", flush=True)
        loop.quit()
        return False
    plain.grab_focus()
    print("cancelled", flush=True)
    return False


def leave_editor():
    password.grab_focus()
    GLib.timeout_add(100, return_to_editor)
    return False


def observe_composition(_entry, text):
    if text == "shijie":
        GLib.idle_add(leave_editor)


def advance_on_commit(entry):
    if entry.get_text() == "你好":
        password.grab_focus()
        print("committed", flush=True)


def inspect_fields():
    if password.get_text() != "mima7":
        return True
    if plain.get_text() != "你好":
        print("The previous field changed during the focus transfer.", flush=True)
    else:
        print("literal", flush=True)
    loop.quit()
    return False


editable = plain if major == 3 else plain.get_delegate()
editable.connect("preedit-changed", observe_composition)
plain.connect("changed", advance_on_commit)
GLib.timeout_add(30, inspect_fields)
GLib.timeout_add_seconds(12, loop.quit)
loop.run()
sys.exit(0 if password.get_text() == "mima7" and plain.get_text() == "你好" else 1)
