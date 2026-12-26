"""Converts three Google FLEURS cmn_hans_cn test clips to PCM16 for the isolated worker test.

Source: Conneau et al. (2022), https://huggingface.co/datasets/google/fleurs
CC BY 4.0 https://creativecommons.org/licenses/by/4.0/
"""

import argparse
import hashlib
import struct
import tarfile
import wave
from pathlib import Path


ARCHIVE_SHA256 = "09d19ad18f5d7e91076880807e866cd16abd924c7052b55f71cdae91714fc166"
SAMPLES = {
    "test/5479411876618006152.wav": ("internet.wav", 16000),
    "test/12108726579659517297.wav": ("news.wav", 16000),
    "test/2457828970653407656.wav": ("pyramids.wav", 8000),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Local copy of the pinned cmn_hans_cn audio/test.tar.gz")
    parser.add_argument("output", type=Path, help="New directory for the three WAVs")
    args = parser.parse_args()
    try:
        prepare(args.archive, args.output, SAMPLES)
    except (OSError, ValueError) as error:
        parser.error(str(error))


def prepare(path, output, samples, *, archive_sha256=ARCHIVE_SHA256):
    """Converts only the requested files from the verified archive into a new directory."""
    with path.open("rb") as source:
        digest = hashlib.sha256()
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
        if digest.hexdigest() != archive_sha256:
            raise ValueError("Unexpected FLEURS archive. See docs/voice.md for the pinned source.")
        source.seek(0)
        output.mkdir(mode=0o700)
        remaining = dict(samples)
        with tarfile.open(fileobj=source, mode="r|gz") as archive:
            for member in archive:
                if member.name in remaining:
                    name, rate = remaining.pop(member.name)
                    convert(archive.extractfile(member).read(), output / name, rate)
        if remaining:
            raise ValueError(f"Missing {len(remaining)} FLEURS recordings")


def convert(data, target, rate):
    """Converts the pinned mono IEEE float WAV and averages adjacent frames at 8 kHz."""
    offset = 12
    while offset + 8 <= len(data):
        tag, size = struct.unpack_from("<4sI", data, offset)
        start = offset + 8
        if tag == b"data":
            break
        offset = start + size + size % 2
    else:
        raise ValueError("Missing WAV data chunk")
    frames = struct.iter_unpack("<f" if rate == 16000 else "<ff", data[start:start + size])
    samples = [max(-32768, min(32767, round(sum(frame) * 32768 / len(frame)))) for frame in frames]
    with wave.open(str(target), "wb") as output:
        output.setparams((1, 2, rate, len(samples), "NONE", "NONE"))
        output.writeframes(struct.pack(f"<{len(samples)}h", *samples))


if __name__ == "__main__":
    main()
