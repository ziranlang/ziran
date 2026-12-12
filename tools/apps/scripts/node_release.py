"""Sign and import a node app's single-module Mesh release-v2 packet.

The caller supplies the app's ledger and exact publisher pins. Registration
and any product gate belong to the caller and must be in place before import
into a served store.
"""

import fcntl
from hashlib import file_digest, sha256
import json
import os
from pathlib import Path
import re
import tempfile

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey


# Mesh's release-v2 runtime tag is a wire identifier. The executable format
# and revision are those in src/zx/image.h, while host_api comes from the app.
RUNTIME = "kryon-app-v1"
SIGNING_DOMAIN = "mesh-zib-release-v2"
LEGACY_SIGNING_DOMAIN = "daochi-zib-release-v2"
ZX_REVISION = 2
ZX_HEADER = b"ZX02" + ZX_REVISION.to_bytes(4, "little")
METADATA_LIMIT = 65536
MAX_NUMBER = 2**31 - 1
IDENTIFIER = re.compile(r"[a-z0-9][a-z0-9_.-]{0,62}")
NODE_ID = re.compile(r"[a-z][a-z0-9]*(?:-[a-z0-9]+)*(?:\.[a-z][a-z0-9]*(?:-[a-z0-9]+)*){2,4}")
VERSION = re.compile(r"(?:0|[1-9][0-9]{0,8})(?:\.(?:0|[1-9][0-9]{0,8})){2}")
HASH = re.compile(r"[0-9a-f]{64}")
SIGNATURE = re.compile(r"[0-9a-f]{128}")
RELEASE_FIELDS = ("app_id", "sequence", "version", "runtime", "host_api",
                  "module_api", "data_schema", "key_id")
ARTIFACT_FIELDS = ("variant", "sha256", "size")


def _matches(pattern, value):
    return isinstance(value, str) and pattern.fullmatch(value) is not None


def _integer(value, minimum, maximum):
    return type(value) is int and minimum <= value <= maximum


def _node_id(app_id):
    return _matches(IDENTIFIER, app_id) and _matches(NODE_ID, app_id)


def signing_message(value, *, domain=SIGNING_DOMAIN):
    """Return the canonical signed bytes documented by modules/mesh/release.md."""
    lines = [domain, *(str(value[field]) for field in RELEASE_FIELDS),
             str(len(value["artifacts"]))]
    for artifact in value["artifacts"]:
        lines.extend(str(artifact[field]) for field in ARTIFACT_FIELDS)
    lines.append(str(len(value["dependencies"])))
    for dependency in value["dependencies"]:
        lines.extend(str(dependency[field]) for field in ("app_id", "version", "sha256", "size"))
    return ("\n".join(lines) + "\n").encode("ascii")


def _publisher_key(value, app_id, publishers):
    """Validate the descriptor and find its exact app and key pin."""
    fields = {*RELEASE_FIELDS, "signature", "artifacts", "dependencies"}
    if (not _node_id(app_id) or not isinstance(value, dict) or set(value) - {"channel"} != fields
            or value["app_id"] != app_id or value["runtime"] != RUNTIME
            or value.get("channel", "beta") != "beta"):
        raise ValueError("invalid node release identity or fields")
    if (not _matches(VERSION, value["version"]) or not _integer(value["sequence"], 1, MAX_NUMBER)
            or not _integer(value["host_api"], 1, 65535)
            or not _integer(value["module_api"], 1, 65535)
            or not _integer(value["data_schema"], 0, 65535)):
        raise ValueError("invalid release version, sequence or API")
    artifacts = value["artifacts"]
    if not isinstance(artifacts, list) or len(artifacts) != 1 or value["dependencies"] != []:
        raise ValueError("node release must have one module and no dependencies")
    artifact = artifacts[0]
    if (not isinstance(artifact, dict) or set(artifact) != set(ARTIFACT_FIELDS)
            or artifact["variant"] != "module" or not _matches(HASH, artifact["sha256"])
            or not _integer(artifact["size"], len(ZX_HEADER), MAX_NUMBER)):
        raise ValueError("invalid module artifact")
    key_id = value["key_id"]
    if not _matches(IDENTIFIER, key_id) or not _matches(SIGNATURE, value["signature"]):
        raise ValueError("invalid publisher key ID or signature")
    pin = next((pin for pin in publishers if pin.get("key_id") == key_id
                and isinstance(pin.get("node_app_ids"), list) and app_id in pin["node_app_ids"]), None)
    if pin is None or not _matches(HASH, pin.get("public_key")):
        raise ValueError("publisher is not trusted for this node app")
    return Ed25519PublicKey.from_public_bytes(bytes.fromhex(pin["public_key"]))


