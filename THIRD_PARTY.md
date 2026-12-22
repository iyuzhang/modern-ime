# Third-party notices

Modern IME is distributed under the [MIT license](LICENSE), with the
following Apache-2.0 files in the speech adapter.

- `src/voice-worker/sherpa_api.h` contains a subset of the
  [sherpa-onnx v1.13.2 C API](https://github.com/k2-fsa/sherpa-onnx/blob/v1.13.2/sherpa-onnx/c-api/c-api.h).
  Copyright © 2023 Xiaomi Corporation. Modern IME adapted the declarations
  for a C++ namespace and runtime loading.
- `src/voice-worker/sherpa_api.cpp` implements the runtime loader for that
  interface. Copyright © 2026 iyuzhang.

Both files are covered by the [Apache License, Version 2.0](LICENSES/Apache-2.0.txt).
The [theme artwork](assets/themes/README.md) is distributed under MIT.

The distribution supplies Fcitx 5, libime, Qt, OpenCC, SQLite and PipeWire.
Their packages carry the corresponding licenses. The speech runtime, speech
models and optional dictionaries are separate downloads. See the
[voice model sources](docs/voice.md) and [dictionary installer](tools/install-dictionary.sh)
for the pinned files and their origins.
