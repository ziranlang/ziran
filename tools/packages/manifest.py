"""zx-package.json validation and package file collection.

A ZX package manifest (zx-package.json) describes one generic module
repository: its public C and TS/TSX entry images, its peer package dependencies,
its C host provider files (optionally declared through service.json), and
its UI assets.  Building, publishing and updating share this single
validation so the commands can never disagree about a package.

Manifest schema (format 1):

    {
      "format": 1,
      "name": "ziran/text",
      "description": "UTF-8 codecs and byte-length helpers",
      "entries": {
        "utf8": {"source": "utf8.ts", "kind": "library"}
      },
      "dependencies": {"ziran/bytes": "latest"},
      "hosts": {"service": "service.json", "include": ["vendor.c"]},
      "assets": ["theme.css"]
    }

Entries may be empty only when the package ships host providers or assets;
a package must always contribute something.
"""

import glob
import hashlib
import json
import os
import posixpath
import re
import tarfile


class PackageError(Exception):
    """A package manifest or one of its referenced files is invalid."""


IMAGE_VERSION = 1
IMAGE_FORMAT = f"ZX{IMAGE_VERSION:02d}"
# Header revisions the reader accepts: 1 = untyped images, 2 = images with
# an inferred descriptor table (see zx_image_is_current in src/zx/wire.h).
IMAGE_REVISIONS = (1, 2)
# Required instruction, block and exact-text features in the current format.
IMAGE_FEATURES = 7
# Optional Parents and Lines tables, matching ZX01_OPTIONAL_FEATURES in wire.h.
IMAGE_OPTIONAL_FEATURES = 16 | 32

NAME_RE = re.compile("^[A-Za-z0-9][A-Za-z0-9._-]*/[A-Za-z0-9][A-Za-z0-9._-]*$")
ENTRY_RE = re.compile("^[A-Za-z0-9][A-Za-z0-9_-]*$")
SYMBOL_RE = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
SYSTEM_LIBRARY_RE = re.compile(r"[A-Za-z0-9_]+")
COMMIT_RE = re.compile("^[0-9a-f]{40}$")
VERSION_RE = re.compile("^[0-9a-f]{40}\\+[0-9a-f]{40}$")
SHA256_RE = re.compile("^[0-9a-f]{64}$")

# service.json keys the compiler understands.  Source-like keys are packed;
# anything unknown fails the build instead of being skipped, and a module
# can name such files explicitly in hosts.include.
SERVICE_LIST_KEYS = ("sources", "java")


def build_id(commit, toolchain_commit):
    """The immutable identity of one build: module version plus toolchain."""
    if not COMMIT_RE.match(commit) or not COMMIT_RE.match(toolchain_commit):
        raise PackageError("a build identity needs two full commits")
    return commit + "+" + toolchain_commit


def split_version(version):
    """(module commit, toolchain commit or None) for a published version.

    A bare commit names a legacy build published before build identities
    existed; it stays readable forever but never gains a build component.
    """
    if not isinstance(version, str):
        raise PackageError("not a published version: %r" % (version,))
    if VERSION_RE.match(version):
        return version[:40], version[41:]
    if COMMIT_RE.match(version):
        return version, None
    raise PackageError("not a published version: %s" % version[:12])


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def relative_path(root, text, what):
    """Validate and normalize one package-relative path."""
    if not isinstance(text, str) or not text:
        raise PackageError("%s must be a relative path" % what)
    if text.startswith("/") or chr(92) in text:
        raise PackageError("%s must use relative slash paths: %s" % (what, text))
    normal = posixpath.normpath(text)
    if normal.startswith("..") or normal == ".":
        raise PackageError("%s escapes the package: %s" % (what, text))
    return normal


def require_file(root, relpath, what):
    if not os.path.isfile(os.path.join(root, relpath)):
        raise PackageError("%s does not exist: %s" % (what, relpath))
    return relpath


def validate_image_format(package):
    if "imageFormat" in package and (
        not package.get("entries") or package["imageFormat"] != IMAGE_FORMAT
    ):
        raise PackageError(f"imageFormat requires public entries and must be {IMAGE_FORMAT}")


