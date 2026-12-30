"""Share the web build CPU budget across tests and their compiler processes."""

import os


def web_workers(files, environment, cpus=None):
    """Budget parallelism across files and within each web tool invocation."""
    def limit(name, default):
        value = environment.get(name, str(default))
        if not value.isdecimal() or int(value) < 1:
            raise SystemExit(f"{name} must be a positive integer")
        return int(value)

    if cpus is None:
        cpus = len(os.sched_getaffinity(0)) if hasattr(os, "sched_getaffinity") else os.cpu_count() or 1
    budget = min(4, cpus)
    workers = min(max(1, files), budget, limit("ZIRAN_TEST_JOBS", 2))
    share = budget // workers
    web = environment.copy()
    for name in ("EMCC_CORES", "BINARYEN_CORES"):
        web[name] = str(min(share, limit(name, share)))
    return workers, web
