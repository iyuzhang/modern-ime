"""Measure character error rates on the complete Google FLEURS cmn_hans_cn test split.

Source: Conneau et al. (2022), https://huggingface.co/datasets/google/fleurs
CC BY 4.0 https://creativecommons.org/licenses/by/4.0/
"""

import argparse
import hashlib
import json
import re
import subprocess
import sys
import tempfile
import unicodedata
from dataclasses import dataclass
from pathlib import Path

from prepare_voice_samples import prepare


REFERENCES_SHA256 = "5734461648f816181d7dab5fc79204b18c4b9bc2cd5138225b25c72d18385d21"


def normalize(text):
    folded = unicodedata.normalize("NFKC", text).casefold()
    return "".join(c for c in folded if not c.isspace() and unicodedata.category(c)[0] not in "PS")


def references(path):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != REFERENCES_SHA256:
        raise ValueError("Unexpected FLEURS transcript file. See docs/voice.md for the pinned source.")
    result = {}
    for line in data.decode("utf-8").splitlines():
        _, name, raw, *_ = line.split("\t")
        text = normalize(raw)
        if not re.fullmatch(r"[0-9]+\.wav", name) or name in result or not text:
            raise ValueError("Invalid FLEURS recording name or reference")
        result[name] = text
    if len(result) != 945:
        raise ValueError("Incomplete FLEURS test split")
    return result


def distance(reference, hypothesis):
    previous = list(range(len(hypothesis) + 1))
    for i, expected in enumerate(reference, 1):
        current = [i]
        for j, actual in enumerate(hypothesis, 1):
            current.append(min(previous[j] + 1, current[-1] + 1, previous[j - 1] + (expected != actual)))
        previous = current
    return previous[-1]


@dataclass
class Score:
    recordings: int = 0
    characters: int = 0
    raw_errors: int = 0
    formatted_errors: int = 0

    def add(self, reference, raw, formatted):
        self.recordings += 1
        self.characters += len(reference)
        self.raw_errors += raw
        self.formatted_errors += formatted

    def summary(self):
        return {
            "recordings": self.recordings,
            "characters": self.characters,
            "raw_errors": self.raw_errors,
            "formatted_errors": self.formatted_errors,
            "raw_cer_percent": round(100 * self.raw_errors / self.characters, 3),
            "formatted_cer_percent": round(100 * self.formatted_errors / self.characters, 3),
        }


def evaluate(binary, model, directory, expected):
    command = [binary.resolve(), "--model-dir", model.resolve(), "--json"]
    for name in expected:
        command.extend(("--wav", name))
    scores = {group: Score() for group in ("all", "han_only", "other")}
    with subprocess.Popen(command, cwd=directory, stdout=subprocess.PIPE, encoding="utf-8") as process:
        for count, (name, reference) in enumerate(expected.items(), 1):
            line = process.stdout.readline()
            if not line:
                raise RuntimeError(f"Recognition stopped at recording {count} (exit {process.wait()})")
            row = json.loads(line)
            if row["wav"] != name:
                raise ValueError(f"Unexpected recording at position {count}")
            raw = distance(reference, normalize(row["raw_text"]))
            formatted = distance(reference, normalize(row["formatted_text"]))
            group = "han_only" if re.fullmatch(r"[\u4e00-\u9fff]+", reference) else "other"
            scores["all"].add(reference, raw, formatted)
            scores[group].add(reference, raw, formatted)
            if count % 100 == 0:
                print(f"{model.name} {count}/{len(expected)}", file=sys.stderr, flush=True)
        if process.stdout.readline() or process.wait() != 0:
            raise RuntimeError("Unexpected output or recognition failure")
    return {"model": model.name, **{name: score.summary() for name, score in scores.items()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Pinned cmn_hans_cn audio/test.tar.gz")
    parser.add_argument("transcripts", type=Path, help="Matching cmn_hans_cn test.tsv")
    parser.add_argument("--binary", type=Path, required=True, help="Path to modern-ime-asr-smoke")
    parser.add_argument("--model-dir", type=Path, action="append", required=True, help="Installed model directory (repeatable)")
    args = parser.parse_args()
    try:
        expected = references(args.transcripts)
        samples = {f"test/{name}": (name, 16000) for name in expected}
        with tempfile.TemporaryDirectory(prefix="modern-ime-fleurs-") as root:
            directory = Path(root) / "samples"
            prepare(args.archive, directory, samples)
            for model in args.model_dir:
                print(json.dumps(evaluate(args.binary, model, directory, expected)), flush=True)
    except (OSError, ValueError, RuntimeError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