def validate_package(root, package):
    """Validate an already parsed manifest object against the checkout."""
    if not isinstance(package, dict):
        raise PackageError("zx-package.json must contain an object")
    if package.get("format") != 1:
        raise PackageError("unsupported zx-package.json format: %r" % package.get("format"))
    name = package.get("name")
    if not isinstance(name, str) or not NAME_RE.match(name):
        raise PackageError("package name must be owner/package: %r" % (name,))

    entries = package.get("entries", {})
    if not isinstance(entries, dict):
        raise PackageError("entries must be an object")
    validate_image_format(package)
    for key, spec in sorted(entries.items()):
        if not ENTRY_RE.match(key):
            raise PackageError("entry names use letters, digits, hyphen, underscore: %s" % key)
        if not isinstance(spec, dict):
            raise PackageError("entry %s must be an object" % key)
        source = relative_path(root, spec.get("source"), "entry %s source" % key)
        if not source.endswith((".c", ".ts", ".tsx", ".py")):
            raise PackageError("entry %s source must be .c, .ts, .tsx or .py: %s" % (key, source))
        require_file(root, source, "entry %s source" % key)
        if "capability" in spec:
            if spec["capability"] != "waltPay":
                raise PackageError("unknown entry capability: %r" % spec["capability"])
            excluded = relative_path(root, spec.get("excludedSource"), "excludedSource")
            require_file(root, excluded, "excludedSource")
        kind = spec.get("kind", "library")
        if kind not in ("library", "app"):
            raise PackageError("entry %s kind must be library or app" % key)

    dependencies = package.get("dependencies", {})
    if not isinstance(dependencies, dict):
        raise PackageError("dependencies must be an object")
    for dep, version in sorted(dependencies.items()):
        if not NAME_RE.match(dep):
            raise PackageError("dependency names must be owner/package: %s" % dep)
        if version != "latest" and not (
            isinstance(version, str)
            and (COMMIT_RE.match(version) or VERSION_RE.match(version))
        ):
            raise PackageError(
                "dependency %s must be latest, a full commit, or a"
                " build-qualified commit (<commit>+<build>)" % dep
            )

    hosts = package.get("hosts", {})
    if not isinstance(hosts, dict):
        raise PackageError("hosts must be an object")
    for key in ("service", "native"):
        if key in hosts:
            descriptor = relative_path(root, hosts[key], "hosts." + key)
            if descriptor != hosts[key] or posixpath.basename(descriptor) != key + ".json":
                raise PackageError("hosts.%s must name a canonical %s.json path" % (key, key))
            require_file(root, descriptor, "hosts." + key)
    if "link_service" in hosts and (hosts["link_service"] is not True or "service" not in hosts):
        raise PackageError("hosts.link_service requires a service descriptor")
    include = hosts.get("include", [])
    if not isinstance(include, list):
        raise PackageError("hosts.include must be a list")
    for item in include:
        relpath = relative_path(root, item, "hosts.include entry")
        if not os.path.exists(os.path.join(root, relpath)):
            raise PackageError("hosts.include entry does not exist: %s" % relpath)
    unknown_hosts = set(hosts) - {"service", "native", "link_service", "include"}
    if unknown_hosts:
        raise PackageError("unknown hosts keys: %s" % ", ".join(sorted(unknown_hosts)))

    assets = package.get("assets", [])
    if not isinstance(assets, list):
        raise PackageError("assets must be a list of paths or glob patterns")
    for pattern in assets:
        relative_path(root, pattern, "assets entry")

    if not (entries or hosts.get("service") or hosts.get("native") or include or assets):
        raise PackageError("package contributes nothing: add an entry, hosts or assets")


def load_package(root):
    """Load and fully validate the zx-package.json manifest at root."""
    path = os.path.join(root, "zx-package.json")
    if not os.path.isfile(path):
        raise PackageError("no zx-package.json in %s" % root)
    with open(path, "r", encoding="utf-8") as handle:
        try:
            package = json.load(handle)
        except ValueError as error:
            raise PackageError("zx-package.json is not valid JSON: %s" % error)
    validate_package(root, package)
    return package


def validate_system_libraries(libraries, label, descriptor):
    if not isinstance(libraries, list) or any(
        not isinstance(name, str) or not SYSTEM_LIBRARY_RE.fullmatch(name)
        for name in libraries
    ):
        raise PackageError("invalid %s.libraries in %s" % (label, descriptor))


