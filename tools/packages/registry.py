"""Gitea client for Tao ZX packages.

Packages publish under owner/package with the module repository's full
commit as the version.  Commit-addressed generic files are immutable: the
server refuses a repeated filename (HTTP 409), so a retry reads the stored
bytes and accepts them only when they are identical.

The latest pointer is not a generic file.  It lives as latest.json on the
module repository's dedicated zx-packages branch and is written through
the repository contents API, so each publication is one atomic server-side
Git commit guarded by the recorded blob sha.  Concurrent publishers either
write the same manifest or fail cleanly; the previous pointer is never
deleted or overwritten blindly, and a failed publication leaves it intact.
"""

import base64
import http.client
import json
import os
import time
import urllib.error
import urllib.parse
import urllib.request


DEFAULT_REGISTRY = "https://git.waozi.xyz"
LATEST_BRANCH = "zx-packages"
LATEST_FILE = "latest.json"
TRANSIENT_HTTP_ERRORS = {408, 429, 500, 502, 503, 504, 520, 521, 522, 523, 524, 525, 526, 527}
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


class Registry:
    def __init__(self, url=None, token=None, timeout=60):
        self.url = (url or os.environ.get("ZIRAN_REGISTRY") or DEFAULT_REGISTRY).rstrip("/")
        if not self.url.startswith(("http://", "https://")):
            raise RegistryError("registry must be an http(s) URL: %s" % self.url)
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

    def branch_path(self, owner, package):
        return "/api/v1/repos/%s/%s/branches/%s" % (
            self.encode(owner),
            self.encode(package),
            LATEST_BRANCH,
        )

    def contents_path(self, owner, package):
        return "/api/v1/repos/%s/%s/contents/%s" % (
            self.encode(owner),
            self.encode(package),
            LATEST_FILE,
        )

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
        request = urllib.request.Request(self.url + path, data=data, method=method)
        for key, value in headers.items():
            request.add_header(key, value)
        return self._open(request)

    def _read(self, path):
        """Retry transient failures while reading the same URL."""
        for attempt in range(3):
            try:
                with self._request("GET", path) as response:
                    return response.read()
            except RegistryError as error:
                if not error.retryable or attempt == 2:
                    raise
            except (TimeoutError, ConnectionError, http.client.IncompleteRead) as error:
                if attempt == 2:
                    raise RegistryError("%s failed: %s" % (self.url + path, error)) from error
            time.sleep(2 ** attempt)

    def _json_request(self, method, path, payload):
        headers = {"Content-Type": "application/json"}
        try:
            with self._request(method, path, data=json.dumps(payload).encode("utf-8"), headers=headers) as response:
                body = response.read()
        except (TimeoutError, ConnectionError, http.client.IncompleteRead) as error:
            raise RegistryError("%s failed: %s" % (self.url + path, error), retryable=True) from error
        try:
            return json.loads(body.decode("utf-8"))
        except ValueError:
            return {}

    # ---- immutable commit-addressed files ------------------------------

    def get_file(self, owner, package, version, filename):
        """Return the stored bytes, or None when the file does not exist."""
        path = self.version_path(owner, package, version, filename)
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
        for attempt in range(3):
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

            existing = self.get_file(owner, package, version, filename)
            if existing is not None:
                if existing == data:
                    return False
                raise RegistryError(
                    "%s already holds different bytes at %s" % (owner + "/" + package, path)
                )
            if failure.status == 409:
                raise RegistryError("upload did not persist: %s" % path)
            if attempt == 2:
                raise failure
            time.sleep(2 ** attempt)

    def manifest_bytes(self, owner, package, version):
        data = self.get_file(owner, package, version, "manifest.json")
        if data is None:
            raise RegistryError("no manifest published: %s/%s@%s" % (owner, package, version))
        return data

    # ---- atomic latest pointer on the zx-packages branch ----------------

    def _contents(self, owner, package):
        """The recorded latest.json file, or None when it does not exist."""
        path = self.contents_path(owner, package) + "?ref=" + self.encode(LATEST_BRANCH)
        try:
            record = json.loads(self._read(path).decode("utf-8"))
        except RegistryError as error:
            if error.status == 404:
                return None
            raise
        except ValueError as error:
            raise RegistryError("latest.json contents record is not JSON: %s" % error)
        if (
            record.get("type") != "file"
            or not isinstance(record.get("content"), str)
            or not isinstance(record.get("sha"), str)
            or not record["sha"]
        ):
            raise RegistryError("latest.json contents record is malformed")
        return record

    @staticmethod
    def _decode(record):
        return base64.b64decode("".join(record["content"].split()))

    def _ensure_latest_branch(self, owner, package):
        """Create the pointer branch off master once; races are harmless."""
        try:
            self._read(self.branch_path(owner, package))
            return
        except RegistryError as error:
            if error.status != 404:
                raise
        payload = {
            "new_branch_name": LATEST_BRANCH,
            "old_ref_name": "master",
        }
        try:
            self._json_request(
                "POST",
                "/api/v1/repos/%s/%s/branches" % (self.encode(owner), self.encode(package)),
                payload,
            )
        except RegistryError as error:
            if error.status == 409:
                return
            if not error.retryable:
                raise
            try:
                self._read(self.branch_path(owner, package))
            except RegistryError as read_error:
                if read_error.status != 404:
                    raise
                raise error from None

    def latest_manifest_bytes(self, owner, package):
        """The latest manifest bytes from the pointer branch, or None."""
        record = self._contents(owner, package)
        if record is None:
            return None
        return self._decode(record)

    def put_latest_manifest(self, owner, package, data, validate_previous):
        """Move the latest pointer with one atomic contents commit.

        Called only after every commit-addressed file uploaded and verified.
        The blob sha precondition makes concurrent publications safe: the
        writer of identical bytes wins, anything else fails without
        touching the previous pointer.
        """
        self._ensure_latest_branch(owner, package)
        encoded = base64.b64encode(data).decode("ascii")
        payload = {
            "branch": LATEST_BRANCH,
            "content": encoded,
            "message": "publish latest package manifest",
        }
        existing = self._contents(owner, package)
        if existing is not None:
            previous = self._decode(existing)
            if previous == data:
                return False
            validate_previous(previous)
            payload["sha"] = existing["sha"]
        try:
            self._json_request("PUT", self.contents_path(owner, package), payload)
        except RegistryError as error:
            # A lost response may have committed the pointer. Observe it
            # before classifying the error, without sending another write.
            # The live contents API rejects a stale blob sha with 422.
            if error.status != 422 and not error.retryable:
                raise
            current = self._contents(owner, package)
            if current is not None and self._decode(current) == data:
                return False
            if error.status != 422:
                raise
            raise RegistryError(
                "%s/%s: another publication moved the latest pointer concurrently;"
                " refresh the registry state before retrying" % (owner, package)
            )
        written = self._contents(owner, package)
        if written is None or self._decode(written) != data:
            raise RegistryError(
                "%s/%s: the latest pointer commit did not persist the new manifest"
                % (owner, package)
            )
        return True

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
