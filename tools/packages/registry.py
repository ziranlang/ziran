"""Gitea client for Ziran ZX packages.

Packages publish under owner/package with the module repository's full
commit as the version, optionally qualified with the toolchain commit that
produced the build: "<commit>+<build>".  The qualified form is one immutable
build of one module version; a new toolchain publishes a new build of the
same version without new module commits.  Commit-addressed generic files are
immutable: the server refuses a repeated filename (HTTP 409), so a retry
reads the stored bytes and accepts them only when they are identical.

Each owner has an immutable latest index in the Generic registry. A
single numbered generation records exact manifest digests and, for
build-qualified publications, the toolchain build for every latest
package. A cohort adds one whole generation after every artifact is
verified.
"""

import hashlib
import http.client
import json
import os
import re
import time
import urllib.error
import urllib.parse
import urllib.request


DEFAULT_REGISTRY = "https://git.waozi.xyz"
INDEX_PACKAGE = "zx-index"
INDEX_FILE = "latest.json"
INDEX_MAX_GENERATION = 2**32 - 1
PACKAGE_SLUG = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]*")
COMMIT = re.compile(r"[0-9a-f]{40}")
SHA256 = re.compile(r"[0-9a-f]{64}")
TRANSIENT_HTTP_ERRORS = {408, 429, 500, 502, 503, 504, 520, 521, 522, 523, 524, 525, 526, 527}
# Seconds between the tries of one request. A busy registry can need minutes.
RETRY_DELAYS = (2, 5, 15, 40, 60)
USER_AGENT = (
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko)"
    " Chrome/131.0 Safari/537.36"
)


class RegistryError(Exception):
    """A registry request failed, or returned unexpected content."""

    def __init__(self, message, status=None, retryable=False):
        super().__init__(message)
        self.status = status
        self.retryable = retryable


def direct_address(url):
    """Where requests for the registry URL go: to URL, or straight to its server.

    A build on the server of the default registry sets ZIRAN_REGISTRY_DIRECT to the local
    address, so its files do not travel out to the proxy and back. Only an address of the
    same computer is accepted, because requests carry the registry token.
    """
    direct = os.environ.get("ZIRAN_REGISTRY_DIRECT")
    if not direct or url != DEFAULT_REGISTRY:
        return url
    if not re.fullmatch(r"http://127\.0\.0\.1:[0-9]{1,5}", direct):
        raise RegistryError("ZIRAN_REGISTRY_DIRECT must be http://127.0.0.1:PORT, not %s" % direct)
    return direct