def is_external_service(service, descriptor, link_service):
    if "external" not in service:
        return False
    if set(service) != {"external"} or service["external"] is not True or link_service:
        raise PackageError("invalid external service contract: %s" % descriptor)
    return True


def validate_web_options(value, label, service_path):
    packages = value.get("packages", [])
    if not isinstance(packages, list) or any(
        not isinstance(name, str) or not re.fullmatch(r"[a-z0-9_]+", name)
        for name in packages
    ):
        raise PackageError("invalid %s.packages in %s" % (label, service_path))
    # Match the portable browser service contract in tools/web/services.ts.
    features = value.get("features", [])
    if not isinstance(features, list) or any(name != "host-suspension" for name in features):
        raise PackageError("invalid %s.features in %s" % (label, service_path))
    waits = value.get("waits", [])
    if not isinstance(waits, list) or any(not isinstance(name, str) or not name for name in waits):
        raise PackageError("invalid %s.waits in %s" % (label, service_path))


def service_referenced_files(root, service_path, link_service, module_name):
    """Return provider files named by a service.json descriptor.

    The compiler resolves providers from these paths, so packaging keeps
    them byte-identical beside the images.  Unknown keys fail instead of
    being skipped, so provider sources can never silently disappear.
    """
    files = [service_path]
    with open(os.path.join(root, service_path), "r", encoding="utf-8") as handle:
        try:
            service = json.load(handle)
        except ValueError as error:
            raise PackageError("%s is not valid JSON: %s" % (service_path, error))
    if not isinstance(service, dict):
        raise PackageError("%s must contain an object" % service_path)
    if is_external_service(service, service_path, link_service):
        return files

    def add(value, what):
        relpath = relative_path(root, value, "%s in %s" % (what, service_path))
        relpath = posixpath.join(posixpath.dirname(service_path), relpath)
        require_file(root, relpath, "%s in %s" % (what, service_path))
        files.append(relpath)

    if "c" in service:
        c = service["c"]
        if (
            set(service) != {"c"}
            or not isinstance(c, dict)
            or set(c) != {"abi", "entry", "sources"}
            or type(c["abi"]) is not int
            or c["abi"] != 1
            or not isinstance(c["entry"], str)
            or not SYMBOL_RE.fullmatch(c["entry"])
            or not isinstance(c["sources"], list)
            or not c["sources"]
        ):
            raise PackageError("invalid C service descriptor: %s" % service_path)
        for item in c["sources"]:
            if not isinstance(item, str) or not item.endswith(".c"):
                raise PackageError("C service source must end in .c: %r" % item)
            add(item, "c.sources")
        return files

    for key, value in sorted(service.items()):
        if key == "prepare":
            if not isinstance(value, str):
                raise PackageError("%s prepare must be a function name" % service_path)
        elif key in ("native", "android", "windows"):
            if not isinstance(value, dict):
                raise PackageError("%s %s must be an object" % (service_path, key))
            for sub, items in sorted(value.items()):
                if sub in SERVICE_LIST_KEYS:
                    if not isinstance(items, list):
                        raise PackageError(
                            "%s %s.%s must be a list" % (service_path, key, sub)
                        )
                    for item in items:
                        add(item, "%s.%s" % (key, sub))
                elif sub == "packages":
                    if not isinstance(items, list):
                        raise PackageError(
                            "%s %s.packages must be a list" % (service_path, key)
                        )
                elif sub == "permissions":
                    if not isinstance(items, list):
                        raise PackageError(
                            "%s android.permissions must be a list" % service_path
                        )
                elif sub == "libraries" and key in ("android", "windows"):
                    validate_system_libraries(items, key, service_path)
                elif sub == "providers" and key == "android":
                    # The compiler records each object as a JSON line in
                    # services.providers for the Android manifest merger
                    # (src/compiler/driver/services.c).
                    if not isinstance(items, list) or any(
                        not isinstance(item, dict)
                        or any(
                            not isinstance(name, str)
                            or not isinstance(value, (str, bool, int, float))
                            for name, value in item.items()
                        )
                        for item in items
                    ):
                        raise PackageError(
                            "%s %s.providers must be a list of objects with "
                            "scalar values" % (service_path, key)
                        )
                elif sub == "receivers" and key == "android":
                    # Likewise in services.receivers.
                    if not isinstance(items, list) or any(
                        not isinstance(item, dict)
                        or set(item) - {"actions"} != {"name", "exported"}
                        or not isinstance(item["name"], str)
                        or not isinstance(item["exported"], bool)
                        or not isinstance(item.get("actions", []), list)
                        or any(not isinstance(action, str) for action in item.get("actions", []))
                        for item in items
                    ):
                        raise PackageError(
                            "%s android.receivers must be a list of objects with "
                            "name, exported and optional actions" % service_path
                        )
                else:
                    raise PackageError(
                        "unknown %s key %r; list the file in hosts.include"
                        % (key, sub)
                    )
        elif key == "dependencies":
            if not isinstance(value, list) or any(
                not isinstance(name, str) or not re.fullmatch(r"[a-z][a-z0-9-]{0,62}", name)
                for name in value
            ) or len(set(value)) != len(value):
                raise PackageError("invalid service dependencies in %s" % service_path)
        elif key == "webExecutor":
            if (
                not isinstance(value, dict)
                or set(value) - {"sources", "register", "packages", "features"}
                or not {"sources", "register"} <= set(value)
                or not isinstance(value["register"], str)
                or not SYMBOL_RE.fullmatch(value["register"])
                or not isinstance(value["sources"], list)
            ):
                raise PackageError("invalid browser executor descriptor: %s" % service_path)
            validate_web_options(value, "webExecutor", service_path)
            for item in value["sources"]:
                if not isinstance(item, str) or not item.endswith(".c"):
                    raise PackageError("browser executor source must end in .c: %r" % item)
                add(item, "webExecutor.sources")
        elif key == "web" and isinstance(value, dict):
            if (
                set(value)
                - {"sources", "adapter", "register", "packages", "features", "files", "waits"}
                or not {"sources", "adapter", "register"} <= set(value)
                or not isinstance(value["sources"], list)
                or not value["sources"]
                or not isinstance(value["adapter"], str)
                or not value["adapter"].endswith(".js")
                or not isinstance(value["register"], str)
                or not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", value["register"])
            ):
                raise PackageError("invalid browser C service descriptor: %s" % service_path)
            validate_web_options(value, "web", service_path)
            add_native_files(root, service_path, module_name, value.get("files", []), files)
            for item in value["sources"]:
                if not isinstance(item, str) or not item.endswith(".c"):
                    raise PackageError("browser C service source must end in .c: %r" % item)
                add(item, "web.sources")
            add(value["adapter"], "web.adapter")
        elif key == "web":
            if value is not None:
                add(value, "web")
        elif key == "webNatives":
            if (
                not isinstance(service.get("web"), (str, dict))
                or not isinstance(value, list)
                or any(
                    not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9_-]+", name)
                    for name in value
                )
            ):
                raise PackageError("%s webNatives needs native module names and a web entry" % service_path)
        elif key in ("ui", "html"):
            if not isinstance(value, bool):
                raise PackageError("%s %s must be a boolean" % (service_path, key))
        else:
            raise PackageError(
                "unknown service.json key %r; list the file in hosts.include" % key
            )
    return files


