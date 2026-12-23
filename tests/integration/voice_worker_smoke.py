"""Exercises the production voice worker with a private software-only PipeWire graph."""

import hashlib
import json
import math
import os
import subprocess
import sys
import tempfile
import time
import wave
from contextlib import contextmanager
from pathlib import Path

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

SERVICE = "org.modernime.Service1"
WORKER = "org.modernime.VoiceWorker1"
WORKER_PATH = "/org/modernime/VoiceWorker1"
SOURCE = "modern-ime-synthetic"
WAVS = Path("/tmp/samples")
SAMPLES = {
    "internet.wav": "e05dc2f268b920cc8cc26f2793e3622a732df6cd863ae1a11242883429ffc30e",
    "news.wav": "ce72f2fbd18348345515c301dae8771999361c3207a7e63b9a5eb0541664beb9",
    "pyramids.wav": "2ef9d45383d524e8259ec3d549d6632239b4347cf32a30e3f933b859a979af4c",
}
ENDINGS = {"internet.wav": "要素", "news.wav": "冒出", "pyramids.wav": "被点亮"}
GRAPH = """
context.properties = {
    core.name = modern-ime-test
    module.x11.bell = false
    module.jackdbus-detect = false
}
context.objects = [
    { factory = adapter
      args = {
          factory.name = support.null-audio-sink
          node.name = modern-ime-synthetic
          media.class = Audio/Source/Virtual
          audio.position = [ MONO ]
          monitor.passthrough = true
          adapter.auto-port-config = { mode = dsp monitor = true position = preserve }
      }
    }
]
"""


def main():
    if (Path("/dev/snd").exists() or Path("/run/user").exists()
            or os.environ.get("PIPEWIRE_REMOTE") != "modern-ime-test"
            or os.environ.get("PIPEWIRE_RUNTIME_DIR") != "/tmp/runtime"
            or Path(__file__) != Path("/tmp/test.py")):
        raise RuntimeError("Run only through run_voice_worker_smoke.sh")
    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    rounds = int(sys.argv[1])
    options = [] if sys.argv[2] == "wenetspeech-zipformer-large" else ["--model", sys.argv[2]]
    for name, checksum in SAMPLES.items():
        if hashlib.sha256((WAVS / name).read_bytes()).hexdigest() != checksum:
            raise RuntimeError(f"Run prepare_voice_samples.py to create {name}")
    with private_audio():
        bus = dbus.SessionBus(private=True)
        observer = dbus.SessionBus(private=True)
        owner = dbus.service.BusName(SERVICE, bus=bus, do_not_queue=True)
        events = []
        other_events = []
        bus.add_signal_receiver(lambda data: events.append(json.loads(data)), "Event", WORKER)
        observer.add_signal_receiver(lambda data: other_events.append(data), "Event", WORKER)
        with worker(bus, "missing-microphone") as (api, _):
            assert not api.Start("missing", 1)
            until(lambda: events and events[-1].get("error") == "AudioDeviceMissing", "missing microphone")
            assert not status(api)["frames"]
            assert_released(api)
        with worker(bus, SOURCE, "--model", "not-installed") as (api, _):
            api.Start("missing-model", 2)
            until(lambda: events and events[-1].get("error") == "ModelMissing", "missing model")
            assert not status(api)["listening"] and not api.GetResult("missing-model")
            assert_released(api)
        with worker(bus, SOURCE, *options) as (api, process):
            other = dbus.Interface(observer.get_object(WORKER, WORKER_PATH), WORKER)
            check_cancellation(api, other, events)
            check_silence(api, events)
            results = []
            for index in range(rounds):
                results.append(capture(api, other, events, process.pid, index))
                if (index + 1) % 10 == 0:
                    print(f"Verified {index + 1}/{rounds} speech sessions", file=sys.stderr)
            assert api.Start("service-disconnected", 7)
            bus.release_name(owner.get_name())
            assert process.wait(timeout=4) == 0
            until(lambda: not has_capture_stream(), "release after service loss")
        with running("/tmp/worker", "--source", SOURCE) as orphan:
            assert orphan.wait(timeout=3) == 1
        assert bus.request_name(SERVICE, dbus.bus.NAME_FLAG_DO_NOT_QUEUE) == dbus.bus.REQUEST_NAME_REPLY_PRIMARY_OWNER
        with worker(bus, SOURCE, *options) as (api, _):
            assert api.Warmup()
            assert_released(api)
            until(lambda: not status(api)["warming_up"], "standalone warmup", timeout=30)
            assert_released(api)
            check_device_loss(api, events)
        assert not other_events
        print(json.dumps(summary(results), sort_keys=True))


