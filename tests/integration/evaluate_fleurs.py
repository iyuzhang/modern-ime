"""Measure character error rates on a complete Google FLEURS cmn_hans_cn split.

Source: Conneau et al. (2022), https://huggingface.co/datasets/google/fleurs
CC BY 4.0 https://creativecommons.org/licenses/by/4.0/
"""

import argparse
import hashlib
import json
import random
import re
import subprocess
import sys
import tempfile
import unicodedata
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path

from prepare_voice_samples import ARCHIVE_SHA256, prepare


@dataclass(frozen=True)
class Split:
    archive_sha256: str
    transcripts_sha256: str
    recordings: int
    prompts: int


@dataclass(frozen=True)
class Reference:
    prompt: int
    text: str
    group: str


DATASET_REVISION = "70bb2e84b976b7e960aa89f1c648e09c59f894dd"
SPLITS = {
    "test": Split(
        ARCHIVE_SHA256,
        "5734461648f816181d7dab5fc79204b18c4b9bc2cd5138225b25c72d18385d21",
        945,
        349,
    ),
    "train": Split(
        "812346f79314a46347e1ed481c4948626fa63a6220e511907d1ec5860855df68",
        "89c4a48ffaf2811bf64a4c38a65ccf436e4e46feaf1ba762ba137fc324532200",
        3246,
        1500,
    ),
}
GROUPS = ("all", "han_only", "other")
BOOTSTRAP_REPLICATES = 10_000
BOOTSTRAP_SEED = 20261224
PAIRED_MEASURES = (
    "baseline_raw_cer_percent",
    "baseline_formatted_cer_percent",
    "candidate_raw_cer_percent",
    "candidate_formatted_cer_percent",
    "raw_improvement_pp",
    "formatted_improvement_pp",
    "baseline_formatting_improvement_pp",
    "candidate_formatting_improvement_pp",
)


def normalize(text):
    folded = unicodedata.normalize("NFKC", text).casefold()
    return "".join(c for c in folded if not c.isspace() and unicodedata.category(c)[0] not in "PS")


def references(path, split="test"):
    spec = SPLITS[split]
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != spec.transcripts_sha256:
        raise ValueError(f"Unexpected FLEURS {split} transcript file for revision {DATASET_REVISION}")
    result = {}
    for line in data.decode("utf-8").splitlines():
        prompt, name, raw, *_ = line.split("\t")
        text = normalize(raw)
        if not re.fullmatch(r"[0-9]+\.wav", name) or name in result or not text:
            raise ValueError("Invalid FLEURS recording name or reference")
        if not re.fullmatch(r"[0-9]+", prompt):
            raise ValueError("Invalid FLEURS prompt ID")
        group = "han_only" if re.fullmatch(r"[\u4e00-\u9fff]+", text) else "other"
        result[name] = Reference(int(prompt), text, group)
    if len(result) != spec.recordings or len({row.prompt for row in result.values()}) != spec.prompts:
        raise ValueError(f"Incomplete FLEURS {split} split")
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

    def add(self, characters, raw, formatted):
        self.recordings += 1
        self.characters += characters
        self.raw_errors += raw
        self.formatted_errors += formatted

    def summary(self):
        return {
            "recordings": self.recordings,
            "characters": self.characters,
            "raw_errors": self.raw_errors,
            "formatted_errors": self.formatted_errors,
            "raw_cer_percent": self._cer(self.raw_errors),
            "formatted_cer_percent": self._cer(self.formatted_errors),
        }

    def _cer(self, errors):
        return round(100 * errors / self.characters, 3) if self.characters else None


def evaluate(binary, model, directory, expected, *, prompt_scores=None):
    command = [binary.resolve(), "--model-dir", model.resolve(), "--json"]
    for name in expected:
        command.extend(("--wav", name))
    scores = {group: Score() for group in GROUPS}
    with subprocess.Popen(command, cwd=directory, stdout=subprocess.PIPE, encoding="utf-8") as process:
        for count, (name, reference) in enumerate(expected.items(), 1):
            line = process.stdout.readline()
            if not line:
                raise RuntimeError(f"Recognition stopped at recording {count} (exit {process.wait()})")
            row = json.loads(line)
            if row["wav"] != name:
                raise ValueError(f"Unexpected recording at position {count}")
            raw = distance(reference.text, normalize(row["raw_text"]))
            formatted = distance(reference.text, normalize(row["formatted_text"]))
            characters = len(reference.text)
            for group in ("all", reference.group):
                scores[group].add(characters, raw, formatted)
                if prompt_scores is not None:
                    prompt_scores[group][reference.prompt].add(characters, raw, formatted)
            if count % 100 == 0:
                print(f"{model.name} {count}/{len(expected)}", file=sys.stderr, flush=True)
        if process.stdout.readline() or process.wait() != 0:
            raise RuntimeError("Unexpected output or recognition failure")
    return {"model": model.name, **{name: score.summary() for name, score in scores.items()}}