WEB_FEATURES = ("webgl2", "host-suspension", "zoneinfo")


def compiler_package_sources(compiler, descriptor):
    """Resolve compiler-owned sources without adding them to the module archive."""
    if "compilerPackages" not in descriptor:
        return []
    names = descriptor["compilerPackages"]
    if (not isinstance(names, list) or len(names) != 1 or not isinstance(names[0], str)
            or not SYMBOL_RE.fullmatch(names[0])):
        raise PackageError("a native provider must select one compiler package identifier")
    inventory = os.path.join(compiler, "frontends", names[0], "runtime-package.json")
    try:
        with open(inventory, encoding="utf-8") as handle:
            package = json.load(handle)
    except (OSError, ValueError) as error:
        raise PackageError(f"cannot read compiler package {inventory}: {error}") from error
    if (not isinstance(package, dict) or package.get("format") != 1
            or package.get("register") != descriptor["register"]):
        raise PackageError(f"invalid compiler package contract: {inventory}")
    sources = []
    add_native_sources(compiler, "runtime-package.json", names[0], package.get("sources"), sources)
    return sources


def native_referenced_files(root, descriptor_path, module_name, *, compiler=None, compiler_files=None):
    """Collect the sources selected by a native module descriptor."""
    with open(os.path.join(root, descriptor_path), encoding="utf-8") as handle:
        try:
            descriptor = json.load(handle)
        except ValueError as error:
            raise PackageError("%s is not valid JSON: %s" % (descriptor_path, error)) from error
    register = descriptor.get("register") if isinstance(descriptor, dict) else None
    if not isinstance(register, str) or not SYMBOL_RE.fullmatch(register):
        raise PackageError("invalid native register function: %s" % descriptor_path)
    allowed = {"register", "services", "lua", "sources", "native", "android", "windows",
               "web", "dependencies", "compilerPackages"}
    if set(descriptor) - allowed:
        raise PackageError("unknown keys in native descriptor: %s" % descriptor_path)
    dependencies = descriptor.get("dependencies", [])
    if not isinstance(dependencies, list) or any(
        not isinstance(name, str) or not re.fullmatch(r"[a-z][a-z0-9-]{0,62}", name)
        for name in dependencies
    ) or len(set(dependencies)) != len(dependencies):
        raise PackageError("invalid dependencies in native descriptor: %s" % descriptor_path)

    files = [descriptor_path]
    if "sources" in descriptor:
        add_native_sources(root, descriptor_path, "shared", descriptor["sources"], files)
    for target in ("native", "android", "windows", "web"):
        if target not in descriptor:
            continue
        provider = descriptor[target]
        build_keys = {"sources", "packages"}
        if target in ("android", "windows"):
            build_keys.add("libraries")
        provider_keys = build_keys | {"load"}
        if target == "web":
            provider_keys |= {"files", "features", "engine"}
        if not isinstance(provider, dict) or set(provider) - provider_keys:
            raise PackageError("invalid %s provider in %s" % (target, descriptor_path))
        if target == "web":
            features, engine = provider.get("features", []), provider.get("engine", [])
            if not isinstance(features, list) or any(name not in WEB_FEATURES for name in features):
                raise PackageError("web.features may list %s in %s" % (", ".join(WEB_FEATURES), descriptor_path))
            if not isinstance(engine, list) or any(
                not isinstance(name, str) or not name.startswith(module_name + ".") for name in engine
            ):
                raise PackageError("web.engine must list the module's native functions in %s" % descriptor_path)
            add_native_files(root, descriptor_path, module_name, provider.get("files", []), files)
        groups = [(target, provider)]
        if "load" in provider:
            conditional = provider["load"]
            if not isinstance(conditional, dict) or set(conditional) - (build_keys | {"when", "ui"}):
                raise PackageError("invalid %s.load in %s" % (target, descriptor_path))
            when = conditional.get("when")
            if not isinstance(when, list) or any(not isinstance(name, str) for name in when):
                raise PackageError("%s.load.when must list native function names in %s" % (target, descriptor_path))
            if "ui" in conditional and not isinstance(conditional["ui"], bool):
                raise PackageError("%s.load.ui must be a boolean in %s" % (target, descriptor_path))
            groups.append((target + ".load", conditional))
        for label, group in groups:
            sources = group.get("sources")
            packages = group.get("packages", [])
            if not isinstance(packages, list) or any(not isinstance(name, str) for name in packages):
                raise PackageError("invalid %s.packages in %s" % (label, descriptor_path))
            validate_system_libraries(group.get("libraries", []), label, descriptor_path)
            add_native_sources(root, descriptor_path, label, sources, files)
    if compiler is None:
        compiler = os.path.join(os.path.dirname(os.path.realpath(__file__)), "../../src/compiler")
    compiler_sources = compiler_package_sources(compiler, descriptor)
    if compiler_files is not None:
        compiler_files.extend(compiler_sources)
    if len(files) == 1 and not compiler_sources:
        raise PackageError("native descriptor has no platform sources: %s" % descriptor_path)
    return files


