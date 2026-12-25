"""Exercises GTK's native text-input-v3 path in an isolated headless Sway session."""

import os
import subprocess
import sys
import time
from contextlib import ExitStack, contextmanager
from pathlib import Path

import gi


@contextmanager
def child(command, *, stdin=None):
    with subprocess.Popen(command, stdin=stdin, stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    process.kill()


def wait_for(condition, failure, context=None):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        if context is not None:
            while context.pending():
                context.iteration(False)
        value = condition()
        if value:
            return value
        time.sleep(0.02)
    raise RuntimeError(failure)


def exercise_client(wtype, grim, remote):
    gi.require_version("Gtk", "3.0")
    gi.require_version("Gdk", "3.0")
    from gi.repository import Gdk, Gio, GLib, Gtk

    if Gdk.Display.get_default().get_name() != os.environ["WAYLAND_DISPLAY"]:
        raise RuntimeError("GTK did not join the private Wayland display")
    settings = Gtk.Settings.get_default()
    settings.set_property("gtk-enable-animations", False)
    settings.set_property("gtk-cursor-blink", False)
    context = GLib.MainContext.default()

    def expect(condition, failure):
        return wait_for(condition, failure, context)

    def type_keys(*args):
        with child([wtype, "-d", "35", *args]) as sender:
            expect(lambda: sender.poll() is not None, "Virtual keyboard stalled")
            if sender.returncode != 0:
                raise RuntimeError("Virtual keyboard failed")

    def capture_panel():
        # Exclude the entry's caret. Only the candidate page should change here.
        return subprocess.check_output([grim, "-g", "0,64 1024x128", "-t", "ppm", "-"], timeout=3)

    def changed(left, right):
        return sum(abs(x - y) > 20 for x, y in zip(left, right)) > 800

    def visible_page(*previous):
        frame = capture_panel()
        return frame if all(changed(frame, old) for old in previous) else None

    window = Gtk.Window(title="Modern IME Wayland test")
    box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
    editor, password = Gtk.Entry(), Gtk.Entry()
    editor.set_size_request(550, 40)
    password.set_visibility(False)
    password.set_input_purpose(Gtk.InputPurpose.PASSWORD)
    preedits, private_preedits = [], []
    editor.connect("preedit-changed", lambda _widget, text: preedits.append(text))
    password.connect("preedit-changed", lambda _widget, text: private_preedits.append(bool(text)))
    box.pack_start(editor, False, False, 20)
    box.pack_start(password, False, False, 20)
    window.add(box)
    window.show_all()
    editor.grab_focus()
    expect(editor.has_focus, "GTK received no keyboard focus")

    def active_method():
        return subprocess.run([remote, "-n"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                              timeout=2, check=False).stdout.strip()

    expect(active_method, "Fcitx did not attach to the Wayland seat")
    subprocess.run([remote, "-o"], check=True, timeout=2)
    subprocess.run([remote, "-s", "modernime"], check=True, timeout=2)
    expect(lambda: active_method() == b"modernime", "Modern IME was not activated")

    empty = capture_panel()
    type_keys("-k", "F8")
    expect(lambda: visible_page(empty), "Voice feedback was invisible on the native panel")
    expect(lambda: editor.has_focus() and not editor.get_text(), "Voice feedback stole focus or committed text")
    type_keys("nihao")
    expect(lambda: preedits[-1:] == ["nihao"], "GTK did not receive the raw preedit")
    initial = expect(lambda: visible_page(empty), "The native candidate popup was invisible")
    type_keys("-k", "Page_Down")
    expect(lambda: visible_page(empty, initial), "The native candidate popup failed to change page")
    type_keys("-k", "Page_Up", "-k", "space")
    expect(lambda: editor.get_text() == "你好", "Page return selected the wrong candidate")
    type_keys("zhongguo", "-k", "space", "-k", "period")
    expect(lambda: editor.get_text() == "你好中国。", "Native commit or punctuation mismatch")
    type_keys("nihaoshijie")
    type_keys("-M", "ctrl", "-k", "Left", "-k", "Left", "-m", "ctrl", "-k", "space")
    expect(lambda: preedits[-1:] == ["你好shijie"], "Selecting a prefix lost the rest of the reading")
    expect(lambda: editor.get_text() == "你好中国。", "The prefix reached the document before confirmation")
    type_keys("-k", "Escape")
    expect(lambda: not preedits[-1], "Escape did not cancel composition")
    expect(lambda: not changed(empty, capture_panel()), "Escape did not dismiss the popup")

    bus = Gio.bus_get_sync(Gio.BusType.SESSION)
    updated, = bus.call_sync(
        "org.modernime.Service1", "/org/modernime/Service1", "org.modernime.Service1", "UpdateConfig",
        GLib.Variant("(s)", ('{"protocol_version":1,"candidate_ui_mode":"modern"}',)), None,
        Gio.DBusCallFlags.NO_AUTO_START, 3000, None
    ).unpack()
    if not updated:
        raise RuntimeError("Could not set the X11 floating panel override")
    type_keys("git", "-k", "space")
    expect(lambda: editor.get_text() == "你好中国。git ", "Space dropped the preceding command")
    type_keys("nihao", "-k", "comma", "shijie", "-k", "period")
    expected = "你好中国。git 你好，世界。"
    expect(lambda: editor.get_text() == expected, "Punctuation replaced the word in a single commit")

    password.grab_focus()
    expect(password.has_focus, "Password field did not receive focus")
    type_keys("xyz")
    expect(lambda: password.get_text() == "xyz", "Password characters were intercepted")
    if any(private_preedits) or editor.get_text() != expected:
        raise RuntimeError("Composition crossed the password boundary")
    if (Path.home() / "external-popup").exists():
        raise RuntimeError("Modern IME tried to start the external popup on Wayland")
    window.destroy()


def run(service, sway, wtype, grim, fcitx, remote):
    if os.environ.get("WLR_BACKENDS") != "headless" or not (Path.home() / "sway.conf").is_file():
        raise RuntimeError("Use run_fcitx_wayland_smoke.sh to create an isolated test session")
    with ExitStack() as stack:
        # Sway checks host driver names even when only the headless Pixman backend is enabled.
        stack.enter_context(child([sway, "--unsupported-gpu", "-c", str(Path.home() / "sway.conf")]))
        runtime = Path(os.environ["XDG_RUNTIME_DIR"])

        def sockets():
            return [path for path in runtime.glob("wayland-*") if path.is_socket()]

        wait_for(sockets, "Sway did not create a private Wayland socket")
        os.environ["WAYLAND_DISPLAY"] = sockets()[0].name
        # Keep a virtual keyboard on the headless seat for GTK focus between key sequences.
        stack.enter_context(child([wtype, "-"], stdin=subprocess.PIPE))
        if service != "installed":
            stack.enter_context(child([service]))
        # Exclude the D-Bus input frontend and X11 so input must use Wayland protocols.
        addons = "modernime,dbus,keyboard,wayland,waylandim,classicui"
        process = stack.enter_context(child([fcitx, "-D", "--disable=all", f"--enable={addons}"]))
        exercise_client(wtype, grim, remote)
        if service == "installed":
            mappings = Path(f"/proc/{process.pid}/maps").read_bytes().splitlines()
            if not any(b" /usr/lib" in line and line.endswith(b"/fcitx5/libmodernime.so") for line in mappings):
                raise RuntimeError("Fcitx did not load the system plugin")
            print("Loaded the installed Fcitx plugin and activated the service over D-Bus")
        print("Native Wayland preedit, rendered paging, commit, cancellation and password bypass passed")


if __name__ == "__main__":
    run(*sys.argv[1:])