@contextmanager
def running(*command):
    with tempfile.TemporaryFile() as log:
        process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=log)
        try:
            yield process
        except Exception:
            log.seek(0)
            sys.stderr.buffer.write(log.read())
            raise
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


@contextmanager
def private_audio():
    Path("/tmp/runtime").chmod(0o700)
    config = Path("/tmp/home/.config/pipewire/pipewire.conf.d")
    config.mkdir(parents=True)
    (config / "99-virtual-mic.conf").write_text(GRAPH)
    manager = Path("/tmp/home/.config/wireplumber")
    monitors = manager / "main.lua.d"
    monitors.mkdir(parents=True)
    (monitors / "89-disable-hardware.lua").write_text(
        "alsa_monitor.enabled = false\nlibcamera_monitor.enabled = false\nv4l2_monitor.enabled = false\n"
    )
    template = Path("/usr/share/wireplumber/wireplumber.conf").read_text()
    (manager / "wireplumber.conf").write_text("\n".join(line for line in template.splitlines() if "bluetooth.lua" not in line))
    with running("pipewire"):
        until(lambda: Path("/tmp/runtime/modern-ime-test").is_socket(), "private PipeWire socket")
        with running("wireplumber"):
            until(lambda: f"{SOURCE}:input_MONO" in ports("-i"), "software source")
            pump(0.4)
            yield


@contextmanager
def worker(bus, source, *options):
    with running("/tmp/worker", "--source", source, *options) as process:
        until(lambda: bus.name_has_owner(WORKER), "voice worker")
        api = dbus.Interface(bus.get_object(WORKER, WORKER_PATH), WORKER)
        yield api, process
    until(lambda: not bus.name_has_owner(WORKER), "worker shutdown")


def check_cancellation(api, other, events):
    assert not other.Warmup() and not other.Start("rejected", 99) and not other.Status()
    assert api.Start("cold-cancel", 2)
    assert not other.Cancel("cold-cancel")
    assert not api.Start("conflict", 99) and not api.Stop("conflict")
    until(lambda: sum(e.get("error") == "InvalidRequest" and e["session_id"] == "conflict" for e in events) == 2,
          "a separate error for each rejected request")
    assert status(api)["listening"]
    assert has_capture_stream()
    assert api.Cancel("cold-cancel")
    assert_released(api)
    assert not api.GetResult("cold-cancel")

    assert api.Start("cold-stop", 3)
    assert api.Stop("cold-stop")
    assert api.Cancel("cold-stop")
    assert_released(api)
    assert api.Warmup()
    assert_released(api)
    until(lambda: not status(api)["warming_up"], "recognizer warmup", timeout=30)
    ready = status(api)
    assert ready["recognizer_loaded"] and ready["vad_loaded"] and ready["punctuation_loaded"]
    assert not api.GetResult("cold-stop")


def check_silence(api, events):
    assert api.Start("zero-stream", 4)
    until(lambda: events and events[-1].get("error") == "AudioStreamSilent", "digital silence recovery", timeout=8)
    current = status(api)
    assert not current["listening"] and current["silent_stream_recoveries"] == 1
    assert not api.GetResult("zero-stream")
    assert_released(api)

    noise = Path("/tmp/quiet.wav")
    with wave.open(str(noise), "wb") as track:
        track.setparams((1, 2, 16_000, 0, "NONE", "not compressed"))
        track.writeframes(b"\x08\x00\x0f\x00\x17\x00\x20\x00\x30\x00\x20\x00\x17\x00\x0f\x00" * 2_000)
    assert api.Start("quiet", 5)
    play(noise)
    assert api.Stop("quiet")
    until(lambda: events[-1].get("error") == "EmptySpeech", "quiet audio without speech")
    assert not api.GetResult("quiet")
    assert status(api)["silent_stream_recoveries"] == 1

    assert api.Start("quick-tap", 6)
    pump(0.22)
    assert api.Stop("quick-tap")
    until(lambda: events and events[-1]["session_id"] == "quick-tap" and events[-1].get("error") == "EmptySpeech",
          "an early release without speech")
    assert_released(api)