def add_native_files(root, descriptor_path, module_name, records, files):
    """Bundle provider data using the same module namespace as the compiler."""
    if not isinstance(records, list):
        raise PackageError("web.files must be an array in %s" % descriptor_path)
    prefix = "/ziran/%s/" % module_name
    directory = posixpath.dirname(descriptor_path)
    boundary = os.path.realpath(os.path.join(root, directory))
    destinations = {}
    for record in records:
        if not isinstance(record, dict) or set(record) != {"source", "path"}:
            raise PackageError("web.files entries need source and path in %s" % descriptor_path)
        source, target = record["source"], record["path"]
        if not isinstance(source, str) or chr(0) in source:
            raise PackageError("invalid web.files source in %s" % descriptor_path)
        relative = relative_path(root, source, "web.files source")
        if relative != source or ".." in source.split("/"):
            raise PackageError("web.files source needs a canonical relative path: %s" % source)
        if (not isinstance(target, str) or not target.startswith(prefix)
                or chr(0) in target or chr(92) in target
                or posixpath.normpath(target) != target or target.endswith("/")):
            raise PackageError("web.files path must stay within its module namespace")
        path = posixpath.join(directory, relative)
        real = os.path.realpath(os.path.join(root, path))
        if os.path.commonpath([boundary, real]) != boundary:
            raise PackageError("web.files source escapes the module: %s" % source)
        require_file(root, path, "web.files source")
        previous = destinations.get(target)
        if previous is not None and previous != path:
            raise PackageError("web.files path collision: %s" % target)
        destinations[target] = path
        files.append(path)


