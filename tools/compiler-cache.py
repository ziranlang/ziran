"""Build the compiler, native runner and provider archives outside the checkout."""

import concurrent.futures
from contextlib import ExitStack, contextmanager
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import stat
import subprocess
import sys
import tempfile
import time


def run(*args, **kwargs):
    lease = os.environ.get("ZIRAN_CACHE_LEASE_FD")
    if lease is not None and int(lease) >= 0:
        kwargs["pass_fds"] = (int(lease),)
    return subprocess.run(*args, **kwargs)


def checksum(path):
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for block in iter(lambda: file.read(65536), b""):
            digest.update(block)
    return digest.hexdigest()


def lock_file(stack, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    fd = os.open(path, os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    stack.callback(os.close, fd)
    fcntl.flock(fd, fcntl.LOCK_EX)


def read_dependencies(depfile):
    rule = depfile.read_text().replace("\\\n", " ").replace("$$", "$")
    paths = rule.split(":", 1)[1]
    # Ordinary Make prerequisites need no per-character shell tokenization.
    if paths.isascii() and not re.search(r"[\\'\"\v\f\x1c-\x1f]", paths):
        return paths.split()
    return shlex.split(paths)


class Archive:
    """Keep one dependency manifest and archive per set of translation units."""

    def __init__(self, cache, cc, sources, stack, hashes):
        self.tmp = Path(stack.enter_context(tempfile.TemporaryDirectory(dir=cache)))
        # GCC/Clang also create assembly and linker intermediates. Keep those
        # in the same owned lifetime as the objects, not the global /tmp tmpfs.
        self.env = dict(os.environ, TMPDIR=str(self.tmp.resolve()))
        self.started = time.time_ns()
        self.archive = cache / "compiler.a"
        self.manifest = cache / "compiler.json"
        tool = Path(shutil.which(cc[0]) or cc[0]).resolve()
        self.cc = cc
        self.config = [cc, str(tool), tool.stat().st_mtime_ns, sources]
        previous = json.loads(self.manifest.read_text()) if self.manifest.exists() else {}
        self.reusable = (
            previous.get("config") == self.config
            and self.archive.exists()
            and previous["digest"] == checksum(self.archive)
        )
        self.units = previous["units"] if self.reusable else {}
        self.hashes = hashes
        self.dirty = [file for file in sources if self.changed(file)]

    def digest(self, file):
        if file not in self.hashes:
            path = Path(file)
            self.hashes[file] = checksum(path) if path.is_file() else None
        return self.hashes[file]

    def changed(self, file):
        return file not in self.units or any(
            value is None or self.digest(dep) != value
            for dep, value in self.units[file].items()
        )

    def compile_unit(self, file):
        # Provider paths are absolute and may exceed the archive member name limit.
        name = (
            hashlib.sha256(os.fsencode(file)).hexdigest()
            if os.path.isabs(file)
            else file.replace("/", "-")
        )
        obj = self.tmp / (name + ".o")
        depfile = obj.with_suffix(".d")
        run(
            [*self.cc, "-MD", "-MF", depfile, "-MT", "unit", "-c", file, "-o", obj],
            check=True,
            env=self.env,
        )
        return obj, read_dependencies(depfile)

    def finish(self, pending):
        if not self.dirty:
            return
        # Preserve source order regardless of which compiler process finished first.
        compiled = [pending[self, file].result() for file in self.dirty]
        library = self.tmp / "compiler.a"
        if self.reusable:
            shutil.copyfile(self.archive, library)
        run(["ar", "rcs", library, *(obj for obj, _ in compiled)], check=True,
            env=self.env)
        for file, (_, deps) in zip(self.dirty, compiled):
            # An edit during compilation must still be visible to the next make.
            self.units[file] = {
                dep: None if newer(dep, self.started) else self.digest(dep)
                for dep in deps
            }
        saved = self.tmp / "compiler.json"
        data = {"config": self.config, "units": self.units, "digest": checksum(library)}
        saved.write_text(json.dumps(data))
        os.replace(library, self.archive)
        os.replace(saved, self.manifest)


@contextmanager
def parallel_jobs(requested):
    """Share worker slots across builds, including those with private caches.

    Never queue a job behind another build. Even if every slot is taken the
    caller can still do its work serially. Closing the descriptors (including
    on process exit) returns the slots. Keep in sync with driver/c_program.c.
    """
    capacity = worker_limit()
    limit = min(capacity, max(1, requested))
    if not requested:
        yield 1
        return
    directory = Path(f'/tmp/ziran-workers-{os.geteuid()}')
    directory.mkdir(mode=0o700, exist_ok=True)
    with ExitStack() as stack:
        root = os.open(directory, os.O_DIRECTORY | os.O_NOFOLLOW)
        stack.callback(os.close, root)
        info = os.fstat(root)
        if info.st_uid != os.geteuid() or info.st_mode & 0o077:
            raise PermissionError(directory)
        leased = 0
        for slot in range(capacity):
            fd = os.open(str(slot), os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW,
                         0o600, dir_fd=root)
            stack.callback(os.close, fd)
            try:
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                continue
            leased += 1
            if leased == limit:
                break
        yield max(1, leased)


def compile_archives(archives, workers):
    # Respect an explicit make -jN even though these jobs run inside Python.
    workers = workers or worker_limit()
    # Long translation units first. All providers share this one worker limit.
    jobs = [(archive, file) for archive in archives for file in dict.fromkeys(archive.dirty)]
    jobs.sort(key=lambda item: os.stat(item[1]).st_size, reverse=True)
    with parallel_jobs(min(len(jobs), workers)) as workers, \
            concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        pending = {
            (group, file): pool.submit(group.compile_unit, file)
            for group, file in jobs
        }
        try:
            for group in archives:
                group.finish(pending)
        except BaseException:
            for task in pending.values():
                task.cancel()
            raise


def worker_limit(default=None):
    workers = len(os.sched_getaffinity(0))
    if default is not None:
        workers = min(default, workers)
    # Leave two GiB for the launching app and host. Initially reserve one GiB
    # per worker; benchmark memory peaks accompany changes to this bound.
    available = next(int(line.split()[1]) * 1024
                     for line in Path("/proc/meminfo").read_text().splitlines()
                     if line.startswith("MemAvailable:"))
    membership = Path("/proc/self/cgroup").read_text().splitlines()
    unified = next((line[3:] for line in membership if line.startswith("0::")), None)
    if unified is not None:
        root = Path("/sys/fs/cgroup")
        group = root / unified.lstrip("/")
        while group.is_relative_to(root):
            quota = group / "cpu.max"
            if quota.is_file():
                limit, period = quota.read_text().split()
                if limit != "max":
                    workers = min(workers, max(1, int(limit) // int(period)))
            current = group / "memory.current"
            stat = group / "memory.stat"
            # The kernel frees clean inactive file cache on demand, as MemAvailable
            # already assumes. Builds fill that cache themselves. Dirty pages must
            # reach the disk first, so they count as used.
            usage = dict(line.split() for line in stat.read_text().splitlines()) \
                if stat.is_file() else {}
            cached = max(0, int(usage.get("inactive_file", 0)) -
                         int(usage.get("file_dirty", 0)) - int(usage.get("file_writeback", 0)))
            for name in ("memory.max", "memory.high"):
                limit = group / name
                if limit.is_file() and current.is_file():
                    ceiling = limit.read_text().strip()
                    if ceiling != "max":
                        used = max(0, int(current.read_text()) - cached)
                        available = min(available, int(ceiling) - used)
            if group == root:
                break
            group = group.parent
    workers = min(workers, max(1, (available - 2 * 1024**3) // 1024**3))
    setting = os.environ.get("ZIRAN_BUILD_JOBS")
    if setting is not None:
        if not re.fullmatch(r"[1-9][0-9]*", setting):
            raise ValueError("ZIRAN_BUILD_JOBS must be a positive integer")
        workers = min(workers, int(setting))
    for flag in shlex.split(os.environ.get("MAKEFLAGS", "")):
        match = re.fullmatch(r"(?:-j|--jobs=)([1-9][0-9]*)", flag)
        if match:
            workers = min(workers, int(match[1]))
    return workers


def native(cache, plan):
    """Compile current C inputs once; retain the driver's link order and flags.

    Preprocess every input on every build. The key therefore covers actual
    header resolution, generated macros, time macros and system headers, not
    just the dependencies found by a previous compilation.
    """
    started = time.monotonic()
    argv, generated = plan[:2]
    # Drivers that own the generated service prelude name its entry units.
    # Generic native plans still apply their explicitly supplied header to all
    # inputs. Only entry units should depend on an app's service registration.
    prelude_sources = set(plan[2]) if len(plan) == 3 else None
    cache.mkdir(parents=True, exist_ok=True)
    with ExitStack() as stack:
        tmp = Path(stack.enter_context(tempfile.TemporaryDirectory(dir=cache)))
        env = dict(os.environ, TMPDIR=str(tmp.resolve()))
        # Give the driver's generated prelude a content-addressed filename.
        # Random operation paths must not invalidate every runtime object.
        if generated and generated in argv:
            header = Path(generated)
            contents = header.read_bytes()
            stable = cache / (hashlib.sha256(contents).hexdigest() + ".h")
            with ExitStack() as header_lock:
                lock_file(header_lock, stable.with_suffix(".lock"))
                if not stable.exists() or stable.read_bytes() != contents:
                    staged = tmp / "services.h"
                    staged.write_bytes(contents)
                    os.replace(staged, stable)
            argv = [str(stable) if arg == generated else arg for arg in argv]
            generated = str(stable)
        flags, sources = [], []
        paired = {"-I", "-iquote", "-isystem", "-idirafter", "-include", "-imacros",
                  "-isysroot", "--sysroot", "-D", "-U", "-B", "-Xpreprocessor"}
        index = 1
        while index < len(argv):
            arg = argv[index]
            if arg in paired:
                flags.extend(argv[index:index + 2])
                index += 2
                continue
            if arg in {"-o", "-L", "-l", "-Xlinker"}:
                index += 2
                continue
            if arg.startswith(("-Wl,", "-l", "-L")) or arg in {
                    "-static", "-shared", "-rdynamic", "-pie", "-s", "-mwindows"}:
                index += 1
                continue
            if not arg.startswith("-"):
                if arg.endswith(".c"):
                    sources.append((index, arg))
            else:
                flags.append(arg)
            index += 1
        # The second pass reads already preprocessed C. Passing preprocessor
        # options again is unnecessary and Clang diagnoses them under -Werror.
        codegen = []
        options = iter(flags)
        for arg in options:
            if arg in paired - {"-B", "-isysroot", "--sysroot"}:
                next(options)
            elif not arg.startswith(("-I", "-D", "-U", "-Wp,", "-include", "-imacros")):
                codegen.append(arg)
        def configuration():
            # Hash the driver and its code generator/assembler, not only their
            # version strings. In-place toolchain updates invalidate old objects.
            tools = []
            for name in [argv[0], *[
                    run([argv[0], "-print-prog-name=" + name], check=True,
                        stdout=subprocess.PIPE, env=env).stdout.decode().strip()
                    for name in ("cc1", "as")]]:
                resolved = shutil.which(name)
                if resolved:
                    path = Path(resolved).resolve()
                    tools.append([str(path), checksum(path)])
            return json.dumps([
                "native-object-2", argv[0], tools, str(Path.cwd()),
                {key: os.environ.get(key) for key in (
                    "PATH", "GCC_EXEC_PREFIX", "COMPILER_PATH", "LD_LIBRARY_PATH",
                    "LD_PRELOAD", "SOURCE_DATE_EPOCH", "GCC_COMPARE_DEBUG")}
            ], sort_keys=True).encode()

        def compile_one(item):
            position, source = item
            unit_flags = flags
            if prelude_sources is not None and source not in prelude_sources:
                unit_flags = []
                index = 0
                while index < len(flags):
                    if flags[index:index + 2] == ["-include", generated]:
                        index += 2
                    else:
                        unit_flags.append(flags[index])
                        index += 1
            preprocessed = tmp / (str(position) + ".i")
            # Preserve fall-through annotations used by warning/error policies.
            depfile = tmp / (str(position) + ".d")
            run([argv[0], *unit_flags, "-E", "-CC", "-MD", "-MF", depfile, "-MT", "unit",
                 source, "-o", preprocessed], check=True, env=env)
            dependencies = read_dependencies(depfile)
            depfile.unlink()
            digest = hashlib.sha256(config.result())
            digest.update(json.dumps(unit_flags).encode())
            with preprocessed.open("rb") as file:
                for block in iter(lambda: file.read(65536), b""):
                    digest.update(block)
            obj = cache / (digest.hexdigest() + ".o")
            receipt = obj.with_suffix(".sha256")
            with ExitStack() as unit_lock:
                lock_file(unit_lock, obj.with_suffix(".lock"))
                valid = (obj.exists() and receipt.exists()
                         and receipt.read_text() == checksum(obj))
                if not valid:
                    staged = preprocessed.with_suffix(".o")
                    run([argv[0], *codegen, "-c", "-x", "cpp-output", preprocessed,
                         "-o", staged], check=True, env=env)
                    stamp = preprocessed.with_suffix(".sha256")
                    stamp.write_text(checksum(staged))
                    os.replace(staged, obj)
                    os.replace(stamp, receipt)
            # Keep scratch proportional to active workers, even on cache hits.
            preprocessed.unlink()
            return position, str(obj), valid, dependencies

        with parallel_jobs(len(sources)) as workers, \
                concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            # Submit first so a single worker also makes progress. Hash the
            # toolchain while other workers preprocess the largest units.
            config = pool.submit(configuration)
            # Largest translation units start first; restore link order by
            # replacing each source at its original argument position.
            ordered = sorted(sources, key=lambda item: Path(item[1]).stat().st_size,
                             reverse=True)
            for _ in range(3):
                begun = time.time_ns()
                compiled = list(pool.map(compile_one, ordered))
                # Check shared headers once, after the final unit has finished.
                dependencies = {dep for _, _, _, deps in compiled for dep in deps}
                changed = [dep for dep in dependencies if newer(dep, begun)]
                if not changed:
                    break
            config.result()  # Propagate tool failures even for link-only plans.
        refuse_changes(changed)
        for position, obj, _, _ in compiled:
            argv[position] = obj
        prepared = time.monotonic()
        run(argv, check=True, env=env)
        if os.environ.get("ZIRAN_BUILD_TIMINGS") == "1":
            print(f"native-build: units={len(sources)} "
                  f"reused={sum(hit for _, _, hit, _ in compiled)} jobs={workers} "
                  f"compile={prepared - started:.3f}s "
                  f"link={time.monotonic() - prepared:.3f}s", file=sys.stderr)


def append_assembly_unit(source, out, index):
    # LLD gives each input its own assembly namespace. LLVM's internal helpers
    # have ordinary names, unlike temporary labels, and can recur across units.
    defined, exported = set(), set()
    for line in source:
        if line.startswith((b'\t.type\t', b'\t.local\t')):
            defined.add(line.split(None, 2)[1].split(b',')[0])
        elif line.startswith((b'\t.globl\t', b'\t.weak\t', b'\t.global\t')):
            exported.add(line.split(None, 2)[1])
    local = defined - exported
    prefix = f'.Lunit{index}_'.encode()
    token = re.compile(rb'"(?:[^"\\]|\\.)*"|[A-Za-z_.][\w.]*')

    def rename(match):
        name = match[0]
        if name.startswith(b'.L') or name in local:
            return prefix + name
        return name

    source.seek(0)
    for line in source:
        # Image literals can span megabytes and never contain references.
        if not line.startswith((b'\t.ascii\t', b'\t.asciz\t', b'\t.string\t')):
            line = token.sub(rename, line)
        out.write(line)


def assembly_listing(command, objects, names, output, env):
    """Emit the native ThinLTO link as a single reassemblable ELF source."""
    with tempfile.TemporaryDirectory(dir=Path(output).parent) as directory:
        listing = Path(directory) / 'app.s'
        # LLD writes beside the input objects. Isolate concurrent exports
        # and keep generated assembly out of the shared bitcode cache.
        inputs = []
        for obj in objects:
            link = listing.parent / Path(obj).name
            link.symlink_to(Path(obj).resolve())
            inputs.append(str(link))
        run([*command, *inputs, '-Wl,--lto-emit-asm', '-o', str(listing)],
            check=True, env=env)
        with listing.open('xb') as out:
            for index, (obj, name) in enumerate(zip(objects, names)):
                unit = listing.with_name(f'app.s.lto.{Path(obj).stem}.s')
                out.write(f'\n# ZX unit {name}\n'.encode())
                with unit.open('rb') as source:
                    append_assembly_unit(source, out, index)
        os.replace(listing, output)


def native_units(cache, plan, assembly=False):
    """Cache immutable module bitcode, then optimize the complete app with ThinLTO.

    The relocatable result preserves the existing native host/provider linker
    contract. Binding constants and cross-module calls remain visible to the
    optimizing link; splitting emission must not disable cross-module analysis.
    """
    compiler, directory, output = plan
    directory = Path(directory)
    files = (directory / 'units.list').read_text().splitlines()
    if not files or files[0] != 'app.ll' or len(files) != len(set(files)) or any(
            name != 'app.ll' and not re.fullmatch(r'(?:module|bindings)-[0-9a-f]{64}\.ll', name)
            for name in files):
        raise ValueError('invalid native LLVM unit manifest')
    tool = shutil.which(compiler[0])
    if tool is None:
        raise FileNotFoundError(compiler[0])
    tool = Path(tool).resolve(strict=True)
    linker_name = run([*compiler, '-print-prog-name=ld.lld'], check=True,
                      stdout=subprocess.PIPE).stdout.decode().strip()
    linker = shutil.which(linker_name)
    if linker is None:
        raise FileNotFoundError(linker_name)
    # LLD selects its flavor from argv[0]; retain ld.lld's symlink name while
    # hashing the actual executable bytes behind it.
    linker = Path(linker).absolute()
    configuration = json.dumps(['native-llvm-1', compiler, str(tool), checksum(tool)],
                               sort_keys=True).encode()
    started = time.monotonic()
    cache.mkdir(parents=True, exist_ok=True)
    with parallel_jobs(len(files)) as workers, \
            tempfile.TemporaryDirectory(dir=cache) as temporary:
        tmp = Path(temporary)
        env = dict(os.environ, TMPDIR=str(tmp.resolve()))

        def compile_one(item):
            position, name = item
            source = directory / name
            key = hashlib.sha256(configuration + checksum(source).encode()).hexdigest()
            # ThinLTO bitcode named as an object: clang hands .o files to the
            # linker, but compiles .bc inputs again on every link.
            obj = cache / (key + '.o')
            receipt = obj.with_suffix('.sha256')
            with ExitStack() as stack:
                lock_file(stack, obj.with_suffix('.lock'))
                digest = checksum(obj) if obj.is_file() else None
                if digest and receipt.is_file() and receipt.read_bytes() == digest.encode():
                    os.utime(obj, None)
                    return position, str(obj), True, digest
                staged = tmp / (str(position) + '.o')
                run([*compiler, '-flto=thin', '-c', str(source), '-o', str(staged)],
                    check=True, env=env)
                stamp = staged.with_suffix('.sha256')
                digest = checksum(staged)
                stamp.write_text(digest)
                os.replace(staged, obj)
                os.replace(stamp, receipt)
            return position, str(obj), False, digest

        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            ordered = sorted(enumerate(files),
                             key=lambda item: (directory / item[1]).stat().st_size,
                             reverse=True)
            compiled = sorted(pool.map(compile_one, ordered))
        prepared = time.monotonic()
        # Cache the relocatable link, never the final executable. The host,
        # providers and application metadata are still linked independently.
        linker_digest = checksum(linker)
        # clang gives -mllvm options to its own code generation only, and the cache of
        # the linker does not know about them.
        passed = [value for flag, value in zip(compiler, compiler[1:]) if flag == '-mllvm']
        linking = [flag for before, flag in zip([None, *compiler], compiler)
                   if '-mllvm' not in (before, flag)]
        linking += ['-Wl,-mllvm,' + value for value in passed]
        lto = cache / '-'.join(['thinlto', linker_digest, *(value.strip('-') for value in passed)])
        lto.mkdir(exist_ok=True)
        objects = [obj for _, obj, _, _ in compiled]
        def link_command(jobs):
            return [*linking, '-flto=thin', '-fuse-ld=' + str(linker), '-nostdlib', '-r',
                    '-Wl,--threads=' + str(jobs), '-Wl,--thinlto-jobs=' + str(jobs),
                    *cache_flags]

        # Assembly and binary links must never reuse one another's outputs.
        cache_flags = []
        if assembly:
            assembly_listing(link_command(workers), objects, files, output, env)
            return
        cache_flags = ['-Wl,--thinlto-cache-dir=' + str(lto.resolve()),
                       '-Wl,--thinlto-cache-policy=cache_size_bytes=512m:prune_after=168h']
        # Thread limits schedule the same link. Reuse the existing single-job key
        # even when available memory or CPU quotas change between invocations.
        # Keep link order, all other flags and the actual bitcode digests.
        key = hashlib.sha256(json.dumps(['relocatable-1', [*link_command(1), *objects], linker_digest,
                                         [digest for _, _, _, digest in compiled]]).encode())
        combined = cache / 'links' / (key.hexdigest() + '.o')
        stamp = combined.with_suffix('.sha256')
        with ExitStack() as stack:
            lock_file(stack, combined.with_suffix('.lock'))
            hit = (combined.is_file() and stamp.is_file() and
                   stamp.read_bytes() == checksum(combined).encode())
            if not hit:
                staged = tmp / 'linked.o'
                run([*link_command(workers), *objects, '-o', str(staged)], check=True, env=env)
                receipt = tmp / 'linked.sha256'
                receipt.write_text(checksum(staged))
                os.replace(staged, combined)
                os.replace(receipt, stamp)
            # Publish independently across filesystems. Editing an output must
            # never change the cache, so do not hard-link it.
            with tempfile.TemporaryDirectory(dir=Path(output).parent) as linked:
                staged = Path(linked) / 'app.o'
                shutil.copyfile(combined, staged)
                os.replace(staged, output)
        if os.environ.get('ZIRAN_BUILD_TIMINGS') == '1':
            print(f'native-llvm: units={len(files)} reused={sum(reused for _, _, reused, _ in compiled)} '
                  f'jobs={workers} compile={prepared - started:.3f}s '
                  f'link={time.monotonic() - prepared:.3f}s link_reused={int(hit)}', file=sys.stderr)


def newer(file, start):
    """Whether FILE changed, or went away, after START."""
    try:
        return os.stat(file).st_mtime_ns > start
    except FileNotFoundError:
        return True


def refuse_changes(files):
    names = sorted(set(files))
    if names:
        more = f" and {len(names) - 3} more" if len(names) > 3 else ""
        sys.exit("sources changed during the build, run it again: "
                 + " ".join(names[:3]) + more)


def compile_steady(cache, groups, stack, workers, attempts):
    """Compile the archives of GROUPS again when a file changed meanwhile: their
    units could have been built from different versions of one header."""
    for _ in range(attempts):
        hashes = {}
        archives = {key: Archive(cache / key, cc, sources, stack, hashes)
                    for key, (cc, sources) in sorted(groups.items())}
        compile_archives(archives.values(), workers)
        changed = [dep for archive in archives.values()
                   for unit in archive.units.values()
                   for dep, value in unit.items() if value is None]
        if not changed:
            break
    refuse_changes(changed)
    return archives


def link(group, output, flags):
    # Providers and the runner expose symbols looked up dynamically at runtime.
    inputs = [group.archive]
    if flags is not None:
        inputs = ["-Wl,--whole-archive", *inputs, "-Wl,--no-whole-archive", *flags]
    else:
        inputs.append("-lm")
    run([*group.cc, "-o", output, *inputs], check=True, env=group.env)


def build(cache, output, cc, sources, link_flags):
    with ExitStack() as stack:
        lock_file(stack, cache / "lock")
        archive = compile_steady(cache, {"": (cc, sources)}, stack, worker_limit(), 3)[""]
        link(archive, output, link_flags)
        os.utime(output, ns=(archive.started, archive.started))


def prepare_native_host(build, profile, archive="ziran-native.pack"):
    # Build through the normal package driver so dependency selection, ABI keys
    # and shared library names stay identical to those used by run and package.
    build = build.resolve()
    env = dict(os.environ, BUILD_DIR=str(build), ZIRAN_PREPARE_NATIVE="1")
    root = Path(__file__).resolve().parent.parent
    home = Path(os.environ.get("XDG_CACHE_HOME", ""))
    if not home.is_absolute():
        home = Path.home() / ".cache"
    key = hashlib.sha256(os.fsencode(root)).hexdigest()
    scratch = home / "ziran" / "projects" / key / "packaging"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as tmp:
        app = Path(tmp) / "app"
        run(
            ["./ziran", "package", profile, "-o", app],
            env=env,
            check=True,
            stdout=subprocess.DEVNULL,
        )
        libraries = sorted((app / "providers").glob("*.so"))
        if not libraries:
            raise ValueError(f"no native providers for {profile}")
        output = build / archive
        staged = tempfile.NamedTemporaryFile(dir=build, delete=False)
        try:
            # The driver reads this flat archive directly, without running a
            # build tool. Cover both the index keys and data with one digest.
            with staged:
                digest = hashlib.sha256()
                staged.write(b"ZIRAN-NATIVE-1\n")
                for path in libraries:
                    data = path.read_bytes()
                    key = path.stem.encode("ascii")
                    if len(key) != 64 or not data:
                        raise ValueError(f"invalid native provider {path.name}")
                    header = key + len(data).to_bytes(4, "little")
                    digest.update(header)
                    digest.update(data)
                    staged.write(header)
                    staged.write(data)
                staged.write(digest.hexdigest().encode("ascii"))
            os.replace(staged.name, output)
        finally:
            Path(staged.name).unlink(missing_ok=True)


def prepare_compiler_code(build, image):
    # Use the runner's own serializer and train against the exact installed image.
    # The SDK keeps the expected digest outside the optional machine code file.
    if not sys.platform.startswith("linux") or os.uname().machine != "x86_64":
        return
    root = Path(__file__).resolve().parent.parent
    directory = build.resolve() / "compilers"
    with tempfile.TemporaryDirectory(dir=directory) as tmp:
        work = Path(tmp)
        env = dict(os.environ, ZIRAN_ROOT=str(root), BUILD_DIR=str(build.resolve()),
                   ZIRAN_APPS_ROOT=str(work / "apps"), XDG_CACHE_HOME=str(work),
                   ZIRAN_HOT_CODE="0", ZIRAN_KEEP_CODE="1")
        run([build / "ziran-compile", "run", image, "--", "build",
             root / "examples/hello-world/main.c", "--target", "zx", "-o", work / "hello.zx"],
            env=env, check=True)
        code, = (work / "ziran/native").glob("*.code")
        runner = checksum(build / "ziran-run").encode().ljust(128, b"\0")
        digest = checksum(image).encode()
        key = hashlib.sha256(b"ziran-kept-code-1\0" + digest + runner).hexdigest()
        with code.open("rb") as stream:
            if code.stem != key or stream.read(192) != runner + digest:
                raise ValueError("compiler image or runner changed during preparation")
        manifest = work / "c99.sha256"
        manifest.write_text(f"{key} {checksum(code)}\n", encoding="ascii")
        code.replace(directory / "c99.code")
        manifest.replace(directory / manifest.name)


def providers(cache, plan):
    if not plan:
        return
    with ExitStack() as stack:
        # Different programs may request overlapping libraries in different orders.
        # Lock in filename order, then link in the driver's dependency order.
        outputs = {Path(item[0]) for item in plan}
        for path in sorted(outputs):
            lock_file(stack, path.with_suffix(".lock"))
        work = []
        groups = {}
        for output, cc, sources, flags in plan:
            path = Path(output)
            try:
                existing = path.lstat()
            except FileNotFoundError:
                pass
            else:
                if not stat.S_ISREG(existing.st_mode):
                    raise ValueError(f"invalid native cache entry {path}")
                if existing.st_size:
                    continue
            key = hashlib.sha256(json.dumps([cc, sources]).encode()).hexdigest()
            groups[key] = (cc, sources)
            work.append((path, key, flags))
        if not work:
            return
        for key in sorted(groups):
            lock_file(stack, cache / key / "lock")
        # The driver has named the libraries after the sources it read, so
        # compiling changed ones would put them under the wrong name.
        archives = compile_steady(cache, groups, stack, worker_limit(), 1)
        with tempfile.TemporaryDirectory(dir=work[0][0].parent) as tmp:
            for path, key, flags in work:
                staged = Path(tmp) / path.name
                link(archives[key], staged, flags)
                if not staged.stat().st_size:
                    raise ValueError(f"empty native library {path}")
                os.replace(staged, path)


def helper_current(root, helper):
    # Mirror the ziran-cache prerequisites in Makefile for a standard checkout.
    if os.environ.get("MAKEFLAGS", "") not in ("", "-j1") or any(
            os.environ.get(key) for key in ("MAKEFILES", "GNUMAKEFLAGS")):
        return False
    if any((root / name).exists() for name in ("GNUmakefile", "makefile")):
        return False
    try:
        built = helper.stat().st_mtime_ns
        inputs = ("Makefile", "src/compiler/tools/cache-retain.c",
                  "src/compiler/driver/cache_retention.h")
        return helper.is_file() and os.access(helper, os.X_OK) and all(
            (root / name).stat().st_mtime_ns <= built for name in inputs)
    except OSError:
        return False


def main():
    if sys.argv[1:] == ["--jobs"]:
        print(worker_limit())
        return
    if "ZIRAN_CACHE_LEASE_FD" not in os.environ:
        root = Path(__file__).resolve().parent.parent
        build_dir = Path(os.environ.get("BUILD_DIR", root / "build"))
        if not build_dir.is_absolute():
            build_dir = root / build_dir
        helper = build_dir / "ziran-cache"
        if not helper_current(root, helper):
            run(["make", "-s", "-C", str(root), "BUILD_DIR=" + str(build_dir),
                 str(helper)], check=True)
        os.execv(helper, [str(helper), sys.executable, __file__, *sys.argv[1:]])
    if sys.argv[1] == "--prepare-native":
        prepare_native_host(Path(sys.argv[2]), sys.argv[3])
    elif sys.argv[1] == "--prepare-compiler":
        prepare_native_host(Path(sys.argv[2]), sys.argv[3], "ziran-compiler.pack")
        prepare_compiler_code(Path(sys.argv[2]), Path(sys.argv[3]))
    elif sys.argv[1] == "--providers":
        providers(Path(sys.argv[2]), json.loads(Path(sys.argv[3]).read_text()))
    elif sys.argv[1] == "--native":
        native(Path(sys.argv[2]), json.loads(Path(sys.argv[3]).read_text()))
    elif sys.argv[1] in ("--llvm-units", "--llvm-assembly"):
        native_units(Path(sys.argv[2]), json.loads(Path(sys.argv[3]).read_text()),
                     assembly=sys.argv[1] == "--llvm-assembly")
    else:
        split = sys.argv.index("--")
        sources = sys.argv[split + 1:]
        flags = None
        if "--link" in sources:
            end = sources.index("--link")
            sources, flags = sources[:end], sources[end + 1:]
        build(Path(sys.argv[1]), sys.argv[2], sys.argv[3:split], sources, flags)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        # The compiler or linker has already written its diagnostic to stderr.
        sys.exit(error.returncode)
