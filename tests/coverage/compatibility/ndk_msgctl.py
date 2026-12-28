"""Compare queue control with Bionic in a private IPC namespace with mapped IDs."""

import ndk_io
import ndk_messages
import ndk_msgctl_cases

SUITES = (ndk_msgctl_cases,)
INPUTS = (*SUITES, ndk_io, ndk_messages)
LIBRARIES = {}
MODULE_INPUTS = ndk_messages.MODULE_INPUTS


def groups():
    return ndk_io.groups(SUITES)


def program():
    # Each reference enters its own user and IPC namespaces before touching
    # any queues. IPC_SET requires the caller's UID and GID to be mapped.
    source = ndk_io.program(SUITES)
    start = 'int main(void) {'
    if source.count(start) != 1:
        raise ValueError('Missing queue probe entry point')
    return source.replace(start, start + '''
#ifdef __BIONIC__
    unsigned uid = getuid(), gid = getgid();
    if (unshare(CLONE_NEWUSER | CLONE_NEWIPC)) return 80;
    if (!map_id("/proc/self/uid_map", uid) || !write_map("/proc/self/setgroups", "deny") ||
        !map_id("/proc/self/gid_map", gid) || getuid() != uid || getgid() != gid) return 84;
#endif''')


def parse(text):
    return ndk_io.parse(text, SUITES)


def verify():
    import os
    from pathlib import Path
    import tempfile

    from native import inventory
    import ndk_behavior as behavior
    import ndk_targets as targets

    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    checks = groups()
    with tempfile.TemporaryDirectory(prefix='ndk-msgctl-') as folder:
        src, image, exe = (Path(folder) / ('calls' + suffix) for suffix in ('.c', '.zx', ''))
        src.write_text(program())
        refs = {}
        for abi in targets.HOST:
            behavior.reference_inputs(tools, None, abi)
            refs[abi] = targets.build(tools, abi, src, set(checks))
        behavior.command(behavior.COMPILER, 'source', src, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', exe)
        raw, _ = targets.host_runs(refs, behavior.RUNNER, image, exe, 0)
        results = {key: parse(text) for key, text in raw.items()}
        for key, result in results.items():
            failed = [case for case, ok in zip(checks['msgctl'], result['msgctl'], strict=True) if not ok]
            print(key, len(result['msgctl']) - len(failed), 'of', len(checks['msgctl']), 'passed')
            if failed:
                print('Failed checks:', ', '.join(failed))
        # Preserve every i686 mismatch in the diagnostic output. This check
        # does not publish a timing or credit either ABI in the inventory.
        if any(not all(results[key]['msgctl']) for key in (targets.X64, 'zx', 'native')):
            raise ValueError('Queue controls differ from x86-64 Bionic')


if __name__ == '__main__':
    verify()
