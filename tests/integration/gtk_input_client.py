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


def inspect_fields():
    if plain.get_text() != "你好":
        return True
    if not password.get_text():
        if not inspect_fields.ready:
            inspect_fields.ready = True
            password.grab_focus()
            print("committed", flush=True)
        return True
    if password.get_text() == "nihao":
        print("literal", flush=True)
        loop.quit()
        return False
    return True


inspect_fields.ready = False
GLib.timeout_add(30, inspect_fields)
GLib.timeout_add_seconds(12, loop.quit)
loop.run()
sys.exit(0 if password.get_text() == "nihao" and plain.get_text() == "你好" else 1)
