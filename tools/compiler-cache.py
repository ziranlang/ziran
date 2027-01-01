"""Compile C parts and keep them in the build folders of their modules.

Each part has a fixed name, so a new one replaces the old one. The note beside it,
NAME.from, tells what it was made from. src/compiler/driver/parts.c does the same.
"""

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
        kwargs["pass_fds"] = (*kwargs.get("pass_fds", ()), int(lease))
    return subprocess.run(*args, **kwargs)


def checksum(path):
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for block in iter(lambda: file.read(65536), b""):
            digest.update(block)
    return digest.hexdigest()


STAGE = ".staged-"


@contextmanager
def locked(folders):
    """Change FOLDERS alone. Another build of the same modules waits here."""
    with ExitStack() as stack:
        # Always in the same order, so that two builds never wait for each other.
        for folder in sorted(set(folders)):
            folder.mkdir(parents=True, exist_ok=True)
            fd = os.open(folder, os.O_RDONLY | os.O_DIRECTORY)
            stack.callback(os.close, fd)
            fcntl.flock(fd, fcntl.LOCK_EX)
            # Nobody else works here now, so these come from a build that was stopped.
            for left in folder.glob(STAGE + "*"):
                shutil.rmtree(left)
        yield


def staging(stack, folder):
    """A place for unfinished files on the same disk, only for a locked folder."""
    return Path(stack.enter_context(tempfile.TemporaryDirectory(dir=folder, prefix=STAGE)))


def note(path):
    return path.with_name(path.name + ".from")


def note_text(info, key):
    return f"{key} {info.st_size} {info.st_ctime_ns}\n"


def current(path, key, copy=None):
    """Whether PATH was made from what KEY stands for. COPY gets this very version, also when
    another build replaces the file meanwhile."""
    try:
        file = open(path, "rb", opener=lambda name, flags: os.open(name, flags | os.O_NOFOLLOW))
    except OSError:
        return False
    with file:
        info = os.fstat(file.fileno())
        try:
            written = note(path).read_bytes()
        except FileNotFoundError:
            return False
        if not info.st_size or not written.startswith(note_text(info, key).encode()):
            return False
        # Closed again at once: an app can have more objects than a process may have open files.
        if copy is not None:
            with open(copy, "wb") as out:
                shutil.copyfileobj(file, out)
    return True


def replace(staged, path, key, source=""):
    """Put a finished file in its place. Its folder is locked."""
    os.replace(staged, path)
    written = staged.with_name(staged.name + ".from")
    written.write_text(note_text(path.stat(), key) + (f"{source}\n" if source else ""))
    os.replace(written, note(path))


def read_dependencies(depfile):
    rule = depfile.read_text().replace("\\\n", " ").replace("$$", "$")
    paths = rule.split(":", 1)[1]
    # Ordinary Make prerequisites need no per-character shell tokenization.
    if paths.isascii() and not re.search(r"[\\'\"\v\f\x1c-\x1f]", paths):
        return paths.split()
    return shlex.split(paths)


class Archive:
    """Keep one dependency manifest and archive per set of translation units."""

    def __init__(self, path, cc, sources, stack, hashes):
        self.tmp = staging(stack, path.parent)
        # GCC/Clang also create assembly and linker intermediates. Keep those
        # in the same owned lifetime as the objects, not the global /tmp tmpfs.
        self.env = dict(os.environ, TMPDIR=str(self.tmp.resolve()))
        self.started = time.time_ns()
        self.archive = path.with_name(path.name + ".a")
        self.manifest = path.with_name(path.name + ".json")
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
        library = self.tmp / "parts.a"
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
        saved = self.tmp / "parts.json"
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


def remove_orphans(folder, used):
    """Remove the objects of sources that are gone. The folder is locked. Generated sources
    lie in another place in each build, so the objects in USED stay."""
    for written in folder.glob("*.o.from"):
        _, source = (written.read_text() + "\n").split("\n")[:2]
        if source and not os.path.exists(source) and written.with_suffix("") not in used:
            written.with_suffix("").unlink(missing_ok=True)
            written.unlink()