def add_native_sources(root, descriptor_path, label, sources, files):
    if not isinstance(sources, list) or not sources:
        raise PackageError("invalid %s.sources in %s" % (label, descriptor_path))
    for value in sources:
        relative = relative_path(root, value, label + ".sources")
        if relative != value or not relative.endswith(".c"):
            raise PackageError("native sources need canonical relative C paths: %s" % value)
        path = posixpath.join(posixpath.dirname(descriptor_path), relative)
        require_file(root, path, label + ".sources")
        files.append(path)


def collect_files(root, package, *, compiler=None, compiler_files=None):
    """Collect packaged host and asset files in deterministic order.

    Returns (host_files, asset_files) as sorted relative-path lists with no
    path in both groups.
    """
    hosts = package.get("hosts", {})
    host_files = []
    if hosts.get("service"):
        host_files.extend(
            service_referenced_files(
                root, hosts["service"], "link_service" in hosts, package["name"].split("/")[1]
            )
        )
    if hosts.get("native"):
        host_files.extend(native_referenced_files(
            root, hosts["native"], package["name"].split("/")[1],
            compiler=compiler, compiler_files=compiler_files))
    for item in hosts.get("include", []):
        relpath = posixpath.normpath(item)
        path = os.path.join(root, relpath)
        if os.path.isdir(path):
            for base, _dirs, names in os.walk(path):
                for name in sorted(names):
                    full = os.path.join(base, name)
                    host_files.append(os.path.relpath(full, root).replace(os.sep, "/"))
        else:
            host_files.append(relpath)

    asset_files = []
    for pattern in package.get("assets", []):
        matches = sorted(glob.glob(os.path.join(root, pattern)))
        if not matches:
            raise PackageError("assets pattern matches nothing: %s" % pattern)
        for match in matches:
            if os.path.isdir(match):
                raise PackageError(
                    "assets patterns name files, not directories: %s" % pattern
                )
            asset_files.append(os.path.relpath(match, root).replace(os.sep, "/"))

    def dedupe(paths):
        unique = []
        for path in paths:
            if path not in unique:
                require_file(root, path, "packaged file")
                unique.append(path)
        return sorted(unique)

    host_files = dedupe(host_files)
    asset_files = dedupe(asset_files)
    overlap = sorted(set(host_files) & set(asset_files))
    if overlap:
        raise PackageError("files are both hosts and assets: %s" % ", ".join(overlap))
    return host_files, asset_files


def write_bundle_tar(root, paths, destination):
    """Write a deterministic tar of paths (relative to root).

    Members use repo-relative names, zeroed ownership and timestamps and
    stable permission bits, so identical content always hashes identically.
    """
    with tarfile.open(destination, "w") as archive:
        for relpath in sorted(paths):
            source = os.path.join(root, relpath)
            info = tarfile.TarInfo(relpath)
            info.size = os.path.getsize(source)
            info.mode = 0o755 if os.access(source, os.X_OK) else 0o644
            info.mtime = 0
            info.uid = 0
            info.gid = 0
            info.uname = ""
            info.gname = ""
            with open(source, "rb") as handle:
                archive.addfile(info, handle)
