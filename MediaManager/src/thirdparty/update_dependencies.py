import hashlib
import os
import shutil
import sys
import tempfile
import urllib.request
import zipfile

ONNX_VERSION = "1.32.0"
ONNX_SHA256 = "aaa1d04fcf86bd31e84b90bc0cbde80e632bd0720dcc5d8ba05c4fe45c09d127"
ONNX_URL = f"https://github.com/microsoft/onnxruntime/releases/download/v{ONNX_VERSION}/onnxruntime-win-x64-{ONNX_VERSION}.zip"
ONNX_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "onnxruntime")

BEAT_THIS_COMMIT = "07ab790a9ec2eda8093d52d249e3ec4f0510ee72"
MINIAUDIO_COMMIT = "877ea4a7c2601c7b0f2a44e83dfac42e6470fea6"
POCKETFFT_COMMIT = "2b80f5e8f323e5c5f5aa8f4f579265d9c364728d"
R8BRAIN_COMMIT = "e71c31bf320f84210bb4bdcb57e296c39ce940f9"


def github_raw(repository, commit, path):
    return f"https://raw.githubusercontent.com/{repository}/{commit}/{path}"


MODEL_URL = github_raw("mosynthkey/beat_this_cpp", BEAT_THIS_COMMIT, "onnx/beat_this.onnx")
# Path to src/resources/models/beat_this.onnx. Script is in src/thirdparty/
MODEL_DEST_DIR = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "resources", "models"))
MODEL_DEST = os.path.join(MODEL_DEST_DIR, "beat_this.onnx")

BEAT_THIS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "beat_this")
BEAT_THIS_SOURCES = [
    "beat_this_api.h",
    "beat_this_api.cpp",
    "InferenceProcessor.h",
    "InferenceProcessor.cpp",
    "MelSpectrogram.h",
    "MelSpectrogram.cpp",
    "Postprocessor.h",
    "Postprocessor.cpp",
    "DBNPostprocessor.h",
    "DBNPostprocessor.cpp",
]
R8BRAIN_FILES = [
    "CDSPBlockConvolver.h",
    "CDSPFIRFilter.h",
    "CDSPFracInterpolator.h",
    "CDSPHBDownsampler.h",
    "CDSPHBDownsampler.inc",
    "CDSPHBUpsampler.h",
    "CDSPHBUpsampler.inc",
    "CDSPProcessor.h",
    "CDSPRealFFT.h",
    "CDSPResampler.h",
    "CDSPSincFilterGen.h",
    "fft/fft4g.h",
    "fft/pffft.h",
    "fft/pffft_double.h",
    "r8bbase.h",
    "r8bconf.h",
]
BEAT_THIS_FILES = [
    {
        "url": github_raw("mosynthkey/beat_this_cpp", BEAT_THIS_COMMIT, f"Source/{name}"),
        "path": name,
    }
    for name in BEAT_THIS_SOURCES
] + [
    {
        "url": github_raw("mackron/miniaudio", MINIAUDIO_COMMIT, "miniaudio.h"),
        "path": "miniaudio.h",
    },
    {
        "url": github_raw("mreineck/pocketfft", POCKETFFT_COMMIT, "pocketfft_hdronly.h"),
        "path": "pocketfft_hdronly.h",
    },
] + [
    {
        "url": github_raw("avaneev/r8brain-free-src", R8BRAIN_COMMIT, name),
        "path": f"r8brain/{name}",
    }
    for name in R8BRAIN_FILES
]

BEAT_THIS_PATCHES = {
    "beat_this_api.h": [
        (
            "    explicit BeatThis(const std::string& onnx_model_path);\n",
            "    explicit BeatThis(const std::string& onnx_model_path, bool use_dbn = false);\n",
        ),
    ],
    "DBNPostprocessor.cpp": [
        (
            "#include <algorithm>\n",
            "#include <algorithm>\n#include <array>\n",
        ),
    ],
}


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def download_file(url, path, expected_sha256=None):
    print(f"Downloading {os.path.basename(path)}...")
    parent_dir = os.path.dirname(os.path.abspath(path))
    os.makedirs(parent_dir, exist_ok=True)
    fd, temp_path = tempfile.mkstemp(prefix=os.path.basename(path) + ".", suffix=".tmp", dir=parent_dir)
    os.close(fd)
    try:
        with urllib.request.urlopen(url, timeout=120) as response, open(temp_path, "wb") as target:
            shutil.copyfileobj(response, target)

        if expected_sha256 and sha256_file(temp_path) != expected_sha256.lower():
            raise ValueError(f"SHA-256 mismatch for {url}")

        os.replace(temp_path, path)
        return True
    except Exception as e:
        print(f"Error downloading {path}: {e}")
        return False
    finally:
        if os.path.exists(temp_path):
            os.remove(temp_path)