class Registry:
    def __init__(self, url=None, token=None, timeout=60):
        self.url = (url or os.environ.get("ZIRAN_REGISTRY") or DEFAULT_REGISTRY).rstrip("/")
        if not self.url.startswith(("http://", "https://")):
            raise RegistryError("registry must be an http(s) URL: %s" % self.url)
        self.address = direct_address(self.url)
        explicit = token is not None
        if token is None:
            token = os.environ.get("ZIRAN_GITEA_TOKEN") or None
        if token is None:
            token = self._read_configured_token()
        if token and not explicit and self.url != DEFAULT_REGISTRY:
            # Configured credentials stay on the default registry; only an
            # explicit token is a deliberate choice for another host.
            token = None
        self.token = token
        self.timeout = timeout
        self._latest_indexes = {}

    @staticmethod
    def configured_token_path():
        """The standard credential file, honoring XDG_CONFIG_HOME."""
        base = os.environ.get("XDG_CONFIG_HOME")
        if not base:
            base = os.path.join(os.path.expanduser("~"), ".config")
        return os.path.join(base, "ziran", "package-token")

    @classmethod
    def _read_configured_token(cls):
        """The configured registry token, or None when no file exists.

        A file that exists but cannot be read is a hard error; the token
        itself never appears in any message or header diagnostic.
        """
        path = cls.configured_token_path()
        if not os.path.lexists(path):
            return None
        try:
            with open(path, "r", encoding="utf-8") as handle:
                token = handle.read().strip()
        except OSError as error:
            raise RegistryError(
                "%s exists but cannot be read (%s)" % (path, error.strerror or error)
            )
        except UnicodeDecodeError:
            raise RegistryError("%s is not UTF-8 text" % path)
        return token or None

    # ---- paths ---------------------------------------------------------

    @staticmethod
    def encode(segment):
        return urllib.parse.quote(segment, safe="")

    def version_path(self, owner, package, version, filename=None):
        path = "/api/packages/%s/generic/%s/%s" % (
            self.encode(owner),
            self.encode(package),
            self.encode(version),
        )
        if filename is not None:
            path += "/" + self.encode(filename)
        return path

    # ---- requests ------------------------------------------------------

    def _open(self, request):
        try:
            return urllib.request.urlopen(request, timeout=self.timeout)
        except urllib.error.HTTPError as error:
            error.close()
            raise RegistryError(
                "%s failed: HTTP %s" % (request.full_url, error.code),
                status=error.code,
                retryable=error.code in TRANSIENT_HTTP_ERRORS,
            ) from error
        except urllib.error.URLError as error:
            raise RegistryError(
                "%s failed: %s" % (request.full_url, error.reason),
                retryable=isinstance(error.reason, (TimeoutError, ConnectionError)),
            ) from error
        except (TimeoutError, ConnectionError) as error:
            raise RegistryError("%s failed: %s" % (request.full_url, error), retryable=True) from error

    def _request(self, method, path, data=None, headers=None):
        headers = dict(headers or {})
        # The registry host's WAF rejects non-browser user agents outright.
        headers.setdefault("User-Agent", USER_AGENT)
        if self.token:
            headers["Authorization"] = "token " + self.token
        request = urllib.request.Request(self.address + path, data=data, method=method)
        for key, value in headers.items():
            request.add_header(key, value)
        return self._open(request)

    def _read(self, path):
        """Retry transient failures while reading the same URL."""
        for delay in (*RETRY_DELAYS, None):
            try:
                with self._request("GET", path) as response:
                    return response.read()
            except RegistryError as error:
                if not error.retryable or delay is None:
                    raise
            except (TimeoutError, ConnectionError, http.client.IncompleteRead) as error:
                if delay is None:
                    raise RegistryError("%s failed: %s" % (self.url + path, error)) from error
            time.sleep(delay)

    # ---- immutable commit-addressed files ------------------------------

    def get_file(self, owner, package, version, filename, fresh=False):
        """Return the stored bytes, or None when the file does not exist.

        The proxy before the registry remembers a missing file for some minutes. FRESH
        asks the registry itself, for a file that can have arrived just now.
        """
        path = self.version_path(owner, package, version, filename)
        if fresh:
            path += "?fresh=%d" % time.time_ns()
        try:
            return self._read(path)
        except RegistryError as error:
            if error.status == 404:
                return None
            raise

    def put_file(self, owner, package, version, filename, data):
        """Create or verify one immutable package file.

        After a duplicate or uncertain response, read back the stored bytes.
        Retry a transient failure only when the file is still absent.
        """
        path = self.version_path(owner, package, version, filename)
        headers = {"Content-Type": "application/octet-stream"}
        for delay in (*RETRY_DELAYS, None):
            try:
                with self._request("PUT", path, data=data, headers=headers) as response:
                    response.read()
                return True
            except RegistryError as error:
                if error.status != 409 and not error.retryable:
                    raise
                failure = error
            except (TimeoutError, ConnectionError, http.client.IncompleteRead) as error:
                failure = RegistryError("%s failed: %s" % (self.url + path, error))

            existing = self.get_file(owner, package, version, filename, fresh=True)
            if existing is not None:
                if existing == data:
                    return False
                raise RegistryError(
                    "%s already holds different bytes at %s" % (owner + "/" + package, path)
                )
            if failure.status == 409:
                raise RegistryError("upload did not persist: %s" % path)
            if delay is None:
                raise failure
            time.sleep(delay)

    def manifest_bytes(self, owner, package, version):
        data = self.get_file(owner, package, version, "manifest.json")
        if data is None:
            raise RegistryError("no manifest published: %s/%s@%s" % (owner, package, version))
        return data

    # ---- immutable latest index ----------------------------------------

    def _index_generation(self, owner, generation):
        raw = self.get_file(owner, INDEX_PACKAGE, str(generation), INDEX_FILE)
        if raw is None:
            return None
        try:
            index = json.loads(raw)
        except (UnicodeDecodeError, ValueError) as error:
            raise RegistryError("invalid latest index for %s generation %d" % (owner, generation)) from error
        if (
            not isinstance(index, dict)
            or type(index.get("format")) is not int
            or index["format"] != 1
            or type(index.get("generation")) is not int
            or index["generation"] != generation
            or not isinstance(index.get("packages"), dict)
        ):
            raise RegistryError("malformed latest index for %s generation %d" % (owner, generation))
        for name, row in index["packages"].items():
            build = row.get("build") if isinstance(row, dict) else None
            if (
                not PACKAGE_SLUG.fullmatch(name)
                or name.lower() == INDEX_PACKAGE
                or not isinstance(row, dict)
                or not isinstance(row.get("commit"), str)
                or not COMMIT.fullmatch(row["commit"])
                or build is not None
                and (not isinstance(build, str) or not COMMIT.fullmatch(build))
                or not isinstance(row.get("manifest_sha256"), str)
                or not SHA256.fullmatch(row["manifest_sha256"])
            ):
                raise RegistryError("malformed latest index package %s/%s" % (owner, name))
        return index

    def read_latest_index(self, owner):
        """Read the highest complete generation in the contiguous immutable index."""
        latest = self._index_generation(owner, 1)
        if latest is None:
            return {"format": 1, "generation": 0, "packages": {}}
        upper = 2
        while True:
            candidate = self._index_generation(owner, upper)
            if candidate is None:
                break
            latest = candidate
            if upper == INDEX_MAX_GENERATION:
                return latest
            upper = min(upper * 2, INDEX_MAX_GENERATION)
        while latest["generation"] + 1 < upper:
            middle = (latest["generation"] + upper) // 2
            candidate = self._index_generation(owner, middle)
            if candidate is None:
                upper = middle
            else:
                latest = candidate
        return latest

    @staticmethod
    def row_version(row):
        """The published version an index row names: commit or commit+build."""
        build = row.get("build")
        return row["commit"] if build is None else "%s+%s" % (row["commit"], build)

    def pinned_manifest_bytes(self, owner, package, row):
        """Read immutable bytes and verify an exact index entry."""
        commit = row["commit"]
        build = row.get("build")
        version = self.row_version(row)
        data = self.manifest_bytes(owner, package, version)
        if hashlib.sha256(data).hexdigest() != row["manifest_sha256"]:
            raise RegistryError("latest manifest hash mismatch for %s/%s@%s" % (owner, package, version))
        manifest = self.parse_manifest(data, owner + "/" + package)
        if manifest.get("commit") != commit:
            raise RegistryError("latest manifest commit mismatch for %s/%s@%s" % (owner, package, version))
        if build is not None:
            toolchain = manifest.get("toolchain")
            if not isinstance(toolchain, dict) or toolchain.get("commit") != build:
                raise RegistryError("latest manifest build mismatch for %s/%s@%s" % (owner, package, version))
        return data

    def latest_row(self, owner, package):
        """The latest index row for one package, or None when unpublished."""
        index = self._latest_indexes.get(owner)
        if index is None:
            index = self._latest_indexes.setdefault(owner, self.read_latest_index(owner))
        return index["packages"].get(package)

    def latest_manifest_bytes(self, owner, package):
        """Resolve a manifest against this command's snapshot for the owner."""
        row = self.latest_row(owner, package)
        return None if row is None else self.pinned_manifest_bytes(owner, package, row)

    def put_latest_manifests(self, owner, manifests, validate_previous, *,
                             validate_snapshot=None, retire=()):
        """Update one owner's latest index without altering immutable versions."""
        updates = {}
        for package, data in manifests.items():
            if not PACKAGE_SLUG.fullmatch(package) or package.lower() == INDEX_PACKAGE:
                raise RegistryError("invalid package name for the latest index: %s" % package)
            manifest = self.parse_manifest(data, owner + "/" + package)
            commit = manifest.get("commit")
            if not isinstance(commit, str) or not COMMIT.fullmatch(commit):
                raise RegistryError("latest manifest must name a full commit for %s/%s" % (owner, package))
            toolchain = manifest.get("toolchain")
            build = toolchain.get("commit") if isinstance(toolchain, dict) else None
            if not isinstance(build, str) or not COMMIT.fullmatch(build):
                raise RegistryError(
                    "latest manifest must name a full toolchain build for %s/%s" % (owner, package)
                )
            updates[package] = {
                "commit": commit,
                "build": build,
                "manifest_sha256": hashlib.sha256(data).hexdigest(),
            }

        retired = set(retire)
        for package in sorted(retired):
            if not PACKAGE_SLUG.fullmatch(package) or package.lower() == INDEX_PACKAGE:
                raise RegistryError("invalid package name for the latest index: %s" % package)
            if package in updates:
                raise RegistryError("cannot publish and retire %s/%s together" % (owner, package))

        for _ in range(5):
            current = self.read_latest_index(owner)
            if validate_snapshot is not None:
                validate_snapshot(current)
            rows = current["packages"].copy()
            moved = set()
            for package, pointer in updates.items():
                previous = rows.get(package)
                if previous == pointer:
                    continue
                if previous is not None:
                    validate_previous(package, self.pinned_manifest_bytes(owner, package, previous))
                rows[package] = pointer
                moved.add(package)
            for package in retired & rows.keys():
                del rows[package]
                moved.add(package)
            if not moved:
                self._latest_indexes[owner] = current
                return moved
            generation = current["generation"] + 1
            if generation > INDEX_MAX_GENERATION:
                raise RegistryError("latest index generations exhausted for %s" % owner)
            index = {"format": 1, "generation": generation, "packages": rows}
            data = (json.dumps(index, sort_keys=True, separators=(",", ":")) + "\n").encode("utf-8")
            path = self.version_path(owner, INDEX_PACKAGE, str(generation), INDEX_FILE)
            try:
                with self._request("PUT", path, data, {"Content-Type": "application/octet-stream"}) as response:
                    response.read()
            except RegistryError as error:
                if error.status != 409 and not error.retryable:
                    raise
                # An uncertain response might have committed this exact generation.
                written = self._index_generation(owner, generation)
                if written == index:
                    self._latest_indexes[owner] = written
                    return moved
                if written is None:
                    raise
                # A completed competing generation is the only reason to try another PUT.
                continue
            except (TimeoutError, ConnectionError, http.client.IncompleteRead) as error:
                written = self._index_generation(owner, generation)
                if written == index:
                    self._latest_indexes[owner] = written
                    return moved
                raise RegistryError("could not verify latest index generation %d for %s" % (generation, owner)) from error
            written = self._index_generation(owner, generation)
            if written != index:
                raise RegistryError("latest index generation %d for %s did not persist" % (generation, owner))
            self._latest_indexes[owner] = written
            return moved
        raise RegistryError("concurrent publications kept moving the latest index for %s" % owner)

    def put_latest_manifest(self, owner, package, data, validate_previous):
        return bool(self.put_latest_manifests(
            owner, {package: data}, lambda _package, previous: validate_previous(previous)
        ))

    # ---- helpers -------------------------------------------------------

    @staticmethod
    def split_name(name):
        owner, _, package = name.partition("/")
        if not owner or not package or "/" in package:
            raise RegistryError("package names are owner/package: %s" % name)
        return owner, package

    @staticmethod
    def parse_manifest(data, expected_name=None):
        try:
            manifest = json.loads(data.decode("utf-8"))
        except (UnicodeDecodeError, ValueError) as error:
            raise RegistryError("manifest.json is not valid JSON: %s" % error)
        if not isinstance(manifest, dict) or manifest.get("format") != 1:
            raise RegistryError("unsupported manifest format")
        if expected_name is not None and manifest.get("name") != expected_name:
            raise RegistryError(
                "manifest names another package: %s != %s"
                % (manifest.get("name"), expected_name)
            )
        return manifest
