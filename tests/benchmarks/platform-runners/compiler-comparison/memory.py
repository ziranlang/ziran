"""Separate RSS probe. Fork from a small C program to avoid Python's RSS floor."""
from compare import HOST, TOOLS, digest, inputs, command
from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile

PROBE = r'''
#include <stdio.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
int main(int argc, char **argv) {
  if (argc < 3) return 1;
  pid_t pid = fork();
  if (pid < 0) return 2;
  if (!pid) {
    execvp(argv[2], argv + 2);
    _exit(127);
  }
  struct rusage u;
  int status;
  if (wait4(pid, &status, 0, &u) != pid || status) return 3;
  FILE *f = fopen(argv[1], "w");
  if (!f) return 4;
  fprintf(f, "%ld\n", u.ru_maxrss);
  return fclose(f) != 0;
}
'''


def main():
    guest = Path(sys.argv[1]).resolve()
    data = dict(host=digest(HOST), guest=digest(guest), cpu=sorted(os.sched_getaffinity(0)), kib={})
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        meter = work / 'meter'
        subprocess.run(['cc', '-x', 'c', '-', '-o', meter], input=PROBE, text=True, check=True)
        for label, src, _ in inputs(work):
            if label not in ('fixture', 'checker'):
                continue
            samples = data['kib'][label] = {t: [] for t in TOOLS}
            for r in range(3):
                for tool in TOOLS[3*r:] + TOOLS[:3*r]:
                    with tempfile.TemporaryDirectory(dir=work) as folder:
                        env = dict(os.environ, ZIRAN_ROOT=str(Path.cwd()), XDG_CACHE_HOME=folder,
                                   ZIRAN_COMPILER_PROFILE='0')
                        dest = Path(folder) / ('out.zx' if tool.startswith('Ziran') else 'out')
                        log = Path(folder) / 'rss'
                        subprocess.run([meter, log, *command(tool, src, dest, guest)],
                                       env=env, stdout=subprocess.DEVNULL, check=True)
                        samples[tool].append(int(log.read_text()))
                print(label, r + 1, flush=True)
    assert digest(HOST) == data['host']
    with Path(sys.argv[2]).open('x') as f:
        json.dump(data, f, indent=2)
        f.write('\n')


if __name__ == '__main__':
    main()