def paired_summary(baseline, candidate):
    """Estimates CER and improvements by resampling paired prompt totals."""
    if baseline.keys() != candidate.keys():
        raise ValueError("Paired scores have different prompt IDs")
    prompts = [_paired_counts(baseline[key], candidate[key]) for key in sorted(baseline)]
    if not prompts:
        return {"prompts": 0}

    totals = tuple(map(sum, zip(*prompts)))
    estimates = _paired_rates(totals)
    rng = random.Random(BOOTSTRAP_SEED)
    draws = []
    for _ in range(BOOTSTRAP_REPLICATES):
        counts = tuple(map(sum, zip(*rng.choices(prompts, k=len(prompts)))))
        draws.append(_paired_rates(counts))

    return {
        "prompts": len(prompts),
        "recordings": sum(score.recordings for score in baseline.values()),
        "characters": totals[0],
        **{
            key: {"estimate": round(estimate, 4), "ci95": _interval(rates)}
            for key, estimate, rates in zip(PAIRED_MEASURES, estimates, zip(*draws))
        },
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Pinned cmn_hans_cn audio/<split>.tar.gz")
    parser.add_argument("transcripts", type=Path, help="Matching cmn_hans_cn <split>.tsv")
    parser.add_argument("--split", choices=SPLITS, default="test", help="Pinned dataset split (default: test)")
    parser.add_argument("--binary", type=Path, required=True, help="Path to modern-ime-asr-smoke")
    parser.add_argument("--model-dir", type=Path, action="append", required=True, help="Installed model directory (repeatable)")
    parser.add_argument(
        "--paired", action="store_true",
        help="Add prompt-level 95%% intervals for two models. Improvement is first-model CER minus second-model CER.",
    )
    args = parser.parse_args()
    if args.paired and len(args.model_dir) != 2:
        parser.error("--paired requires exactly two --model-dir arguments")
    try:
        _run(args)
    except (OSError, ValueError, RuntimeError) as error:
        parser.error(str(error))


def _run(args):
    spec = SPLITS[args.split]
    expected = references(args.transcripts, args.split)
    comparison = _comparison_metadata(args, spec) if args.paired else None
    samples = {f"{args.split}/{name}": (name, 16000) for name in expected}
    prompt_scores = []
    with tempfile.TemporaryDirectory(prefix="modern-ime-fleurs-") as root:
        directory = Path(root) / "samples"
        prepare(args.archive, directory, samples, archive_sha256=spec.archive_sha256)
        for model in args.model_dir:
            by_prompt = {group: defaultdict(Score) for group in GROUPS} if args.paired else None
            score = evaluate(args.binary, model, directory, expected, prompt_scores=by_prompt)
            print(json.dumps(score), flush=True)
            if by_prompt is not None:
                prompt_scores.append(by_prompt)

    if comparison is not None:
        baseline, candidate = prompt_scores
        for group in GROUPS:
            comparison[group] = paired_summary(baseline[group], candidate[group])
        print(json.dumps({"comparison": comparison}), flush=True)


def _comparison_metadata(args, spec):
    binary_digest = hashlib.sha256()
    with args.binary.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            binary_digest.update(block)
    return {
        "split": args.split,
        "dataset_revision": DATASET_REVISION,
        "archive_sha256": spec.archive_sha256,
        "transcripts_sha256": spec.transcripts_sha256,
        "binary_sha256": binary_digest.hexdigest(),
        "baseline_model": args.model_dir[0].name,
        "candidate_model": args.model_dir[1].name,
        "bootstrap": {
            "unit": "prompt",
            "method": "percentile",
            "confidence_level": 0.95,
            "replicates": BOOTSTRAP_REPLICATES,
            "seed": BOOTSTRAP_SEED,
        },
    }


def _paired_counts(baseline, candidate):
    if (baseline.recordings, baseline.characters) != (candidate.recordings, candidate.characters):
        raise ValueError("Paired scores cover different recordings or reference lengths")
    return (
        baseline.characters, baseline.raw_errors, baseline.formatted_errors,
        candidate.raw_errors, candidate.formatted_errors,
    )


def _paired_rates(counts):
    characters, baseline_raw, baseline_formatted, candidate_raw, candidate_formatted = counts
    return tuple(100 * errors / characters for errors in (
        baseline_raw, baseline_formatted, candidate_raw, candidate_formatted,
        baseline_raw - candidate_raw, baseline_formatted - candidate_formatted,
        baseline_raw - baseline_formatted, candidate_raw - candidate_formatted,
    ))


def _interval(rates):
    ordered = sorted(rates)
    return [_percentile(ordered, 0.025), _percentile(ordered, 0.975)]


def _percentile(ordered, fraction):
    index = (len(ordered) - 1) * fraction
    lower = int(index)
    upper = min(lower + 1, len(ordered) - 1)
    return round(ordered[lower] + (ordered[upper] - ordered[lower]) * (index - lower), 4)


if __name__ == "__main__":
    main()