PREPROCESSOR = {"-I", "-iquote", "-isystem", "-idirafter", "-include", "-imacros", "-D", "-U",
                "-Xpreprocessor"}


def code_flags(flags):
    """Leave out what has its effect in the preprocessed text. Packages such as GTK add
    -pthread, which only defines a macro here: programs with and without a window share the
    objects of the SDK."""
    kept, options = [], iter(flags)
    for flag in options:
        if flag in PREPROCESSOR:
            next(options)
        elif flag != "-pthread" and not flag.startswith(
                ("-I", "-D", "-U", "-Wp,", "-include", "-imacros", "--use-port=")):
            kept.append(flag)
    return kept


def tool_checksums(cc, env):
    """Hash the driver and its code generator and assembler, not only their versions. A
    toolchain updated in place invalidates old objects."""
    tools = []
    for name in [cc, *[run([cc, "-print-prog-name=" + name], check=True, stdout=subprocess.PIPE,
                           env=env).stdout.decode().strip() for name in ("cc1", "as")]]:
        resolved = shutil.which(name)
        if resolved:
            path = Path(resolved).resolve()
            tools.append([str(path), checksum(path)])
    return [tools, {key: env.get(key) for key in (
        "GCC_EXEC_PREFIX", "COMPILER_PATH", "LD_LIBRARY_PATH", "LD_PRELOAD",
        "SOURCE_DATE_EPOCH", "GCC_COMPARE_DEBUG")}]


@contextmanager
def objects(cc, sources, flags, tools, env, scratch, listing="-MD"):
    """Compile C sources that changed. SOURCES is a list of (source, place of its object),
    FLAGS gives the flags for a source, and TOOLS tells what the compiler is. The result has
    a copy of the object and the files read for each source, how many were compiled, and the
    number of jobs.

    Every source is preprocessed on every build. The key therefore covers actual
    header resolution, generated macros, time macros and system headers, not
    just the dependencies found by a previous compilation.
    """
    with ExitStack() as stack:
        tmp = Path(stack.enter_context(tempfile.TemporaryDirectory(dir=scratch)))
        env = dict(env, TMPDIR=str(tmp.resolve()))

        def copy(number):
            # The linker shows this name in messages.
            return tmp / str(number) / sources[number][1].name

        def examine(number):
            """Preprocess a source and take its object if that is still right."""
            copy(number).parent.mkdir(exist_ok=True)
            source, place = sources[number]
            preprocessed, depfile = tmp / f"{number}.i", tmp / f"{number}.d"
            # Preserve fall-through annotations used by warning/error policies.
            run([cc, *flags(source), "-E", "-CC", listing, "-MF", depfile, "-MT", "unit",
                 source, "-o", preprocessed], check=True, env=env)
            dependencies = read_dependencies(depfile)
            depfile.unlink()
            # The effect of search folders and macros is in the preprocessed text.
            digest = hashlib.sha256(json.dumps([config.result(), code_flags(flags(source))],
                                               sort_keys=True).encode())
            # Generated files lie in another folder in every build.
            digest.update(preprocessed.read_bytes().replace(os.fsencode(scratch), b""))
            key = digest.hexdigest()
            there = current(place, key, copy(number))
            if there:
                preprocessed.unlink()
            return number, key, there, dependencies

        def compile_one(unit):
            """Make the object of a source in its locked folder."""
            number, key, _, dependencies = unit
            source, place = sources[number]
            preprocessed = tmp / f"{number}.i"
            # Another build can have made it meanwhile.
            if not current(place, key, copy(number)):
                staged = stages[place.parent] / f"{number}.o"
                # Passing preprocessor options again is unnecessary and Clang diagnoses
                # them under -Werror.
                run([cc, *code_flags(flags(source)), "-c", "-x", "cpp-output", preprocessed,
                     "-o", staged], check=True, env=env)
                replace(staged, place, key, source)
                current(place, key, copy(number))
            preprocessed.unlink()
            return number, key, True, dependencies

        with parallel_jobs(len(sources)) as workers, \
                concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            # Submit first so a single worker also makes progress. Hash the
            # toolchain while other workers preprocess the largest units.
            config = pool.submit(tools)
            # Largest translation units start first.
            ordered = sorted(range(len(sources)), reverse=True,
                             key=lambda number: Path(sources[number][0]).stat().st_size)
            for _ in range(3):
                begun = time.time_ns()
                units = list(pool.map(examine, ordered))
                missing = [unit for unit in units if not unit[2]]
                if missing:
                    folders = {sources[unit[0]][1].parent for unit in missing}
                    with locked(folders), ExitStack() as staged_in:
                        for changing in folders:
                            remove_orphans(changing, {place for _, place in sources})
                        stages = {changing: staging(staged_in, changing) for changing in folders}
                        units = [unit for unit in units if unit[2]]
                        units += pool.map(compile_one, missing)
                # Check shared headers once, after the final unit has finished.
                changed = [dep for dep in {dep for unit in units for dep in unit[3]}
                           if newer(dep, begun)]
                if not changed:
                    break
            config.result()  # Propagate tool failures even for link-only plans.
        refuse_changes(changed)
        read = {number: dependencies for number, _, _, dependencies in units}
        yield [(copy(number), read[number]) for number in range(len(sources))], len(missing), workers


