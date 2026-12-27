"""Observe native child exit statuses in the private Bionic PID namespace."""

import os
from pathlib import Path
import resource
import subprocess
import sys


def observe(main):
    # LP32 Bionic requires small process IDs. A target running as PID 1 can
    # ignore a fatal signal and exit 127 instead. Let Python reap every child
    # directly, preserving the distinction between a signal and an exit code.
    if sys.argv[1:] == ['--observe']:
        if os.getpid() != 1:
            raise RuntimeError('Expected an isolated PID namespace')
        resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
        main()
    else:
        subprocess.run(['unshare', '--user', '--map-current-user', '--pid', '--fork',
                        sys.executable, '-B', Path(sys.argv[0]).resolve(), '--observe'], check=True)