def _verify_signature(value, key, domain):
    try:
        key.verify(bytes.fromhex(value["signature"]), signing_message(value, domain=domain))
    except InvalidSignature as error:
        raise ValueError("release signature rejected") from error


def validate_release(value, app_id, publishers):
    """New packets always use the current Mesh signing domain."""
    key = _publisher_key(value, app_id, publishers)
    _verify_signature(value, key, SIGNING_DOMAIN)


def node_app_release(name, key, key_id, beta=False, *, ledger_path, bundle_directory, publishers=()):
    """Sign the current compiler's NAME.zx using the node_apps ledger entry."""
    ledger = json.loads(ledger_path.read_text(encoding="utf-8"), object_pairs_hook=_unique_fields)
    component = ledger.get("node_apps", {}).get(name, {})
    app_id = component.get("id")
    if not _node_id(app_id) or app_id.rsplit(".", 1)[1] != name:
        raise ValueError(f"{name} is not an app in the ledger")
    revision = component.get("zx_revision", ledger.get("zx_revision"))
    if type(revision) is not int or revision != ZX_REVISION:
        raise ValueError(f"{name} ledger must name ZX revision {ZX_REVISION}")
    bundle = bundle_directory / f"{name}.zx"
    with bundle.open("rb") as source:
        size = os.fstat(source.fileno()).st_size
        if not _integer(size, len(ZX_HEADER), MAX_NUMBER):
            raise ValueError(f"invalid portable executable size: {bundle}")
        data = source.read(size + 1)
    if len(data) != size or not data.startswith(ZX_HEADER):
        raise ValueError(f"{bundle} is not a ZX02 revision {revision} image")
    value = dict(app_id=app_id, sequence=component["sequence"], version=component["version"],
                 runtime=RUNTIME, host_api=component.get("host_api", ledger.get("host_api")),
                 module_api=ledger.get("module_api"), data_schema=0, key_id=key_id,
                 artifacts=[dict(variant="module", sha256=sha256(data).hexdigest(), size=size)],
                 dependencies=[])
    if beta or component.get("beta") is True:
        value["channel"] = "beta"
    value["signature"] = key.sign(signing_message(value)).hex()
    validate_release(value, app_id, publishers)
    return value, data


def _unique_fields(pairs):
    fields = dict(pairs)
    if len(fields) != len(pairs):
        raise ValueError("duplicate release field")
    return fields


def _decode_release(encoded):
    # Wire fields are ASCII, and the Mesh scanner selects literal field names.
    if (not isinstance(encoded, bytes) or len(encoded) > METADATA_LIMIT
            or not encoded.startswith(b"{") or b"\\" in encoded):
        raise ValueError("invalid or oversized release metadata")
    return json.loads(encoded.decode("ascii"), object_pairs_hook=_unique_fields)


def _read_release(path):
    with path.open("rb") as source:
        return _decode_release(source.read(METADATA_LIMIT + 1))


def _sync_directory(path):
    directory = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(directory)
    finally:
        os.close(directory)


def atomic_write(path, data):
    """Replace a store member and persist its directory entry."""
    descriptor, name = tempfile.mkstemp(prefix=".node-release-", dir=path.parent)
    try:
        with os.fdopen(descriptor, "wb") as output:
            output.write(data)
            output.flush()
            os.fsync(output.fileno())
        os.replace(name, path)
        _sync_directory(path.parent)
    finally:
        Path(name).unlink(missing_ok=True)


def _archived_image(directory, artifact):
    """Identify an existing loader by its header, including the old ZX family."""
    for suffix in (".zx", ".zib"):
        path = directory / (artifact["sha256"] + suffix)
        if path.is_symlink() or not path.is_file() or path.stat().st_size != artifact["size"]:
            continue
        with path.open("rb") as source:
            header = source.read(len(ZX_HEADER))
        if len(header) != len(ZX_HEADER):
            continue
        if suffix == ".zib":
            if header.startswith(b"ZIB\0"):
                return header[:4]
        elif header == ZX_HEADER:
            return header
        elif header.startswith(b"ZX\0\0") and int.from_bytes(header[4:], "little") > 0:
            return header
    raise ValueError("missing or unrecognized archived module")


