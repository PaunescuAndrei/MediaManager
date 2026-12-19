# Third-Party Dependencies

This directory contains external libraries and dependencies used by MediaManager.

## Automated Dependency Management

To download and update all third-party dependencies (including headers, sources, and large binaries like ONNX Runtime), run the Python automation script:

```bash
python update_dependencies.py
```

This script downloads and installs the following dependencies:
1.  **Beat This!**: Source files pinned to an exact `beat_this_cpp` commit, plus pinned copies of `miniaudio`, `pocketfft`, and `r8brain`.
2.  **ONNX Runtime**: Downloads the pinned Windows x64 release (v1.32.0), verifies its SHA-256 checksum, and extracts it.
3.  **AI Model**: Downloads `beat_this.onnx` from the same pinned `beat_this_cpp` commit.

The commit and version pins live at the top of `update_dependencies.py`. Downloads are staged to temporary files and only replace installed files after they succeed; the script exits non-zero if any component fails.

The script also reapplies two small compatibility patches to the pinned Beat This! sources: it includes `<array>` in `DBNPostprocessor.cpp` and declares the `use_dbn` constructor parameter in `beat_this_api.h`. Upstream commit `07ab790` omits both, which breaks MSVC compilation. If a future pin fixes them upstream, the script skips the already-applied patch; if upstream changes the surrounding code, the patch fails visibly instead of silently drifting.

Current pins:

| Dependency | Pin |
| --- | --- |
| `beat_this_cpp` (including the model) | `07ab790a9ec2eda8093d52d249e3ec4f0510ee72` |
| `miniaudio` | `877ea4a7c2601c7b0f2a44e83dfac42e6470fea6` (0.11.26) |
| `pocketfft` | `2b80f5e8f323e5c5f5aa8f4f579265d9c364728d` (`cpp` branch) |
| `r8brain` | `e71c31bf320f84210bb4bdcb57e296c39ce940f9` |
| ONNX Runtime | `1.32.0` |

## Manual Setup Instructions

If the script fails or you are on a restricted environment, follow these steps:

### 1. Beat This! Library
*   **Location**: `beat_this/`
*   **Sources**: Download the `.h` and `.cpp` files from the [pinned `beat_this_cpp` Source tree](https://github.com/mosynthkey/beat_this_cpp/tree/07ab790a9ec2eda8093d52d249e3ec4f0510ee72/Source).
    *   *Compatibility patch*: When installing manually, apply the two edits described above (the `<array>` include in `DBNPostprocessor.cpp` and the `use_dbn` constructor parameter in `beat_this_api.h`).
*   **Dependencies**:
    *   `miniaudio.h` from the [pinned miniaudio commit](https://github.com/mackron/miniaudio/tree/877ea4a7c2601c7b0f2a44e83dfac42e6470fea6)
    *   `pocketfft_hdronly.h` from the [pinned pocketfft commit](https://github.com/mreineck/pocketfft/tree/2b80f5e8f323e5c5f5aa8f4f579265d9c364728d)
    *   The required r8brain headers in `beat_this/r8brain/` from the [pinned r8brain commit](https://github.com/avaneev/r8brain-free-src/tree/e71c31bf320f84210bb4bdcb57e296c39ce940f9)

### 2. ONNX Runtime
*   **Location**: `onnxruntime/`
*   **Version**: 1.32.0 (Required)
*   **Download**: Get the Windows x64 zip from [ONNX Runtime Releases](https://github.com/microsoft/onnxruntime/releases/tag/v1.32.0) and verify it against `ONNX_SHA256` in `update_dependencies.py`.
*   **Install**: Extract the zip and place the `include` and `lib` folders into `MediaManager/src/thirdparty/onnxruntime/`.

### 3. AI Model (Required)
*   **Location**: `MediaManager/src/resources/models/beat_this.onnx`
*   **Download**: Get `beat_this.onnx` from the [pinned `beat_this_cpp` onnx directory](https://github.com/mosynthkey/beat_this_cpp/tree/07ab790a9ec2eda8093d52d249e3ec4f0510ee72/onnx).
*   **Install**: Place the file at the location above. (This file is ignored by git due to size).
