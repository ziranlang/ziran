#!/usr/bin/env python3
"""Read Tao v3 application identity, metadata and embedded assets."""
from dataclasses import dataclass
import struct
from pathlib import Path
from typing import Dict, List, Tuple

MAX_BUNDLE = 512 * 1024
META = 0x0E
ASSET = 0x0F
APP_ID = 0x0B
END = 0xFF
FORMATS = {1: "png", 2: "jpg", 3: "webp"}
ASSET_KINDS = {1: "icon", 2: "social"}


class BundleError(Exception):
    pass


@dataclass(frozen=True)
class Asset:
    kind: str
    format: str
    data: bytes

    @property
    def filename(self) -> str:
        return f"{self.kind}.{self.format}"


@dataclass(frozen=True)
class BundleInfo:
    path: Path
    app_id: str
    metadata: Dict[str, str]
    assets: List[Asset]

    def require(self, key: str) -> str:
        value = self.metadata.get(key, "")
        if not value:
            raise BundleError(f"missing required metadata: {key}")
        return value


def _string(data: bytes, pos: int) -> Tuple[str, int]:
    if pos + 2 > len(data):
        raise BundleError("truncated string")
    length = struct.unpack_from("<H", data, pos)[0]
    pos += 2
    if pos + length > len(data):
        raise BundleError("truncated string")
    try:
        return data[pos:pos + length].decode("utf-8"), pos + length
    except UnicodeDecodeError as error:
        raise BundleError("invalid UTF-8 metadata") from error


def parse_bundle(path: Path) -> BundleInfo:
    try:
        data = path.read_bytes()
    except OSError as error:
        raise BundleError(f"cannot read {path}: {error}") from error
    if len(data) > MAX_BUNDLE:
        raise BundleError(f"bundle exceeds {MAX_BUNDLE} byte Tao limit")
    if len(data) < 8 or data[:4] != b"TAO1" or data[4] != 3:
        raise BundleError("expected a Tao version 3 bundle")
    app_id = None
    metadata: Dict[str, str] = {}
    assets: List[Asset] = []
    pos = 8
    while pos < len(data):
        tag = data[pos]
        pos += 1
        if tag == END:
            break
        if tag == APP_ID:
            app_id, pos = _string(data, pos)
            continue
        if tag == META:
            if pos >= len(data):
                raise BundleError("truncated metadata")
            count = data[pos]
            pos += 1
            for _ in range(count):
                if pos >= len(data):
                    raise BundleError("truncated metadata key")
                key_length = data[pos]
                pos += 1
                raw_key = data[pos:pos + key_length]
                pos += key_length
                if pos >= len(data):
                    raise BundleError("truncated metadata value")
                value_length = data[pos]
                pos += 1
                raw_value = data[pos:pos + value_length]
                pos += value_length
                try:
                    key = raw_key.decode("utf-8")
                    value = raw_value.decode("utf-8")
                except UnicodeDecodeError as error:
                    raise BundleError("invalid UTF-8 metadata") from error
                if not key or key in metadata:
                    raise BundleError("invalid or duplicate metadata key")
                metadata[key] = value
            continue
        if tag == ASSET:
            if pos + 6 > len(data):
                raise BundleError("truncated asset header")
            kind = ASSET_KINDS.get(data[pos])
            extension = FORMATS.get(data[pos + 1])
            length = struct.unpack_from("<I", data, pos + 2)[0]
            pos += 6
            if not kind or not extension or not length or length > 192 * 1024:
                raise BundleError("invalid embedded asset")
            if pos + length > len(data):
                raise BundleError("truncated asset")
            if any(item.kind == kind for item in assets):
                raise BundleError(f"duplicate embedded {kind}")
            assets.append(Asset(kind, extension, data[pos:pos + length]))
            pos += length
            continue
        # Packaging data is a prefix. Body records are intentionally left to
        # the native/shared readers, which validate the complete UI image.
        break
    if app_id is None:
        raise BundleError("bundle has no application ID")
    metadata_id = metadata.get("id")
    if metadata_id and metadata_id != app_id:
        raise BundleError("metadata id conflicts with bundle APP_ID")
    if app_id in (".", "..") or not app_id or app_id.startswith("/") or app_id.endswith("/"):
        raise BundleError("invalid application ID")
    for segment in app_id.split("/"):
        if not segment or segment in (".", "..") or any(c in segment for c in "\x00 /"):
            raise BundleError("invalid application ID segment")
    return BundleInfo(path, app_id, metadata, assets)