def native(folder, plan, scratch):
    """Compile current C inputs once; retain the driver's link order and flags. The plan
    names the object of each source; others go to FOLDER."""
    started = time.monotonic()
    argv, generated = list(plan[0]), plan[1]
    # Drivers that own the generated service prelude name its entry units.
    # Generic native plans still apply their explicitly supplied header to all
    # inputs. Only entry units should depend on an app's service registration.
    prelude = set(plan[2]) if len(plan) > 2 and plan[2] is not None else None
    places = plan[3] if len(plan) > 3 else {}
    flags, sources = [], []
    paired = PREPROCESSOR | {"-B", "-isysroot", "--sysroot"}
    index = 1
    while index < len(argv):
        arg = argv[index]
        if arg in paired:
            flags.append(argv[index:index + 2])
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
            flags.append([arg])
        index += 1

    def unit_flags(source):
        skipped = ["-include", generated] if prelude is not None and source not in prelude else None
        return [word for flag in flags if flag != skipped for word in flag]

    def place(source):
        name = os.path.relpath(source).replace("../", "").replace("/", ".")
        return Path(places.get(source) or folder / (name[:-2] + ".o"))

    env = dict(os.environ)
    with objects(argv[0], [(source, place(source)) for _, source in sources], unit_flags,
                 lambda: tool_checksums(argv[0], env), env, scratch) as (units, compiled, workers), \
            tempfile.TemporaryDirectory(dir=scratch) as tmp:
        for (position, _), (copy, _) in zip(sources, units):
            argv[position] = str(copy)
        prepared = time.monotonic()
        run(argv, check=True, env=dict(env, TMPDIR=tmp))
        if os.environ.get("ZIRAN_BUILD_TIMINGS") == "1":
            print(f"native-build: units={len(sources)} "
                  f"reused={len(units) - compiled} jobs={workers} "
                  f"compile={prepared - started:.3f}s "
                  f"link={time.monotonic() - prepared:.3f}s", file=sys.stderr)


SDK = Path(os.path.abspath(__file__)).parents[1]
MARKS = ("zx-package.json", "ziran.toml", ".git", "../../.ziran-installed")