def capture(api, other, events, pid, index):
    sample = tuple(SAMPLES)[index % len(SAMPLES)]
    session = f"speech-{index}"
    generation = 100 + index
    events.clear()
    assert api.Start(session, generation)
    assert not other.Stop(session)
    if index == 0:
        pump(1.6)
        waiting = status(api)
        assert waiting["listening"] and waiting["silent_stream_recoveries"] == 1
    play(WAVS / sample)
    assert api.Stop(session)
    until(lambda: events and events[-1]["state"] in ("review", "error"), "final transcript")
    current = status(api)
    result = events[-1]
    assert result["state"] == "review" and result["session_id"] == session
    assert result["focus_generation"] == generation
    assert result["text"] and result["text"][-1] in "。！？.!?"
    assert result["text"][:-1].endswith(ENDINGS[sample]), f"Missing sentence ending for {sample}"
    assert any(e["state"] == "listening" and e["text"] for e in events)
    assert json.loads(api.GetResult(session)) == result and not other.GetResult(session)
    assert not current["audio_overrun"] and not current["punctuation_failures"]
    assert_released(api)
    memory = next(s for s in Path(f"/proc/{pid}/status").read_text().splitlines() if s.startswith("VmRSS:"))
    return current["start_latency_ms"], current["finalization_ms"], int(memory.split()[1])


def play(path):
    with running("pw-play", "--target", "0", "--properties", "node.name=voice-test-play", str(path)) as player:
        output = until(lambda: next((p for p in ports("-o") if p.startswith("voice-test-play:")), None), "sample output")
        subprocess.run(["pw-link", output, f"{SOURCE}:input_MONO"], check=True, timeout=2)
        until(lambda: player.poll() is not None, "sample playback", timeout=12)
        assert player.returncode == 0
    pump(0.1)


def check_device_loss(api, events):
    events.clear()
    assert api.Start("disconnected", 6)
    nodes = json.loads(subprocess.check_output(["pw-dump"], timeout=3))
    source = next(node for node in nodes if node.get("info", {}).get("props", {}).get("node.name") == SOURCE)
    subprocess.run(["pw-cli", "destroy", str(source["id"])], check=True, timeout=2)
    until(lambda: events and events[-1].get("error") == "AudioDeviceMissing", "device loss")
    assert not status(api)["listening"] and not api.GetResult("disconnected")
    assert_released(api)


def has_capture_stream():
    nodes = json.loads(subprocess.check_output(["pw-dump"], timeout=3))
    return any(node.get("info", {}).get("props", {}).get("media.class") == "Stream/Input/Audio" for node in nodes)


def assert_released(api):
    before = status(api)
    assert not before["listening"] and before["stream_state"] == "unconnected"
    until(lambda: not has_capture_stream(), "microphone release")
    pump(0.12)
    assert status(api)["frames"] == before["frames"]


def ports(direction):
    return subprocess.check_output(["pw-link", direction], timeout=2, text=True).splitlines()


def status(api):
    return json.loads(api.Status())


def summary(results):
    starts, durations, memory = zip(*results)
    rank = math.ceil(len(results) * 0.95) - 1
    return {
        "sessions": len(results),
        "p95_start_ms": sorted(starts)[rank],
        "p95_finalize_ms": sorted(durations)[rank],
        "first_rss_kib": memory[0],
        "last_rss_kib": memory[-1],
        "peak_sampled_rss_kib": max(memory),
    }


def pump(seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        GLib.MainContext.default().iteration(False)
        time.sleep(0.002)


def until(check, description, timeout=5):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        value = check()
        if value:
            return value
        pump(0.02)
    raise TimeoutError(description)


if __name__ == "__main__":
    main()