def _history(directory, value, publishers):
    releases = [(value, ZX_HEADER)]
    for path in directory.glob("release-*.json"):
        if path.is_symlink() or not path.is_file():
            continue
        try:
            archived = _read_release(path)
            key = _publisher_key(archived, value["app_id"], publishers)
            sequence = archived["sequence"]
            if sequence >= value["sequence"] or path.name != f"release-{sequence}.json":
                continue
            image = _archived_image(directory, archived["artifacts"][0])
            domain = SIGNING_DOMAIN if image == ZX_HEADER else LEGACY_SIGNING_DOMAIN
            _verify_signature(archived, key, domain)
        except ValueError:
            continue
        releases.append((archived, image))

    # Keep the newest release per loader and interface before filling to ten.
    releases.sort(key=lambda item: item[0]["sequence"], reverse=True)
    retained = []
    groups = set()
    for release, image in releases:
        group = (image, release["host_api"], release["module_api"])
        if group not in groups:
            retained.append(release)
            groups.add(group)
        if len(retained) > 64:
            raise ValueError("too many compatible release groups for Mesh history")
    for release, _ in releases:
        if len(retained) >= 10:
            break
        if release not in retained:
            retained.append(release)
    retained.sort(key=lambda item: item["sequence"], reverse=True)
    return (json.dumps({"versions": retained}, separators=(",", ":")) + "\n").encode("ascii")


def import_node_app(entries, store, publishers, app_id):
    """Verify a complete packet, then merge it under the app's publication lock."""
    prefix = f"{app_id}/"
    encoded = entries.get(prefix + "latest-v2.json")
    value = _decode_release(encoded)
    validate_release(value, app_id, publishers)
    artifact = value["artifacts"][0]
    payload_name = artifact["sha256"] + ".zx"
    lookup_name = payload_name + ".release-v2.json"
    archive_name = f"release-{value['sequence']}.json"
    receipts = ("latest-v2.json", lookup_name, archive_name)
    if (set(entries) != {prefix + name for name in (*receipts, payload_name)}
            or any(entries[prefix + name] != encoded for name in receipts)):
        raise ValueError("release packet members or receipts do not match")
    data = entries[prefix + payload_name]
    if (not isinstance(data, bytes) or len(data) != artifact["size"]
            or not data.startswith(ZX_HEADER) or sha256(data).hexdigest() != artifact["sha256"]):
        raise ValueError("module payload does not match its signed release or current ZX header")

    directory = store / app_id
    if directory.is_symlink():
        raise ValueError("app namespace must not be a symlink")
    directory.mkdir(parents=True, exist_ok=True, mode=0o700)
    _sync_directory(store)
    lock_path = directory / ".publish.lock"
    with os.fdopen(os.open(lock_path, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600), "r+b") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        latest = directory / "latest-v2.json"
        payload = directory / payload_name
        archive = directory / archive_name
        lookup = directory / lookup_name
        history = directory / "history-v2.json"
        for path in (latest, payload, archive, lookup, history):
            if path.is_symlink() or (path.exists() and not path.is_file()):
                raise ValueError(f"invalid store member: {path.name}")
        if latest.exists():
            previous = _read_release(latest)
            if previous != value and (value["sequence"] <= previous["sequence"]
                    or _version(value) <= _version(previous)):
                raise ValueError("changed release must advance its version and sequence")
        archived = archive.exists()
        if archived:
            with archive.open("rb") as source:
                if source.read(METADATA_LIMIT + 1) != encoded:
                    raise ValueError("release sequence is already occupied")
        retained = _history(directory, value, publishers)
        if payload.exists():
            with payload.open("rb") as source:
                if (os.fstat(source.fileno()).st_size != artifact["size"]
                        or file_digest(source, "sha256").hexdigest() != artifact["sha256"]):
                    raise ValueError("immutable payload does not match its hash")
        else:
            atomic_write(payload, data)
        atomic_write(lookup, encoded)
        if not archived:
            atomic_write(archive, encoded)
        atomic_write(history, retained)
        atomic_write(latest, encoded)


def _version(value):
    return tuple(int(component) for component in value["version"].split("."))
