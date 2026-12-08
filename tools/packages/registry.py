"""Gitea generic package registry client for Tao ZX packages.

Packages publish under owner/package with the module repository's full
commit as the version.  latest is a regular version slot whose manifest.json
is written only after the commit-addressed files are uploaded and verified,
so a failed build never moves the latest pointer.
"""

import json
import os
import urllib.error
import urllib.parse
import urllib.request


DEFAULT_REGISTRY = "https://git.waozi.xyz"


class RegistryError(Exception):
    """A registry request failed, or returned unexpected content."""

    def __init__(self, message, status=None):
        super().__init__(message)
        self.status = status


class Registry:
    def __init__(self, url=None, token=None, timeout=60):
        self.url = (url or os.environ.get("ZIRAN_REGISTRY") or DEFAULT_REGISTRY).rstrip("/")
        if not self.url.startswith(("http://", "https://")):
            raise RegistryError("registry must be an http(s) URL: %s" % self.url)
        if token is None:
            token = os.environ.get("ZIRAN_GITEA_TOKEN") or None
        self.token = token
        self.timeout = timeout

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
            raise RegistryError(
                "%s failed: HTTP %s" % (request.full_url, error.code),
                status=error.code,
            )
        except urllib.error.URLError as error:
            raise RegistryError("%s failed: %s" % (request.full_url, error.reason))

    def _request(self, method, path, data=None, headers=None):
        headers = dict(headers or {})
        if self.token:
            headers["Authorization"] = "token " + self.token
        request = urllib.request.Request(self.url + path, data=data, method=method)
        for key, value in headers.items():
            request.add_header(key, value)
        return self._open(request)

    # ---- package files -------------------------------------------------

    def get_file(self, owner, package, version, filename):
        """Return the stored bytes, or None when the file does not exist."""
        path = self.version_path(owner, package, version, filename)
        try:
            with self._request("GET", path) as response:
                return response.read()
        except RegistryError as error:
            if error.status == 404:
                return None
            raise

    def put_file(self, owner, package, version, filename, data):
        """Create or verify one package file; published bytes are immutable.

        Re-uploading identical bytes succeeds (safe retries).  Different
        bytes under the same commit-version refuse to overwrite.
        """
        path = self.version_path(owner, package, version, filename)
        existing = self.get_file(owner, package, version, filename)
        if existing is not None:
            if existing == data:
                return False
            raise RegistryError(
                "%s already holds different bytes at %s" % (owner + "/" + package, path)
            )
        headers = {"Content-Type": "application/octet-stream"}
        with self._request("PUT", path, data=data, headers=headers) as response:
            response.read()
        return True

    # ---- manifests -----------------------------------------------------

    def manifest_bytes(self, owner, package, version):
        data = self.get_file(owner, package, version, "manifest.json")
        if data is None:
            raise RegistryError("no manifest published: %s/%s@%s" % (owner, package, version))
        return data

    def latest_manifest_bytes(self, owner, package):
        """Return the latest manifest bytes, or None when none was published."""
        return self.get_file(owner, package, "latest", "manifest.json")

    def put_latest_manifest(self, owner, package, data):
        """Move the latest pointer; the slot is a pointer, not an artifact.

        Called only after every commit-addressed file uploaded and verified,
        so the manifest it writes always describes complete published
        content.  Unlike artifact files, later publications overwrite it.
        """
        path = self.version_path(owner, package, "latest", "manifest.json")
        headers = {"Content-Type": "application/octet-stream"}
        with self._request("PUT", path, data=data, headers=headers) as response:
            response.read()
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