def part_place(source, target, project):
    """Where the object of a source stays. driver/parts.c has the same rule."""
    source, sdk_build = Path(os.path.abspath(source)), SDK / (os.environ.get("BUILD_DIR") or "build")
    if source.is_relative_to(SDK):
        name = source.relative_to(SDK)
        build = sdk_build
        if name.parts[0] == "modules" and len(name.parts) > 2:
            module = Path(*name.parts[:2])
            name = name.relative_to(module)
            build = SDK / module / "build" if sdk_build == SDK / "build" else sdk_build / module
    else:
        owner = next((folder for folder in source.parents
                      if any((folder / mark).exists() for mark in MARKS)), None)
        if owner is None:
            owner = Path(project) if source.is_relative_to(project) else source.parent
        build, name = owner / "build", source.relative_to(owner)
    folder = build / "parts" / target
    if not folder.exists():
        folder.mkdir(parents=True, exist_ok=True)
        # Git must not see it in a project that doesn't say so itself.
        if not (build / ".gitignore").exists():
            (build / ".gitignore").write_text("*\n")
    return folder / (str(name.with_suffix(".o")).replace("/", "."))


def web_objects(plan):
    """Compile C for the browser. A copy of each object goes to OUT, in the order of the
    sources, and the result lists the files that each one read."""
    sources = [(source, part_place(source, plan["target"], plan["project"])) for source in plan["sources"]]
    out = Path(plan["out"])
    with objects(plan["compiler"], sources, lambda source: plan["flags"], lambda: plan["tool"],
                 dict(os.environ), str(out), plan["listing"]) as (units, _, _):
        for number, (copy, _) in enumerate(units):
            os.replace(copy, out / f"{number}.o")
        json.dump([dependencies for _, dependencies in units], sys.stdout)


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


def read_times_work(folder):
    """Whether the disk of FOLDER notes when a file was last read."""
    probe = folder / "probe"
    probe.write_bytes(b"x")
    os.utime(probe, (0, 0))
    probe.read_bytes()
    return probe.stat().st_atime_ns != 0


@contextmanager
def thinlto(folder, tmp, identity, units):
    """Give the options with which the linker keeps the optimized code of each module. Other
    linkers and options, which IDENTITY stands for, must not find it. FOLDER is locked."""
    lto = folder / 'thinlto'
    identity = hashlib.sha256(json.dumps(identity).encode()).hexdigest()
    if lto.is_dir() and not current(lto / 'linker', identity):
        shutil.rmtree(lto)
    if not lto.is_dir():
        lto.mkdir()
        (tmp / 'linker').write_text(identity)
        replace(tmp / 'linker', lto / 'linker', identity)
    before = list(lto.glob('llvmcache-*'))
    for entry in before:
        os.utime(entry, (0, 0))
    yield ['-Wl,--thinlto-cache-dir=' + str(lto.resolve()),
           '-Wl,--thinlto-cache-policy=prune_after=0s:cache_size=0%:cache_size_files=0']
    # What this link did not read belongs to an older version of the program.
    if read_times_work(tmp):
        unused = [entry for entry in before if not entry.stat().st_atime_ns]
    else:
        unused = before if len(before) > 2 * units else []
    for entry in unused:
        entry.unlink()


