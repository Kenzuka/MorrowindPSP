#!/usr/bin/env python3
"""Read OpenMW content and data-directory order from openmw.cfg files."""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable


MULTI_VALUE_KEYS = {"config", "content", "data", "fallback-archive", "replace"}


class OpenMWConfigError(ValueError):
    pass


@dataclass(frozen=True)
class ConfigValue:
    key: str
    value: str
    source: Path
    line: int


def _read_value(raw: str, source: Path, line: int) -> str:
    raw = raw.strip()
    if not raw.startswith('"'):
        return raw

    result: list[str] = []
    index = 1
    while index < len(raw):
        char = raw[index]
        if char == '"':
            return "".join(result)
        if char == "&":
            index += 1
            if index >= len(raw):
                raise OpenMWConfigError(f"{source}:{line}: trailing ampersand in quoted value")
            char = raw[index]
        result.append(char)
        index += 1
    raise OpenMWConfigError(f"{source}:{line}: unterminated quoted value")


def parse_config(path: Path) -> list[ConfigValue]:
    values: list[ConfigValue] = []
    try:
        lines = path.read_text(encoding="utf-8-sig").splitlines()
    except (OSError, UnicodeError) as error:
        raise OpenMWConfigError(f"Cannot read config {path}: {error}") from error

    for line_number, line in enumerate(lines, 1):
        stripped = line.lstrip()
        if not stripped or stripped.startswith("#") or "=" not in stripped:
            continue
        key, raw_value = stripped.split("=", 1)
        key = key.strip().casefold()
        value = _read_value(raw_value, path, line_number)
        if key and value:
            values.append(ConfigValue(key, value, path, line_number))
    return values


def _resolve_path(raw: str, source: Path, tokens: dict[str, Path]) -> Path:
    if raw.startswith("?"):
        close = raw.find("?", 1)
        if close > 1:
            token = raw[:close + 1]
            if token not in tokens:
                raise OpenMWConfigError(
                    f"{source}: path token {token} needs an explicit token mapping"
                )
            base = tokens[token]
            suffix = raw[close + 1:].lstrip("/\\")
            return (base / suffix).resolve()
    path = Path(raw.replace("\\", "/"))
    if not path.is_absolute():
        path = source.parent / path
    return path.resolve()


def load_config_chain(config_path: Path,
                      tokens: dict[str, Path] | None = None) -> list[list[ConfigValue]]:
    """Load a root config and the config directories it references in order."""
    token_map = tokens or {}
    root = config_path.resolve()
    pending = [root]
    seen: set[Path] = set()
    chain: list[list[ConfigValue]] = []

    while pending:
        current = pending.pop(0)
        if current.is_dir():
            current = current / "openmw.cfg"
        current = current.resolve()
        if current in seen:
            continue
        seen.add(current)
        if not current.is_file():
            continue
        entries = parse_config(current)
        replace_config = any(value.key == "replace"
                             and value.value.casefold() == "config"
                             for value in entries)
        if replace_config and len(chain) > 1:
            chain = chain[:1]
        chain.append(entries)

        config_values = [entry for entry in entries if entry.key == "config"]
        for entry in config_values:
            directory = _resolve_path(entry.value, entry.source, token_map)
            pending.append(directory / "openmw.cfg")

    return chain


def collect_options(chain: Iterable[list[ConfigValue]]) -> dict[str, list[ConfigValue]]:
    """Merge config sources in OpenMW order, including composing-list replacement."""
    result: dict[str, list[ConfigValue]] = {}
    for entries in chain:
        replacements = {
            value.value.casefold()
            for value in entries
            if value.key == "replace"
        }
        for key in replacements:
            if key in MULTI_VALUE_KEYS:
                result[key] = []
        for value in entries:
            key = value.key
            if key == "replace":
                continue
            if key in MULTI_VALUE_KEYS:
                result.setdefault(key, []).append(value)
            else:
                result[key] = [value]
    return result


def collect_fallbacks(chain: Iterable[list[ConfigValue]]) -> dict[str, str]:
    """Merge composing OpenMW fallback maps with each source's priority."""
    sources = list(chain)
    result: dict[str, str] = {}
    for entries in reversed(sources):
        source_values: dict[str, str] = {}
        replace_fallback = False
        for entry in entries:
            if entry.key == "replace" and entry.value.casefold() == "fallback":
                replace_fallback = True
            if entry.key != "fallback":
                continue
            name, separator, value = entry.value.partition(",")
            if not separator or not name:
                raise OpenMWConfigError(
                    f"{entry.source}:{entry.line}: invalid fallback entry")
            source_values[name] = value
        if replace_fallback:
            result = source_values
        else:
            for name, value in source_values.items():
                result[name] = value
    return result


def _find_case_insensitive(directory: Path, name: str) -> Path | None:
    if not directory.is_dir():
        return None
    wanted = name.casefold()
    try:
        for entry in directory.iterdir():
            if entry.name.casefold() == wanted:
                return entry if entry.is_file() else None
    except OSError:
        return None
    return None


def inspect_openmw_config(config_path: Path,
                          tokens: dict[str, Path] | None = None) -> dict[str, object]:
    token_map = tokens or {}
    chain = load_config_chain(config_path, token_map)
    if not chain:
        raise OpenMWConfigError(f"No readable openmw.cfg found from {config_path}")
    options = collect_options(chain)
    fallbacks = collect_fallbacks(chain)

    data_dirs = [
        _resolve_path(value.value, value.source, token_map)
        for value in options.get("data", [])
    ]
    local_values = options.get("data-local", [])
    if local_values:
        data_dirs.append(_resolve_path(local_values[-1].value,
                                       local_values[-1].source, token_map))

    content = [value.value for value in options.get("content", [])]
    archives = [value.value for value in options.get("fallback-archive", [])]

    resolved_content = []
    for name in content:
        found = next((path for directory in reversed(data_dirs)
                      if (path := _find_case_insensitive(directory, name)) is not None), None)
        resolved_content.append({"name": name, "path": str(found) if found else None})

    resolved_archives = []
    for name in archives:
        found = next((path for directory in reversed(data_dirs)
                      if (path := _find_case_insensitive(directory, name)) is not None), None)
        resolved_archives.append({"name": name, "path": str(found) if found else None})

    return {
        "config_chain": [str(entries[0].source) for entries in chain if entries],
        "data_directories": [str(path) for path in data_dirs],
        "content": resolved_content,
        "fallback_archives": resolved_archives,
        "fallbacks": fallbacks,
        "missing_content": [entry["name"] for entry in resolved_content if entry["path"] is None],
        "missing_archives": [entry["name"] for entry in resolved_archives if entry["path"] is None],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path, help="root openmw.cfg or its containing directory")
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
        result = inspect_openmw_config(args.config, tokens)
    except OpenMWConfigError as error:
        print(f"OpenMW config inspection failed: {error}", file=sys.stderr)
        return 1
    print(json.dumps(result, indent=2))
    return 1 if result["missing_content"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