def apply_source_patches(file_path, replacements):
    with open(file_path, "r", encoding="utf-8") as f:
        content = f.read()

    changed = False
    for old, new in replacements:
        if new in content:
            continue
        if old not in content:
            raise ValueError(f"Expected upstream source text not found in {file_path}")
        content = content.replace(old, new, 1)
        changed = True

    if changed:
        with open(file_path, "w", encoding="utf-8", newline="\n") as f:
            f.write(content)


def update_beat_this():
    print(f"Updating BeatThis dependencies in {BEAT_THIS_DIR}...")
    os.makedirs(BEAT_THIS_DIR, exist_ok=True)

    success_count = 0
    for file_info in BEAT_THIS_FILES:
        full_path = os.path.join(BEAT_THIS_DIR, file_info["path"])
        if download_file(file_info["url"], full_path):
            success_count += 1

    print(f"BeatThis download complete. {success_count}/{len(BEAT_THIS_FILES)} files processed.")
    if success_count != len(BEAT_THIS_FILES):
        return False

    try:
        for file_name, replacements in BEAT_THIS_PATCHES.items():
            apply_source_patches(os.path.join(BEAT_THIS_DIR, file_name), replacements)
    except Exception as e:
        print(f"Error applying BeatThis source patches: {e}")
        return False

    print("BeatThis update complete.")
    return True


def update_onnxruntime():
    print(f"Updating ONNX Runtime {ONNX_VERSION}...")
    zip_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "onnxruntime.zip")

    if not download_file(ONNX_URL, zip_path, ONNX_SHA256):
        print("Failed to download ONNX Runtime.")
        return False

    extract_dir = ONNX_DIR + ".extracting"
    print("Extracting ONNX Runtime...")
    try:
        if os.path.exists(extract_dir):
            shutil.rmtree(extract_dir)
        os.makedirs(extract_dir)

        with zipfile.ZipFile(zip_path, "r") as zip_ref:
            members = zip_ref.namelist()
            root_folder = members[0].partition("/")[0]
            extracted_file_count = 0

            for member in members:
                if not (member.startswith(root_folder + "/include/") or member.startswith(root_folder + "/lib/")):
                    continue

                relative_path = member[len(root_folder) + 1:]
                target_path = os.path.join(extract_dir, relative_path)

                if member.endswith("/"):
                    os.makedirs(target_path, exist_ok=True)
                    continue

                os.makedirs(os.path.dirname(target_path), exist_ok=True)
                with zip_ref.open(member) as source, open(target_path, "wb") as target:
                    shutil.copyfileobj(source, target)
                extracted_file_count += 1

            if extracted_file_count == 0:
                raise ValueError("Archive did not contain include/lib files")

        with open(os.path.join(extract_dir, "VERSION_NUMBER"), "w") as f:
            f.write(ONNX_VERSION)

        if os.path.exists(ONNX_DIR):
            shutil.rmtree(ONNX_DIR)
        os.replace(extract_dir, ONNX_DIR)
        print(f"ONNX Runtime extracted to {ONNX_DIR}")
        return True
    except Exception as e:
        print(f"Error extracting ONNX Runtime: {e}")
        return False
    finally:
        if os.path.exists(zip_path):
            os.remove(zip_path)
        if os.path.exists(extract_dir):
            shutil.rmtree(extract_dir)


def update_model():
    print("Updating AI Model (beat_this.onnx)...")
    os.makedirs(MODEL_DEST_DIR, exist_ok=True)

    if download_file(MODEL_URL, MODEL_DEST):
        print(f"Model downloaded to {MODEL_DEST}")
        return True

    print("Failed to download AI Model.")
    return False


def main():
    print("Starting dependency update...")
    results = [
        ("BeatThis", update_beat_this()),
        ("ONNX Runtime", update_onnxruntime()),
        ("AI Model", update_model()),
    ]
    print("\n" + "-" * 30)
    failed = [name for name, succeeded in results if not succeeded]
    if failed:
        print(f"Dependency update failed: {', '.join(failed)}.")
        return 1

    print("All tasks completed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