def native_units(folder, plan, assembly=False):
    """Keep the bitcode of each module, then optimize the complete app with ThinLTO.

    The relocatable result preserves the existing native host/provider linker
    contract. Binding constants and cross-module calls remain visible to the
    optimizing link; splitting emission must not disable cross-module analysis.
    FOLDER belongs to one program and holds only what its last build used.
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
    configuration = json.dumps([compiler, str(tool), checksum(tool)]).encode()
    started = time.monotonic()
    with locked([folder]), parallel_jobs(len(files)) as workers, ExitStack() as stack:
        tmp = staging(stack, folder)
        env = dict(os.environ, TMPDIR=str(tmp.resolve()))

        def compile_one(item):
            position, name = item
            source = directory / name
            key = hashlib.sha256(configuration + checksum(source).encode()).hexdigest()
            # ThinLTO bitcode named as an object: clang hands .o files to the
            # linker, but compiles .bc inputs again on every link.
            obj = folder / (source.stem + '.o')
            reused = current(obj, key)
            if not reused:
                staged = tmp / obj.name
                run([*compiler, '-flto=thin', '-c', str(source), '-o', str(staged)],
                    check=True, env=env)
                replace(staged, obj, key)
            return position, str(obj), reused, key

        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            ordered = sorted(enumerate(files),
                             key=lambda item: (directory / item[1]).stat().st_size,
                             reverse=True)
            compiled = sorted(pool.map(compile_one, ordered))
        prepared = time.monotonic()
        # Keep the relocatable link, never the final executable. The host,
        # providers and application metadata are still linked independently.
        # clang gives -mllvm options to its own code generation only, and the cache of
        # the linker does not know about them.
        passed = [value for flag, value in zip(compiler, compiler[1:]) if flag == '-mllvm']
        linking = [flag for before, flag in zip([None, *compiler], compiler)
                   if '-mllvm' not in (before, flag)]
        linking += ['-Wl,-mllvm,' + value for value in passed]
        objects = [obj for _, obj, _, _ in compiled]
        def link_command(jobs):
            return [*linking, '-flto=thin', '-fuse-ld=' + str(linker), '-nostdlib', '-r',
                    '-Wl,--threads=' + str(jobs), '-Wl,--thinlto-jobs=' + str(jobs)]

        # Assembly and binary links must never reuse one another's outputs.
        if assembly:
            assembly_listing(link_command(workers), objects, files, output, env)
            return
        # Thread limits schedule the same link, so they don't belong to the key.
        linker_digest = checksum(linker)
        key = hashlib.sha256(json.dumps([link_command(1), linker_digest, objects,
                                         [key for _, _, _, key in compiled]]).encode())
        combined = folder / 'linked.o'
        hit = current(combined, key.hexdigest())
        if not hit:
            staged = tmp / 'linked.o'
            with thinlto(folder, tmp, [linker_digest, passed], len(files)) as options:
                run([*link_command(workers), *options, *objects, '-o', str(staged)],
                    check=True, env=env)
            replace(staged, combined, key.hexdigest())
        # Editing an output must never change what stays here, so do not hard-link it.
        with tempfile.TemporaryDirectory(dir=Path(output).parent) as linked:
            staged = Path(linked) / 'app.o'
            shutil.copyfile(combined, staged)
            os.replace(staged, output)
        wanted = {name for obj in [*map(Path, objects), combined]
                  for name in (obj.name, note(obj).name)}
        for path in folder.iterdir():
            if path.is_file() and path.name not in wanted:
                path.unlink()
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


def compile_steady(groups, stack, workers, attempts):
    """Compile the archives of GROUPS again when a file changed meanwhile: their
    units could have been built from different versions of one header."""
    for _ in range(attempts):
        hashes = {}
        archives = {key: Archive(key, cc, sources, stack, hashes)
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


def build(path, output, cc, sources, link_flags):
    """Link OUTPUT from SOURCES, whose objects stay in PATH.a."""
    with locked([path.parent]), ExitStack() as stack:
        archive = compile_steady({path: (cc, sources)}, stack, worker_limit(), 3)[path]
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


def providers(plan):
    """Build libraries in the folders of their modules, in the driver's order."""
    with locked(Path(item[0]).parent for item in plan), ExitStack() as stack:
        # Another build may have made some of them while this one waited.
        work = [(Path(output), cc, sources, flags, key)
                for output, cc, sources, flags, key in plan
                if not current(Path(output), key)]
        # The driver has noted the libraries by the sources it read, so
        # changed ones would get the wrong note.
        archives = compile_steady({path: (cc, sources) for path, cc, sources, _, _ in work},
                                  stack, worker_limit(), 1)
        for path, _, _, flags, key in work:
            staged = archives[path].tmp / path.name
            link(archives[path], staged, flags)
            if not staged.stat().st_size:
                raise ValueError(f"empty native library {path}")
            replace(staged, path, key)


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
    if sys.argv[1] == "--web-objects":
        web_objects(json.loads(Path(sys.argv[2]).read_text()))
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
        providers(json.loads(Path(sys.argv[2]).read_text()))
    elif sys.argv[1] == "--native":
        native(Path(sys.argv[2]), json.loads(Path(sys.argv[3]).read_text()),
               Path(sys.argv[3]).parent)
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
