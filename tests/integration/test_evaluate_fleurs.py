import contextlib
import hashlib
import io
import json
import struct
import tarfile
import tempfile
import unittest
import wave
from pathlib import Path
from unittest.mock import MagicMock, patch

import evaluate_fleurs as fleurs


class FleursTest(unittest.TestCase):
    def setUp(self):
        resources = contextlib.ExitStack()
        self.addCleanup(resources.close)
        root = Path(resources.enter_context(tempfile.TemporaryDirectory()))
        self.binary = root / "smoke"
        self.binary.write_bytes(b"fake ASR executable")
        self.baseline = root / "small"
        self.candidate = root / "large"
        self.names = ("1.wav", "2.wav", "3.wav")
        self.files = {}
        splits = {}
        for split in ("test", "train"):
            archive = root / f"{split}.tar.gz"
            transcripts = root / f"{split}.tsv"
            transcripts.write_text(
                f"1\t1.wav\t甲乙！\t{split}\n1\t2.wav\t甲乙！\n2\t3.wav\tＣ\n",
                encoding="utf-8",
            )
            clip = struct.pack(
                "<4sI4s4sIHHIIHH4sIf",
                b"RIFF", 40, b"WAVE", b"fmt ", 16, 3, 1, 16000, 64000, 4, 32, b"data", 4, 0.5,
            )
            with tarfile.open(archive, "w:gz") as output:
                for name in self.names:
                    member = tarfile.TarInfo(f"{split}/{name}")
                    member.size = len(clip)
                    output.addfile(member, io.BytesIO(clip))
            self.files[split] = (archive, transcripts)
            splits[split] = fleurs.Split(
                hashlib.sha256(archive.read_bytes()).hexdigest(),
                hashlib.sha256(transcripts.read_bytes()).hexdigest(),
                len(self.names),
                2,
            )
        resources.enter_context(patch.dict(fleurs.SPLITS, splits))
        resources.enter_context(patch.object(fleurs, "BOOTSTRAP_REPLICATES", 200))

    def test_main_defaultTestSplitPreservesModelOutput(self):
        with patch.object(fleurs, "paired_summary") as paired:
            output = self.run_evaluation(self.files["test"], [self.baseline])
        paired.assert_not_called()
        self.assertEqual(len(output), 1)
        self.assertEqual(set(output[0]), {"model", "all", "han_only", "other"})
        self.assertEqual(output[0]["all"], {
            "recordings": 3,
            "characters": 5,
            "raw_errors": 2,
            "formatted_errors": 1,
            "raw_cer_percent": 40.0,
            "formatted_cer_percent": 20.0,
        })

    def test_main_fixedTrainSplitPairsAllRecordingsOfEachPrompt(self):
        output = self.run_evaluation(
            self.files["train"], [self.baseline, self.candidate], "--split", "train", "--paired",
        )
        self.assertEqual([row["model"] for row in output[:2]], ["small", "large"])
        comparison = output[2]["comparison"]
        self.assertEqual(comparison["split"], "train")
        self.assertEqual(comparison["binary_sha256"], hashlib.sha256(self.binary.read_bytes()).hexdigest())
        self.assertEqual(comparison["all"]["prompts"], 2)
        self.assertEqual(comparison["all"]["recordings"], 3)
        self.assertEqual(comparison["all"]["characters"], 5)
        self.assertEqual(comparison["all"]["raw_improvement_pp"], {"estimate": 0.0, "ci95": [-100.0, 25.0]})
        self.assertEqual(comparison["han_only"]["raw_improvement_pp"], {"estimate": 25.0, "ci95": [25.0, 25.0]})
        self.assertEqual(comparison["other"]["raw_improvement_pp"], {"estimate": -100.0, "ci95": [-100.0, -100.0]})

    def test_main_rejectsArchiveFromOtherSplitBeforeRecognition(self):
        archive, _ = self.files["test"]
        _, transcripts = self.files["train"]
        errors = io.StringIO()
        with patch.object(self, "recognizer") as recognizer, contextlib.redirect_stderr(errors):
            with self.assertRaises(SystemExit) as exit_context:
                self.run_evaluation((archive, transcripts), [self.baseline], "--split", "train")
        self.assertEqual(exit_context.exception.code, 2)
        self.assertIn("Unexpected FLEURS archive", errors.getvalue())
        recognizer.assert_not_called()

    def test_references_rejectsTranscriptsFromOtherSplit(self):
        _, transcripts = self.files["test"]
        with self.assertRaisesRegex(ValueError, "Unexpected FLEURS train transcript file"):
            fleurs.references(transcripts, "train")

    def test_paired_summary_identicalModelsShareBootstrapDraws(self):
        first = fleurs.Score(recordings=2, characters=4, raw_errors=4, formatted_errors=0)
        second = fleurs.Score(recordings=1, characters=1, raw_errors=0, formatted_errors=1)
        result = fleurs.paired_summary({1: first, 2: second}, {2: second, 1: first})
        self.assertEqual(result["baseline_raw_cer_percent"], {"estimate": 80.0, "ci95": [0.0, 100.0]})
        self.assertEqual(result["raw_improvement_pp"], {"estimate": 0.0, "ci95": [0.0, 0.0]})

    def test_paired_summary_rejectsMismatchingPromptsAndReferenceLengths(self):
        score = fleurs.Score(recordings=1, characters=1)
        with self.assertRaisesRegex(ValueError, "different prompt"):
            fleurs.paired_summary({1: score}, {2: score})
        with self.assertRaisesRegex(ValueError, "different recordings or reference lengths"):
            fleurs.paired_summary({1: score}, {1: fleurs.Score(recordings=1, characters=2)})

    def run_evaluation(self, files, models, *options):
        argv = ["evaluate_fleurs.py", *map(str, files), "--binary", str(self.binary), *options]
        for model in models:
            argv.extend(("--model-dir", str(model)))
        output = io.StringIO()
        with (
            patch("sys.argv", argv),
            patch.object(fleurs.subprocess, "Popen", side_effect=self.recognizer),
            contextlib.redirect_stdout(output),
        ):
            fleurs.main()
        rows = [json.loads(line) for line in output.getvalue().splitlines()]
        self.assertNotIn("甲乙", json.dumps(rows, ensure_ascii=False))
        return rows

    def recognizer(self, command, *, cwd, stdout, encoding):
        model = command[2]
        self.assertEqual(tuple(command[5::2]), self.names)
        for name in self.names:
            with wave.open(str(cwd / name), "rb") as clip:
                self.assertEqual((clip.getframerate(), clip.getnframes()), (16000, 1))
        hypotheses = [("甲", "甲乙"), ("甲", "甲"), ("C", "C")]
        if model == self.candidate:
            hypotheses = [("甲乙", "甲乙"), ("甲", "甲乙"), ("", "")]
        rows = [
            {"wav": name, "raw_text": raw, "formatted_text": formatted}
            for name, (raw, formatted) in zip(self.names, hypotheses)
        ]
        process = MagicMock()
        process.__enter__.return_value = process
        process.stdout = io.StringIO("".join(json.dumps(row) + "\n" for row in rows))
        process.wait.return_value = 0
        return process


if __name__ == "__main__":
    unittest.main()
