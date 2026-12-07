#!/usr/bin/env python3
"""Stage OpenMW-ordered loose/BSA assets into a PSP-friendly VFS tree."""

from __future__ import annotations

import argparse
import json
import shutil
import sys
import tempfile
from pathlib import Path
from PIL import Image

from bsa_archive import BSAArchive, BSAFormatError, safe_asset_path
from convert_texture import TextureError, convert_texture
from openmw_config import OpenMWConfigError, inspect_openmw_config

IMAGE_EXTENSIONS = {".bmp", ".dds", ".jpeg", ".jpg", ".png", ".tga"}
CONTENT_EXTENSIONS = {".bsa", ".esm", ".esp", ".omwaddon", ".omwgame",
                      ".omwscripts", ".mwidx"}
MAX_ASSET_FILES = 500_000
MAX_SOURCE_BYTES = 32 * 1024 * 1024 * 1024
VFS_ASCII_LOWER = str.maketrans(
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz")


class AssetStageError(ValueError):
    pass


class AssetOverlay:
    """Write VFS sources in priority order, replacing case-insensitive paths."""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.paths: dict[str, Path] = {}
        self.file_count = 0
        self.source_bytes = 0
        self.texture_count = 0
        self.texture_bytes = 0
        self.texture_manifest: list[dict[str, object]] = []

    def convert_image(self, source: Path, destination: Path,
                      source_label: str, output_label: str) -> None:
        try:
            with Image.open(source) as image:
                source_dimensions = list(image.size)
                opaque = image.convert("RGBA").getchannel("A").getextrema() == (255, 255)
            width, height, size = convert_texture(source, destination)
        except (OSError, ValueError, TextureError) as error:
            raise AssetStageError(f"{source_label}: {error}") from error
        self.texture_count += 1
        self.texture_bytes += size
        transformations = ["convert source color to RGBA",
                           "generate mip chain with Lanczos filtering",
                           ("quantize opaque RGB to PSP BGR565" if opaque
                            else "quantize RGBA to PSP RGBA4444")]
        if source_dimensions != [width, height]:
            transformations.append(
                "resize to PSP power-of-two dimensions with Lanczos filtering")
        self.texture_manifest.append({
            "source": source_label,
            "output": output_label,
            "source_dimensions": source_dimensions,
            "output_dimensions": [width, height],
            "output_bytes": size,
            "pixel_format": "BGR565" if opaque else "RGBA4444",
            "transformations": transformations,
        })

    def destination(self, raw_name: str) -> tuple[Path, Path]:
        relative = safe_asset_path(raw_name)
        relative = Path(relative.as_posix().translate(VFS_ASCII_LOWER))
        folded = relative.as_posix()
        previous = self.paths.get(folded)
        destination = self.root / relative
        if previous is not None and previous != destination:
            previous.unlink(missing_ok=True)
        destination.parent.mkdir(parents=True, exist_ok=True)
        self.paths[folded] = destination
        return relative, destination

    def accept_size(self, size: int) -> None:
        if self.file_count >= MAX_ASSET_FILES:
            raise AssetStageError(f"Asset count exceeds {MAX_ASSET_FILES:,}")
        self.file_count += 1
        self.source_bytes += size
        if self.source_bytes > MAX_SOURCE_BYTES:
            raise AssetStageError(
                f"Staged source payload exceeds {MAX_SOURCE_BYTES // (1024 ** 3)} GiB")

    def add_loose_file(self, source: Path, relative: Path) -> None:
        extension = source.suffix.casefold()
        self.accept_size(source.stat().st_size)
        if extension in IMAGE_EXTENSIONS:
            asset_path, destination = self.destination(
                relative.as_posix() + ".ptx")
            self.convert_image(source, destination, relative.as_posix(),
                               asset_path.as_posix())
        else:
            _asset_path, destination = self.destination(relative.as_posix())
            shutil.copyfile(source, destination)

    def add_archive_entry(self, archive: BSAArchive, entry) -> None:
        try:
            relative = safe_asset_path(entry.name)
        except BSAFormatError as error:
            raise AssetStageError(str(error)) from error
        self.accept_size(entry.size)
        if relative.suffix.casefold() in IMAGE_EXTENSIONS:
            asset_path, destination = self.destination(
                relative.as_posix() + ".ptx")
            with tempfile.TemporaryDirectory(prefix="openmw-asset-") as temporary:
                source = Path(temporary) / safe_asset_path(entry.name)
                archive.extract(entry, source)
                self.convert_image(source, destination,
                                   f"{archive.path.name}:{entry.name}",
                                   asset_path.as_posix())
        else:
            _asset_path, destination = self.destination(relative.as_posix())
            archive.extract(entry, destination)


def stage_assets(config_path: Path, output: Path,
                 tokens: dict[str, Path] | None = None,
                 encoding: str = "cp1252") -> dict[str, object]:
    config = inspect_openmw_config(config_path, tokens)
    if config["missing_archives"]:
        missing = ", ".join(str(name) for name in config["missing_archives"])
        raise AssetStageError(f"Configured fallback archives are missing: {missing}")

    data_dirs = [Path(str(path)).resolve() for path in config["data_directories"]]
    archives = config["fallback_archives"]
    if not data_dirs:
        raise AssetStageError("OpenMW config has no data directories")
    for data_dir in data_dirs:
        if not data_dir.is_dir():
            raise AssetStageError(f"Configured data directory is missing: {data_dir}")

    output = output.resolve()
    for source in data_dirs:
        if output == source or output in source.parents or source in output.parents:
            raise AssetStageError(
                "Output must be outside configured data directories")

    output.mkdir(parents=True, exist_ok=True)
    staged_vfs = output / "vfs"
    if staged_vfs.exists() and any(staged_vfs.iterdir()):
        raise AssetStageError(
            f"{staged_vfs} already contains staged assets; use a clean output directory")

    archive_paths: list[tuple[str, Path]] = []
    for archive_entry in archives:
        name = str(archive_entry["name"])
        raw_path = archive_entry["path"]
        if raw_path is None:
            raise AssetStageError(f"Configured fallback archive is missing: {name}")
        archive_paths.append((name, Path(str(raw_path)).resolve()))

    overlay = AssetOverlay(output / "vfs")
    for name, archive_path in archive_paths:
        archive = BSAArchive(archive_path, encoding)
        for entry in archive.iter_entries():
            overlay.add_archive_entry(archive, entry)

    for data_dir in data_dirs:
        for source in sorted(data_dir.rglob("*")):
            if not source.is_file() or source.is_symlink():
                continue
            if source.suffix.casefold() in CONTENT_EXTENSIONS:
                continue
            relative = source.relative_to(data_dir)
            try:
                safe_asset_path(relative.as_posix())
            except BSAFormatError as error:
                raise AssetStageError(str(error)) from error
            overlay.add_loose_file(source, relative)

    manifest = {
        "format": "openmw-psp-vfs-v1",
        "source_config": [Path(path).name for path in config["config_chain"]],
        "archive_priority_low_to_high": [name for name, _path in archive_paths],
        "data_directory_priority_low_to_high": [str(path) for path in data_dirs],
        "asset_count": len(overlay.paths),
        "source_files_processed": overlay.file_count,
        "source_payload_bytes_processed": overlay.source_bytes,
        "optimized_texture_count": overlay.texture_count,
        "optimized_texture_bytes_written": overlay.texture_bytes,
        "textures": overlay.texture_manifest,
        "root": "vfs/",
        "texture_policy": (
            "Images become PSP PTX1 assets with the original extension retained "
            "before .ptx (for example rock.tga.ptx), avoiding collisions between "
            "different source extensions. Other assets retain their VFS paths."),
        "note": (
            "Sources are overlaid in OpenMW registration order: fallback archives "
            "first, then configured data directories. Later sources replace earlier "
            "case-insensitive paths. The PSP terrain and PMS mesh texture loaders "
            "consume staged PTX textures; other runtime assets are not resolved "
            "through this VFS yet."),
    }
    (output / "openmw-assets.json").write_text(
        json.dumps(manifest, indent=2), encoding="utf-8")
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path, help="root openmw.cfg or its containing directory")
    parser.add_argument("output", type=Path, help="PSP data directory receiving vfs/")
    parser.add_argument("--encoding", default="cp1252",
                        help="BSA filename encoding (default: cp1252)")
    parser.add_argument("--token", action="append", default=[], metavar="TOKEN=PATH",
                        help="map an OpenMW path token, for example ?userdata?=/path")
    args = parser.parse_args()
    tokens: dict[str, Path] = {}
    for value in args.token:
        if "=" not in value:
            parser.error(f"invalid --token {value!r}; expected TOKEN=PATH")
        name, path = value.split("=", 1)
        if not name.startswith("?") or not name.endswith("?"):
            parser.error(f"invalid token name {name!r}; expected a name such as ?userdata?")
        tokens[name] = Path(path).resolve()
    try:
        result = stage_assets(args.config, args.output, tokens, args.encoding)
    except (OSError, ValueError, BSAFormatError, OpenMWConfigError,
            TextureError) as error:
        print(f"OpenMW asset staging failed: {error}", file=sys.stderr)
        return 1
    print(f"Staged {result['asset_count']:,} VFS assets to {args.output / 'vfs'}")
    print(f"Optimized {result['optimized_texture_count']:,} textures; "
          f"PTX1 payload: {result['optimized_texture_bytes_written']:,} bytes")
    print(f"Manifest: {args.output / 'openmw-assets.json'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
