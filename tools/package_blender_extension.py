#!/usr/bin/env python3

# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
#
# Syncs tools/rox/ into tools/blender_rms_exporter/rox/ and builds a
# ready-to-install Blender 4.2+ / 5.x extension .zip archive.

import argparse
import os
import shutil
import sys
import tomllib
import zipfile

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
ROX_SRC_DIR = os.path.join(TOOLS_DIR, "rox")
ADDON_DIR = os.path.join(TOOLS_DIR, "blender_rms_exporter")
ROX_VENDOR_DIR = os.path.join(ADDON_DIR, "rox")
MANIFEST_PATH = os.path.join(ADDON_DIR, "blender_manifest.toml")

SKIP_DIRS = {"__pycache__"}
SKIP_SUFFIXES = (".pyc", ".pyo")


def sync_rox_package(check_only=False):
    """Copy tools/rox/*.py into tools/blender_rms_exporter/rox/, or verify they match."""
    src_files = sorted(
        f for f in os.listdir(ROX_SRC_DIR) if f.endswith(".py") and os.path.isfile(os.path.join(ROX_SRC_DIR, f))
    )
    if check_only:
        if not os.path.isdir(ROX_VENDOR_DIR):
            raise RuntimeError(f"Missing bundled rox package at {ROX_VENDOR_DIR}")
        dst_files = sorted(
            f
            for f in os.listdir(ROX_VENDOR_DIR)
            if f.endswith(".py") and os.path.isfile(os.path.join(ROX_VENDOR_DIR, f))
        )
        if src_files != dst_files:
            raise RuntimeError(f"Bundled rox files differ: src={src_files}, dst={dst_files}")
        for fname in src_files:
            with open(os.path.join(ROX_SRC_DIR, fname), "rb") as fs, open(
                os.path.join(ROX_VENDOR_DIR, fname), "rb"
            ) as fd:
                if fs.read() != fd.read():
                    raise RuntimeError(f"Bundled rox/{fname} is out of sync with tools/rox/{fname}")
        return

    os.makedirs(ROX_VENDOR_DIR, exist_ok=True)
    # Remove stale .py files not present in source
    for fname in os.listdir(ROX_VENDOR_DIR):
        full = os.path.join(ROX_VENDOR_DIR, fname)
        if fname in SKIP_DIRS and os.path.isdir(full):
            shutil.rmtree(full)
        elif fname.endswith(SKIP_SUFFIXES) and os.path.isfile(full):
            os.remove(full)
        elif fname.endswith(".py") and fname not in src_files and os.path.isfile(full):
            os.remove(full)

    for fname in src_files:
        shutil.copy2(os.path.join(ROX_SRC_DIR, fname), os.path.join(ROX_VENDOR_DIR, fname))


def load_manifest():
    with open(MANIFEST_PATH, "rb") as f:
        manifest = tomllib.load(f)
    for key in ("schema_version", "id", "version", "name", "type", "blender_version_min", "license"):
        if key not in manifest:
            raise ValueError(f"blender_manifest.toml is missing required key: {key}")
    return manifest


def build_extension_zip(out_dir=None, wrap_folder=False):
    manifest = load_manifest()
    ext_id = manifest["id"]
    version = manifest["version"]

    if out_dir is None:
        out_dir = os.path.join(TOOLS_DIR, "dist")
    os.makedirs(out_dir, exist_ok=True)

    zip_name = f"{ext_id}-{version}.zip"
    zip_path = os.path.join(out_dir, zip_name)

    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for root, dirs, files in os.walk(ADDON_DIR):
            dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS and not d.startswith("."))
            for fname in sorted(files):
                if fname.startswith(".") or fname.endswith(SKIP_SUFFIXES):
                    continue
                abs_path = os.path.join(root, fname)
                rel_path = os.path.relpath(abs_path, ADDON_DIR).replace(os.sep, "/")
                arcname = f"{ext_id}/{rel_path}" if wrap_folder else rel_path
                zf.write(abs_path, arcname)

    return zip_path, manifest


def main():
    parser = argparse.ArgumentParser(description="Package Rox-Engine Blender extension (.rms / .ran).")
    parser.add_argument("--out-dir", default=None, help="Output directory for the zip (default: tools/dist)")
    parser.add_argument(
        "--wrap-folder",
        action="store_true",
        help="Place files under blender_rms_exporter/ inside the zip (legacy add-on layout)",
    )
    parser.add_argument(
        "--check-sync",
        action="store_true",
        help="Verify bundled blender_rms_exporter/rox/ matches tools/rox/ without modifying files",
    )
    args = parser.parse_args()

    try:
        sync_rox_package(check_only=args.check_sync)
        if args.check_sync:
            manifest = load_manifest()
            print(f"OK: {manifest['id']} v{manifest['version']} manifest valid and rox/ is in sync.")
            return 0
        zip_path, manifest = build_extension_zip(out_dir=args.out_dir, wrap_folder=args.wrap_folder)
        print(f"Built Blender extension: {zip_path} ({manifest['id']} v{manifest['version']})")
        return 0
    except Exception as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
