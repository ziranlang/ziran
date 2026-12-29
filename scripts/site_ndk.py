"""Validate the measured API 35 inventory and render the native API checks."""

from collections import Counter, defaultdict
from hashlib import sha256
from html import escape
import re
import sys
import json
from pathlib import Path
from statistics import median

ROOT = Path(__file__).resolve().parents[1]
HERE = ROOT / 'tests/coverage/compatibility'
REPORT = ROOT / 'site/assets/android-ndk-coverage.json'
EXTENSIONS = REPORT.with_name('android-ndk-extensions.json')
POSIX = REPORT.with_name('android-ndk-posix.json')
IO = REPORT.with_name('android-ndk-io.json')

sys.path.insert(0, str(HERE))
try:
    import ndk_behavior as behavior
    import ndk_targets as targets
    import ndk_extensions as extensions
    import ndk_posix as posix
    import ndk_io
    import ndk_console
    import ndk_quick
    import ndk_storage
    import ndk_storeops
    import ndk_storekernel
    import ndk_waitops
    import ndk_pwait2
    import ndk_readiness
    import ndk_sync
    import ndk_memstreams
    import ndk_pipes
    import ndk_filelocks
    import ndk_splices
    import ndk_timers
    import ndk_finalizers
    import ndk_threadexit
    import ndk_environ
    import ndk_environment
    import ndk_memfd
    import ndk_sockets
    import ndk_socketops
    import ndk_listeners
    import ndk_accounts
    import ndk_cxxabi
    import ndk_assertions
    import ndk_ioctl
    import ndk_ifrelease
    import ndk_logmask
    import ndk_nodes
    import ndk_volumes
    import ndk_metadata
    import ndk_notify
    import ndk_watchqueues
    import ndk_watchadd
    import ndk_senders
    import ndk_sigdelivery
    import ndk_processkill
    import ndk_msgctl
    import ndk_messages
    import ndk_libstate
    import ndk_resstate
    import ndk_properties
    import ndk_engine
    import ndk_engine_reference as engine_reference
    import ndk_datasource
    import ndk_datasource_reference as datasource_reference
    import ndk_extractor
    import ndk_extractor_reference as extractor_reference
    import ndk_g711
    import ndk_g711_reference as g711_reference
    import ndk_mediaformat
    import ndk_mediaformat_reference as media_reference
    import ndk_configmatch
    import ndk_configmatch_reference as configmatch_reference
    import ndk_looper
    import ndk_looper_reference as looper_reference
    import ndk_obb
    import ndk_obb_reference as obb_reference
    import ndk_sharedmem
    import ndk_sharedmem_reference as sharedmem_reference
    import ndk_qualifiers
    import ndk_qualifiers_reference as qualifier_reference
    import ndk_limits
    import ndk_namedsem
    import ndk_hostfile
    import ndk_logins
    import ndk_intervals
    import ndk_signal_stack
    import ndk_mappings
    import ndk_self_vectors
    import ndk_pages
    import ndk_segments
    import ndk_shmctl
    import ndk_semctl
    import ndk_semops
    import ndk_system
    import ndk_interfaces
    import ndk_ttypairs
    import ndk_ttycontrols
    import ndk_alignment
    import ndk_usable
    import ndk_machine
    import ndk_prctl
    import ndk_schedset
    import ndk_printq
    import ndk_rrtext
    import ndk_regex
    import ndk_numeric
    import ndk_services
    import ndk_diagnostics
    import ndk_err
    import ndk_errx
    import ndk_verr
    import ndk_verrx
    import ndk_zones
    import ndk_calendar
    import ndk_aeabi
    import ndk_armatomics
    import ndk_time64
    import ndk_pathparts
    import ndk_pagealloc
    import ndk_rawcalls
    import ndk_lp32locks
    import ndk_rawactions
    import ndk_rawmapping
    import ndk_rawsignals
    import ndk_rawsockets
    import ndk_rawconnect
    import ndk_rawcreate
    import ndk_rawtimers
    import ndk_rawaffinity
    import ndk_rawcpu
    import ndk_rawadvice
    import ndk_rawfds
    import ndk_rawwaits
    import ndk_back
    import ndk_filenames
    import ndk_priorities
    import ndk_randomdraws
    import ndk_randomflags
    import ndk_questions
    import ndk_loc
    import ndk_pathlimits
    import ndk_hostnames
    import ndk_deflate
    import ndk_codetables
    import ndk_trees
    import ndk_inflate
    import ndk_objects
    import ndk_records
    import ndk_signals
    import ndk_files
    import ndk_fileops
    import ndk_linkmeta
    import ndk_zlib
    import ndk_gzip
    import ndk_special
    import ndk_traps
finally:
    sys.path.pop(0)


SYSTEM_REFERENCES = {
    ndk_configmatch: configmatch_reference,
    ndk_looper: looper_reference,
    ndk_obb: obb_reference,
    ndk_sharedmem: sharedmem_reference,
    ndk_qualifiers: qualifier_reference,
    ndk_datasource: datasource_reference,
    ndk_extractor: extractor_reference,
    ndk_g711: g711_reference,
    ndk_mediaformat: media_reference,
    ndk_engine: engine_reference,
}
# Each system program records all guest headers. Require the files that
# implement the measured calls, including internal policy and page checks.
WAV_INPUTS = ('android_system.py', 'media/__g711.h', 'media/NdkMediaExtractor.h', 'media/NdkMediaDataSource.h',
              'media/NdkMediaFormat.h', 'media/NdkMediaError.h', '__ssize.h', '__file_types.h', 'stdbool.h')
SYSTEM_INPUTS = {
    ndk_configmatch: ('android_system.py', 'android/configuration.h', 'android/__configuration_match.h'),
    ndk_looper: ('android_system.py', 'android/looper.h', 'sys/epoll.h', 'sys/eventfd.h',
                 '__fd_channels.h', '__fd_io.h', 'poll.h', 'time.h', *ndk_looper.MODULE_INPUTS),
    ndk_obb: ('android_system.py', 'android/obb.h', 'fcntl.h', 'unistd.h', '__fd_io.h',
              '__descriptors.h', '__filesystem.h', '__paths.h', '__file_types.h'),
    ndk_sharedmem: ('android_system.py', 'android/sharedmem.h', '__page_state.h', '__page_control.h',
                    '__fd_io.h', '__paths.h', 'linux/memfd.h'),
    ndk_qualifiers: ('android_qualifiers.py', 'android/configuration.h'),
    ndk_engine: ('android_system.py', 'android_engine.py', '__android_engine.h', 'stddef.h',
                 'SLES/OpenSLES.h', 'SLES/OpenSLES_Android.h', 'OMXAL/OpenMAXAL.h',
                 'OMXAL/OpenMAXAL_Android.h'),
    ndk_datasource: (*WAV_INPUTS, 'pthread.h', '__pthread_locks.h'),
    ndk_extractor: (*WAV_INPUTS, 'fcntl.h', 'unistd.h', '__fd_io.h', '__descriptors.h', '__filesystem.h', '__paths.h'),
    ndk_g711: ('android_system.py', 'media/NdkMediaCodec.h', 'media/__g711.h', 'media/NdkMediaFormat.h',
               'media/NdkMediaError.h', '__file_types.h', '__ssize.h', 'stdbool.h', 'strings.h',
               '__clock_wait.h', '__clock_read.h', '__timespec.h', *ndk_g711.MODULE_INPUTS),
    ndk_mediaformat: ('android_system.py', 'media/NdkMediaFormat.h', 'media/NdkMediaError.h', 'stdbool.h'),
}
SOCKETS_PROBES = (ndk_sockets, ndk_socketops, ndk_listeners)
PIPES_PROBES = (ndk_pipes, ndk_filelocks, ndk_splices)
NOTIFY_PROBES = (ndk_notify, ndk_watchqueues, ndk_watchadd)
SENDERS_PROBES = (ndk_senders, ndk_sigdelivery, ndk_processkill)
FILE_PROBES = (ndk_files, ndk_fileops, ndk_linkmeta)
STORAGE_PROBES = (ndk_storage, ndk_storeops, ndk_storekernel)
READINESS_PROBES = (ndk_readiness, ndk_waitops, ndk_pwait2)


ARM64_DEVICE = dict(abi='arm64-v8a', machine='aarch64', api=33, model='Pixel 4a', transport='wireless')
ARM64_PROGRAMS = {'base': None, 'extensions': extensions, 'posix': posix, 'io': ndk_io}


def _inventory(rows):
    pin = json.loads((HERE / 'android-ndk.json').read_text())
    positions = {row['id']: index for index, row in enumerate(rows)}
    if (len(rows) != pin['total'] or len(positions) != len(rows)
            or sha256(('\n'.join(positions) + '\n').encode()).hexdigest() != pin['sha256']):
        raise ValueError('Incomplete or changed NDK inventory')
    # The comparison routines select exports without their version suffix.
    # A sparse capture must identify exactly the same row as a full scan.
    if len({entry.partition('@@')[0] for entry in positions}) != len(rows):
        raise ValueError('Ambiguous versioned NDK export')
    return pin, positions


def validate(report, *, probe=None):
    _validate(report, probe, *_inventory(report['results']))


def _validate(report, probe, pin, positions):
    if report['name'] != 'android-ndk' or any(report[key] != value for key, value in pin.items()):
        raise ValueError('Incomplete or changed NDK inventory')
    rows = report['results']
    # Recompute statuses from each executor's measured values and the original
    # argument vectors. Importing the comparison code never builds or runs a probe.
    abis = report['abis']
    system_reference = SYSTEM_REFERENCES.get(probe)
    lp32_header = {ndk_time64: 'time64.h', ndk_pathparts: 'libgen.h'}.get(probe)
    lp32 = lp32_header is not None or probe in (ndk_pagealloc, ndk_rawcalls, ndk_rawsignals,
                                               ndk_rawsockets, ndk_rawconnect, ndk_rawcreate,
                                               ndk_rawwaits, ndk_rawtimers, ndk_rawaffinity, ndk_rawcpu, ndk_rawfds,
                                               ndk_lp32locks, ndk_rawactions, ndk_rawmapping)
    controls = probe in (ndk_msgctl, ndk_semctl, ndk_shmctl)
    if 'i686_ipc_diagnostic' in report and (not controls or abis != [targets.X64]):
        raise ValueError('Unexpected i686 IPC diagnostic')
    if controls:
        if abis == [targets.X64]:
            behavior.ndk_mapped_ipc.check_ia32_diagnostic(probe, report.get('i686_ipc_diagnostic'))
            if (report['inputs'].get(targets.X86) != behavior.archive_pins(probe, targets.X86) or
                    not re.fullmatch('[0-9a-f]{64}', report['artifacts'].get(targets.X86, ''))):
                raise ValueError('Missing i686 IPC reference evidence')
        elif abis != list(targets.HOST):
            raise ValueError('Invalid IPC control reference targets')
    elif probe is ndk_segments:
        if abis != list(targets.HOST):
            raise ValueError('Shared memory requires both private x86 namespace references')
    elif probe is ndk_rawadvice:
        probe.check_inventory(dict(symbols=positions))
        if (abis != [targets.X86] or any(key in report[section] for section in ('inputs', 'artifacts')
                for key in (targets.X64, targets.ARM, 'aarch64-linux-android', 'moto_capture'))):
            raise ValueError('Raw file advice requires only the i686 reference')
    elif probe in (ndk_aeabi, ndk_armatomics):
        if abis != [targets.ARM]:
            raise ValueError('ARM-specific helpers require only the ARMv7 reference')
    elif system_reference:
        if abis != [targets.ARM]:
            raise ValueError('System libraries require the physical ARMv7 reference alone')
    elif lp32:
        if abis != [targets.X86, targets.ARM]:
            raise ValueError(f'{probe.__name__} requires exactly the two LP32 references')
    elif abis == [targets.ARM64]:
        if (probe not in ARM64_PROGRAMS.values() or
                set(report['artifacts']) != {'calls.c', 'calls.zx', 'calls', targets.ARM64, 'arm64_capture'} or
                any(key in report['inputs'] for key in (*targets.HOST, targets.ARM)) or
                not re.fullmatch('[0-9a-f]{64}', report['artifacts']['arm64_capture'])):
            raise ValueError('Invalid physical ARM64 reference')
    elif abis not in (list(targets.HOST), [*targets.HOST, targets.ARM]):
        raise ValueError('Invalid set of measured NDK targets')
    if probe is ndk_traps and abis != list(targets.HOST):
        raise ValueError('Explicit traps require x86 references')
    device = report['device']
    if targets.ARM in abis:
        if (not isinstance(device, dict) or device.get('abi') != 'armeabi-v7a' or
                device.get('model') != 'Moto e6 play' or type(device.get('api')) is not int or device['api'] <= 0):
            raise ValueError('Missing or inconsistent physical ARM reference')
    elif targets.ARM64 in abis:
        if device != ARM64_DEVICE:
            raise ValueError('Missing or inconsistent physical ARM64 reference')
    elif device is not None:
        raise ValueError('Missing or inconsistent physical ARM reference')
    if probe in (ndk_aeabi, ndk_armatomics):
        if (device['api'] != 28 or not re.fullmatch('[0-9a-f]{64}', report['artifacts'].get('moto_capture', ''))
                or any(abi in report[section] for abi in targets.HOST for section in ('inputs', 'artifacts'))):
            raise ValueError('Invalid physical ARM helper reference')
    if lp32:
        if (device['api'] != 28
                or (lp32_header and report['inputs'].get('ndk/' + lp32_header) != probe.HEADER)
                or not re.fullmatch('[0-9a-f]{64}', report['artifacts'].get('moto_capture', ''))):
            raise ValueError(f'Invalid LP32 {probe.__name__} reference')
    program = probe.program() if probe else behavior.program()
    if system_reference:
        physical_source = system_reference.device_program().encode()
        filename = probe.__name__.removeprefix('ndk_') + '.c'
        if (device['api'] != 28 or report['inputs'].get(targets.ARM) != system_reference.REFERENCE_INPUTS
                or report['artifacts'].get(filename) != sha256(physical_source).hexdigest()
                or not re.fullmatch('[0-9a-f]{64}', report['artifacts'].get('moto_capture', ''))):
            raise ValueError(f'Invalid system {Path(system_reference.LIBRARY).name} reference')
    elif any(report['inputs'][abi] != behavior.archive_pins(probe, abi) for abi in abis):
        raise ValueError('NDK reference archives or probes changed')
    if (report['artifacts']['calls.c'] != sha256(program.encode()).hexdigest()
            or any(not re.fullmatch('[0-9a-f]{64}', report['artifacts'][key]) for key in [*abis, 'calls.zx', 'calls'])):
        raise ValueError('NDK reference archives or probes changed')
    expected = {'ziran-compile', 'ziran-run', 'native.py', 'ndk_behavior.py', 'ndk_targets.py',
                'ndk_conversions.py', 'ndk_process.py', 'ndk_stdio.py', 'stdio.h', 'stdlib.h', 'string.h', 'math.h'}
    if targets.ARM64 in abis:
        expected.update(('android_arm64.py', 'android_arm64_pair.py', 'ndk_arm64_reference.py', 'android-ndk.json'))
    if probe:
        modules = getattr(probe, 'INPUTS', probe.SUITES)
        if system_reference:
            expected.update((Path(system_reference.__file__).name, 'compiled_main.c', 'stdint.h'))
            expected.update(Path(module.__file__).name for module in getattr(system_reference, 'INPUTS', ()))
            expected.update(SYSTEM_INPUTS[probe])
        elif probe is ndk_armatomics:
            expected.update(('android_lp32.py', 'sys/atomics.h', 'compiled_main.c', 'errno.h'))
        elif probe is ndk_aeabi:
            expected.update(('android_lp32.py', '__aeabi.h', 'compiled_main.c', 'stddef.h', 'string.h'))
        elif probe is ndk_rawadvice:
            expected.update(('android_lp32.py', 'compiled_main.c', '__fd_space.h', '__descriptors.h',
                             '__fd_io.h', '__filesystem.h', '__paths.h', 'fcntl.h', 'sys/stat.h', 'unistd.h', 'errno.h'))
        elif probe is ndk_lp32locks:
            expected.update(('android_lp32.py', 'compiled_main.c', 'pthread.h', '__pthread_locks.h',
                             '__sync_deadline.h', 'time.h', '__clock_wait.h', '__timespec.h', 'errno.h',
                             *probe.MODULE_INPUTS))
        elif probe is ndk_rawmapping:
            expected.update(('android_lp32.py', '__page_state.h', '__fd_io.h'))
        elif probe is ndk_rawtimers:
            expected.update(('android_lp32.py', 'compiled_main.c', 'time.h', 'signal.h', 'errno.h', '__sigval.h',
                             '__clockid.h', '__clock_timer.h', '__timespec.h', '__host_info.h', *probe.MODULE_INPUTS))
        elif probe in (ndk_rawaffinity, ndk_rawcpu):
            expected.update(('android_lp32.py', 'compiled_main.c', 'sched.h', 'unistd.h', '__identity.h',
                             'errno.h', '__host_info.h', 'string.h', *probe.MODULE_INPUTS))
        elif probe is ndk_rawfds:
            expected.update(('android_lp32.py', 'compiled_main.c', 'unistd.h', 'errno.h', 'sys/socket.h', 'sys/ioctl.h',
                             'fcntl.h', '__descriptors.h', '__fd_channels.h', '__fd_io.h', '__fd_socket.h',
                             '__terminal.h', '__socket_messages.h'))
        elif probe in (ndk_rawsockets, ndk_rawconnect, ndk_rawcreate):
            expected.update(('android_lp32.py', 'compiled_main.c', 'unistd.h', 'errno.h', 'sys/socket.h', 'sys/un.h',
                             'fcntl.h', '__descriptors.h', '__fd_channels.h', '__fd_io.h', '__fd_socket.h',
                             '__socket_names.h', '__socket_messages.h'))
        elif probe is ndk_rawwaits:
            expected.update(('android_lp32.py', 'compiled_main.c', 'unistd.h', 'errno.h', 'signal.h', '__signal_mask.h',
                             '__signal_wait.h', '__sigset.h', 'poll.h', 'sys/epoll.h', 'sys/select.h', '__fd_timer.h',
                             '__fd_channels.h', '__descriptors.h', 'time.h', '__clock_wait.h', '__clock_read.h',
                             '__timespec.h', *probe.MODULE_INPUTS))
        elif probe in (ndk_rawsignals, ndk_rawactions):
            expected.update(('android_lp32.py', 'compiled_main.c', 'unistd.h', '__identity.h', 'errno.h', 'signal.h',
                             '__signal_mask.h', '__signal_wait.h', '__signal_calls.h', '__signal_queue.h', '__sigset.h',
                             '__signal_core.h', 'time.h', '__clock_wait.h', '__timespec.h', *probe.MODULE_INPUTS))
        elif probe is ndk_rawcalls:
            expected.update(('android_lp32.py', 'compiled_main.c', 'unistd.h', '__identity.h', 'errno.h',
                             'sys/resource.h', '__resources.h', '__host_info.h', '__filesystem.h', '__paths.h',
                             'fcntl.h', '__descriptors.h', '__fd_io.h', 'sys/stat.h', 'sys/vfs.h', *probe.MODULE_INPUTS))
        elif probe is ndk_pagealloc:
            expected.update(('android_lp32.py', 'unistd.h', '__host_info.h', '__sysconf.h', *probe.MODULE_INPUTS))
        elif lp32_header:
            expected.update(('android_lp32.py', lp32_header, 'compiled_main.c', 'stdint.h', 'errno.h'))
        elif targets.ARM64 not in abis:
            expected.add('android_ndk.py')
        expected.update(('android-ndk.json', Path(probe.__file__).name))
        expected.update(Path(module.__file__).name for module in modules)
        if probe in (
            ndk_special, ndk_traps, ndk_objects, ndk_signals, ndk_console, ndk_quick,
            *STORAGE_PROBES, *READINESS_PROBES, ndk_sync, ndk_memstreams, *PIPES_PROBES, ndk_timers,
            ndk_finalizers, ndk_threadexit, ndk_environment, ndk_environ, ndk_memfd, *SOCKETS_PROBES, ndk_accounts, ndk_numeric,
            ndk_services, ndk_diagnostics, ndk_err, ndk_errx, ndk_verr, ndk_verrx, ndk_zones,
            ndk_calendar, ndk_time64, ndk_pathparts, ndk_pagealloc, ndk_rawcalls, ndk_rawsignals,
            ndk_rawactions, ndk_rawmapping, ndk_lp32locks,
            ndk_rawsockets, ndk_rawconnect, ndk_rawcreate, ndk_rawwaits, ndk_rawtimers, ndk_rawaffinity, ndk_rawcpu, ndk_rawadvice, ndk_rawfds, ndk_aeabi, ndk_armatomics,
            ndk_back, ndk_filenames, ndk_priorities, ndk_randomdraws,
            ndk_randomflags, ndk_questions, ndk_loc, ndk_pathlimits, ndk_hostnames, ndk_deflate,
            ndk_inflate, ndk_cxxabi, ndk_nodes, ndk_metadata, *NOTIFY_PROBES, *SENDERS_PROBES, ndk_messages, ndk_msgctl,
            ndk_libstate, ndk_resstate, ndk_properties, ndk_limits, ndk_namedsem, ndk_hostfile, ndk_logins,
            ndk_signal_stack, ndk_intervals, ndk_mappings, ndk_pages, ndk_self_vectors,
            ndk_semops, ndk_semctl, ndk_segments, ndk_shmctl, ndk_system, ndk_interfaces, ndk_ttypairs, ndk_ttycontrols,
            ndk_volumes, ndk_codetables, ndk_trees, ndk_assertions, ndk_ioctl, ndk_ifrelease, ndk_logmask,
            ndk_alignment, ndk_usable, ndk_machine, ndk_prctl, ndk_schedset, ndk_printq, ndk_rrtext, ndk_regex, *FILE_PROBES, ndk_zlib, ndk_gzip,
        ):
            expected.update(('modules/math/ziran_bessel.h', 'modules/bytes/ziran_bytes.h'))
        if probe is ndk_objects:
            expected.update(('modules/text/ziran_text.h', 'iconv.h', 'nl_types.h', 'spawn.h', 'fcntl.h',
                             'stdlib.h', '__random.h', 'errno.h'))
        if probe is ndk_console:
            expected.update(('wchar.h', '__wide_io.h', '__format.h', 'locale.h', 'stdarg.h', 'errno.h', '__filesystem.h'))
        if probe is ndk_quick:
            expected.update(('compiled_main.c', 'unistd.h', '__descriptors.h', '__fd_io.h'))
        if probe is ndk_pathlimits:
            expected.update(('compiled_main.c', 'unistd.h', 'fcntl.h', 'stdio.h', '__pathconf.h', '__paths.h',
                             '__fd_space.h', '__fd_channels.h', '__filesystem.h', 'errno.h'))
        if probe is ndk_hostnames:
            expected.update(('compiled_main.c', 'netdb.h', '__hostent.h', 'sys/socket.h', 'arpa/inet.h',
                             '__net_hex.h', 'errno.h'))
        if probe in (ndk_randomdraws, ndk_randomflags):
            expected.update(('compiled_main.c', 'sys/random.h', '__entropy.h', '__random.h', 'resolv.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_loc:
            expected.update(('arpa/nameser.h', 'resolv.h', '__resolver_loc.h'))
        if probe is ndk_questions:
            expected.update(('compiled_main.c', 'arpa/nameser.h', 'resolv.h', '__resolver_questions.h', '__entropy.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_filenames:
            expected.update(('compiled_main.c', 'sys/ipc.h', 'sys/stat.h', 'stdio.h', 'stdlib.h',
                             '__temp.h', '__environment.h', '__filesystem.h', '__paths.h', 'errno.h'))
        if probe is ndk_priorities:
            expected.update(('sched.h', 'errno.h'))
        if probe is ndk_services:
            expected.update(('compiled_main.c', 'netdb.h', 'sys/socket.h', 'netinet/in.h', 'arpa/inet.h',
                             '__numeric_address.h', '__services.h', '__service_table.h', 'errno.h'))
        if probe in (ndk_diagnostics, ndk_err, ndk_errx, ndk_verr, ndk_verrx):
            expected.update(('compiled_main.c', 'err.h', 'errno.h', 'stdarg.h', '__environment.h',
                             '__format.h', '__filesystem.h', '__descriptors.h', '__fd_io.h'))
        if probe is ndk_diagnostics:
            expected.update(('error.h', 'signal.h', 'netdb.h'))
        if probe in (ndk_zones, ndk_calendar, ndk_time64):
            expected.update(('compiled_main.c', 'time.h', '__timezone.h', '__tzif.h', '__environment.h',
                             '__timespec.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_calendar:
            expected.update(('__strptime.h', 'strings.h', 'ctype.h', 'locale.h', '__locale.h'))
        if probe is ndk_cxxabi:
            expected.update(('compiled_main.c', 'cxxabi.h', 'stdio.h', '__aligned.h', 'stdlib.h', 'stdint.h', 'errno.h'))
        if probe is ndk_system:
            expected.update(('compiled_main.c', 'stdlib.h', 'signal.h', '__signal_core.h', 'stdio.h', 'errno.h'))
        if probe in (ndk_segments, ndk_shmctl):
            expected.update(('compiled_main.c', 'sys/ipc.h', 'sys/shm.h', '__identity.h', '__filesystem.h',
                             '__sysconf.h', '__aligned.h', '__signal_core.h', '__signal_mask.h', '__signal_queue.h',
                             'sched.h', 'unistd.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe in (ndk_semops, ndk_semctl):
            expected.update(('compiled_main.c', 'sys/ipc.h', 'sys/sem.h', '__identity.h', '__filesystem.h',
                             'sched.h', 'time.h', '__clock_wait.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_pages:
            expected.update(('__page_state.h', '__page_control.h', '__fd_io.h', '__signal_core.h',
                             '__signal_mask.h', 'signal.h', 'setjmp.h', 'string.h'))
        if probe is ndk_self_vectors:
            expected.update(('sys/uio.h', '__iovec.h', '__identity.h', '__host_info.h', '__paths.h',
                             '__page_state.h', '__page_control.h', '__fd_io.h', 'limits.h', 'stdint.h'))
        if probe in (ndk_mappings, ndk_pages, ndk_self_vectors, ndk_rawmapping, ndk_sharedmem):
            expected.update(('compiled_main.c', 'sys/mman.h', '__mapping.h', '__map_advice.h', '__aligned.h',
                             '__sysconf.h', '__filesystem.h', '__descriptors.h', 'fcntl.h', 'unistd.h',
                             'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_signal_stack:
            expected.update(('__signal_stack.h', '__signal_core.h', 'setjmp.h', '__clock_wait.h'))
        if probe in (ndk_intervals, ndk_signal_stack):
            expected.update(('compiled_main.c', 'sys/time.h', '__intervals.h', '__resources.h', '__signal_mask.h',
                             '__signal_queue.h', '__signal_wait.h', '__clock_read.h', 'signal.h',
                             'unistd.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_logins:
            expected.update(('compiled_main.c', 'unistd.h', '__login.h', 'pwd.h', '__accounts.h', '__identity.h',
                             'utmp.h', 'sys/time.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_hostfile:
            expected.update(('compiled_main.c', 'netdb.h', '__hostent.h', '__hostfile.h', '__host_reverse.h',
                             'arpa/inet.h', 'stdio.h', 'errno.h', '__filesystem.h', '__paths.h'))
        if probe is ndk_namedsem:
            expected.update(('compiled_main.c', 'semaphore.h', '__sync_deadline.h', 'limits.h', 'fcntl.h', 'errno.h'))
        if probe is ndk_limits:
            expected.update(('compiled_main.c', 'sys/resource.h', '__resources.h', '__prlimit.h', '__fd_limits.h',
                             '__identity.h', '__sysconf.h', 'unistd.h', '__descriptors.h', 'fcntl.h', 'errno.h',
                             *probe.MODULE_INPUTS))
        if probe is ndk_properties:
            expected.update(('compiled_main.c', 'sys/system_properties.h', 'android/api-level.h', 'string.h', 'time.h', '__clock_read.h',
                             '__clock_wait.h', 'stdint.h', 'stdlib.h', *probe.MODULE_INPUTS))
        if probe is ndk_resstate:
            expected.update(('compiled_main.c', 'resolv.h', '__resolver_questions.h', '__resolver_state.h',
                             '__entropy.h', 'arpa/nameser.h', 'arpa/inet.h', 'netinet/in.h', '__environment.h',
                             'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_libstate:
            expected.update(('compiled_main.c', 'ctype.h', 'stdio.h', 'stdio_ext.h', '__stream_descriptors.h',
                             'threads.h', 'pthread.h', 'sched.h', '__identity.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe in (ndk_messages, ndk_msgctl):
            expected.update(('compiled_main.c', 'sys/ipc.h', 'sys/msg.h', '__identity.h', '__filesystem.h',
                             'sched.h', 'limits.h', 'unistd.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe in SENDERS_PROBES:
            expected.update(('compiled_main.c', 'signal.h', '__signal_core.h', '__signal_mask.h', '__signal_wait.h',
                             '__sigval.h', '__signal_queue.h', '__signal_calls.h', '__fd_channels.h',
                             '__descriptors.h', '__identity.h', 'sys/signalfd.h', 'pthread.h', 'errno.h',
                             'unistd.h', *probe.MODULE_INPUTS))
        if probe in NOTIFY_PROBES:
            expected.update(('sys/inotify.h', '__notify_events.h', '__notify_queue.h', '__fd_io.h', 'stdio.h', 'poll.h'))
        if probe in (ndk_nodes, ndk_metadata, *NOTIFY_PROBES):
            expected.update(('compiled_main.c', '__descriptors.h', '__fd_channels.h', '__filesystem.h',
                             '__paths.h', '__file_types.h', 'sys/stat.h', 'fcntl.h', 'unistd.h', 'errno.h'))
        if probe is ndk_volumes:
            expected.update(('compiled_main.c', 'sys/statfs.h', 'sys/statvfs.h', 'sys/vfs.h', 'sys/stat.h',
                             '__sysconf.h', 'sys/sysinfo.h', '__descriptors.h', '__filesystem.h', '__paths.h',
                             'fcntl.h', 'unistd.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_nodes:
            expected.update(('__fifo.h', '__pipe_spans.h', '__fd_io.h', 'dirent.h', 'poll.h', 'stdio.h'))
        if probe is ndk_metadata:
            expected.update(('__file_owner.h', '__identity.h', '__statx.h', '__utimens.h', *probe.MODULE_INPUTS))
        if probe is ndk_assertions:
            expected.update(('compiled_main.c', 'assert.h', '__environment.h', 'stdlib.h', 'stdio.h'))
        if probe is ndk_logmask:
            expected.update(('compiled_main.c', 'syslog.h', 'errno.h'))
        if probe in (ndk_interfaces, ndk_ifrelease):
            expected.update(('compiled_main.c', '__host_info.h', 'net/if.h', 'ifaddrs.h', 'netdb.h',
                             'arpa/inet.h', 'netinet/in.h', 'sys/socket.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe in (ndk_ttypairs, ndk_ttycontrols, ndk_ioctl):
            expected.update(('compiled_main.c', '__host_info.h', 'pty.h', 'sys/ioctl.h', 'termios.h',
                             '__terminal.h', '__descriptors.h', '__pathconf.h', '__fd_io.h', '__fd_space.h',
                             'unistd.h', 'fcntl.h', 'stdlib.h', 'errno.h', *probe.MODULE_INPUTS))
        if probe is ndk_usable:
            expected.update(('stdlib.h', 'string.h', '__string_ext.h', *probe.MODULE_INPUTS))
        if probe in (ndk_alignment, ndk_usable, ndk_pagealloc):
            expected.update(('compiled_main.c', '__aligned.h', 'malloc.h', 'stdint.h', 'errno.h'))
        if probe is ndk_schedset:
            expected.update(('compiled_main.c', '__host_info.h', 'sched.h', 'pthread.h', '__pthread_local.h',
                             '__identity.h', '__resources.h', 'sys/resource.h', 'unistd.h', 'errno.h',
                             'string.h', 'ziran_value.h', *probe.MODULE_INPUTS))
        if probe is ndk_prctl:
            expected.update(('compiled_main.c', '__host_info.h', 'sys/prctl.h', 'stdarg.h', 'errno.h',
                             'pthread.h', '__pthread_local.h', '__identity.h', *probe.MODULE_INPUTS))
        if probe is ndk_machine:
            expected.update(('compiled_main.c', '__host_info.h', 'sys/utsname.h', 'sys/sysinfo.h',
                             '__sysconf.h', '__resources.h', '__clock_type.h', '__clock_timer.h', 'sys/resource.h',
                             'sys/times.h', 'sys/time.h', 'sched.h', '__pthread_local.h', 'pthread.h',
                             '__identity.h', 'unistd.h', 'errno.h', 'limits.h', *probe.MODULE_INPUTS))
        if probe is ndk_printq:
            expected.update(('compiled_main.c', 'resolv.h', '__resolver_print.h', 'arpa/nameser.h',
                             '__resolver_records.h', '__resolver_rdata.h', 'arpa/inet.h', 'errno.h',
                             '__resolver_symbols.h', '__resolver_encoding.h', '__resolver_loc.h',
                             'time.h', '__tzif.h', 'modules/text/ziran_text.h', *probe.MODULE_INPUTS))
        if probe is ndk_rrtext:
            expected.update(('arpa/nameser.h', '__resolver_records.h', '__resolver_rdata.h', 'arpa/inet.h',
                             '__resolver_symbols.h', '__resolver_encoding.h', '__resolver_loc.h', 'errno.h',
                             'time.h', '__tzif.h', 'modules/text/ziran_text.h', *probe.MODULE_INPUTS))
        if probe is ndk_regex:
            expected.update(('regex.h', '__regex_pattern.h', 'wctype.h', 'ctype.h',
                             'modules/text/ziran_text.h', *probe.MODULE_INPUTS))
        if probe is ndk_numeric:
            expected.update(('compiled_main.c', 'netdb.h', 'sys/socket.h', 'netinet/in.h', 'arpa/inet.h',
                             '__numeric_address.h', '__net_hex.h', 'errno.h'))
        if probe is ndk_accounts:
            expected.update(('compiled_main.c', 'pwd.h', 'grp.h', '__accounts.h', '__identity.h', 'errno.h'))
        if probe is ndk_memfd:
            expected.update(('compiled_main.c', 'linux/memfd.h', 'sys/mman.h', 'sys/stat.h',
                             '__fd_space.h', '__fd_channels.h', '__splice.h', '__pipe_spans.h'))
        if probe in SOCKETS_PROBES:
            expected.update(('compiled_main.c', 'sys/socket.h', 'sys/un.h', 'sys/uio.h', 'netinet/in.h',
                             '__iovec.h', '__fd_channels.h', '__fd_socket.h', '__socket_messages.h',
                             '__socket_names.h', 'poll.h', 'sys/epoll.h', 'signal.h'))
        if probe in (ndk_finalizers, ndk_threadexit):
            expected.update(('compiled_main.c', 'unistd.h', '__descriptors.h', '__fd_io.h', 'stdlib.h'))
        if probe is ndk_environ:
            expected.update(('__environ.h', 'ziran_value.h', 'string.h', *probe.MODULE_INPUTS))
        if probe in (ndk_environment, ndk_environ):
            expected.update(('compiled_main.c', '__environment.h', 'stdlib.h', 'unistd.h', 'errno.h'))
        if probe in PIPES_PROBES:
            expected.update(('compiled_main.c', 'sys/file.h', 'sys/uio.h', 'signal.h', '__fd_channels.h',
                             '__iovec.h', '__pipe_spans.h', '__splice.h', '__file_locks.h', '__fd_transfer.h'))
        if probe is ndk_timers:
            expected.update(('compiled_main.c', 'sys/timerfd.h', '__fd_channels.h', '__fd_timer.h',
                             'poll.h', 'sys/epoll.h', 'sys/select.h', 'time.h', 'sys/time.h', '__clockid.h',
                             '__timespec.h', '__clock_read.h', '__clock_wait.h', *probe.MODULE_INPUTS))
        if probe is ndk_memstreams:
            expected.update(('compiled_main.c', '__memstream.h', '__memstream_open.h', '__stream_hooks.h',
                             '__stream_open.h', '__stream_descriptors.h', '__stream_ext.h', '__multibyte.h',
                             'wchar.h', '__wide_io.h', '__format.h', '__fd_channels.h'))
        if probe is ndk_sync:
            expected.update(('compiled_main.c', 'errno.h', 'limits.h', 'pthread.h', 'threads.h', 'semaphore.h',
                             '__pthread_locks.h', '__pthread_local.h', '__sync_deadline.h', '__identity.h',
                             '__clockid.h', '__timespec.h', '__clock_read.h', '__clock_wait.h', *probe.MODULE_INPUTS))
        if probe in READINESS_PROBES:
            expected.update(('compiled_main.c', 'signal.h', '__signal_mask.h', '__signal_wait.h', '__sigset.h',
                             '__identity.h', '__fd_channels.h', 'sys/eventfd.h', 'sys/signalfd.h', 'sys/uio.h',
                             'poll.h', 'sys/epoll.h', 'sys/select.h', 'time.h', 'sys/time.h', '__clockid.h',
                             '__timespec.h', '__clock_read.h', '__clock_wait.h', *probe.MODULE_INPUTS))
        if probe in STORAGE_PROBES:
            expected.update(('compiled_main.c', 'sys/stat.h', '__fd_space.h', '__temp.h', '__fd_transfer.h',
                             'sys/sendfile.h', 'sys/uio.h', 'linux/close_range.h', 'linux/fs.h', 'android/fdsan.h', 'linux/xattr.h', 'sys/xattr.h'))
        if probe is ndk_signals:
            expected.update(('signal.h', '__sigset.h', '__signal_mask.h', 'setjmp.h', 'stdlib.h', 'errno.h'))
        if probe in (*FILE_PROBES, *STORAGE_PROBES, *READINESS_PROBES, ndk_memstreams,
                     *PIPES_PROBES, ndk_timers, ndk_memfd, *SOCKETS_PROBES, ndk_gzip):
            expected.update(('fcntl.h', 'unistd.h', 'stdio.h', '__filesystem.h', '__paths.h', '__file_types.h',
                             '__descriptors.h', '__fd_io.h', '__at_ops.h', 'errno.h'))
        if probe in FILE_PROBES:
            expected.update(('sys/uio.h', 'sys/stat.h', 'dirent.h', '__dir_scan.h', 'glob.h', 'fnmatch.h', 'ftw.h', 'fts.h'))
        if probe in (ndk_back, ndk_deflate, ndk_inflate, ndk_trees):
            expected.update(('__zstream.h', '__inflate_back.h', '__zdeflate.h', '__zinflate.h'))
        if probe is ndk_trees:
            expected.add('__ztrees.h')
        if probe in (ndk_codetables, ndk_trees):
            expected.update(('__zlib_codes.h', 'compiled_main.c'))
        if probe in (ndk_zlib, ndk_gzip, ndk_back, ndk_deflate, ndk_inflate, ndk_codetables, ndk_trees):
            expected.update(('zlib.h', '__gzfile.h', *probe.MODULE_INPUTS))
    if any(not isinstance(report['inputs'].get(key), str) or
           not re.fullmatch('[0-9a-f]{64}', report['inputs'][key]) for key in expected):
        raise ValueError('Missing NDK input fingerprint')
    names = set(probe.groups()) if probe else {name for name, _, _ in behavior.cases()}
    public = {abi: targets.exported_names(abi, names) for abi in abis}
    outputs = {key: {} for key in [*abis, 'zx', 'native']}
    for row in rows:
        if row['status'] == 'untested':
            continue
        abi = row['id'].split('/')[0]
        export = row['id'].split(':')[1].split('@@')[0]
        name = public.get(abi, {}).get(export)
        if not name or name in outputs[abi] or set(row['executors']) != {'zx', 'native'}:
            raise ValueError(f'Inconsistent NDK measurements for {abi}/{name}')
        # The base probe decodes doubles. Extension programs emit integer
        # postconditions. JSON booleans compare equal to 0 and 1 in Python.
        reference_type = int if probe else float
        if any(type(value) is not reference_type for value in row['reference']):
            raise ValueError(f'Invalid NDK reference values for {name}')
        outputs[abi][name] = row['reference']
        for backend, result in row['executors'].items():
            if probe and any(type(value) is not int for value in result['values']):
                raise ValueError(f'Invalid NDK postconditions for {name}')
            values = result['values'] if probe else list(map(float, result['values']))
            if outputs[backend].setdefault(name, values) != values:
                raise ValueError(f'Inconsistent {backend} output for {name}')
    if any(set(table) != names for table in outputs.values()):
        raise ValueError('Incomplete NDK calls')
    inventory = dict(symbols=[row['id'] for row in rows], total=len(rows))
    if probe:
        reconstructed = behavior.compare_checks(inventory, outputs, abis, probe.groups(), probe.LIBRARIES)
    else:
        reconstructed = behavior.compare_targets(inventory, outputs, abis)
    # Every ABI compares against the same executor output. Compare encoded
    # rows so a sign change on zero cannot disappear in numeric equality.
    if json.dumps(reconstructed, sort_keys=True) != json.dumps(rows, sort_keys=True):
        raise ValueError('NDK outcomes disagree with the measured calls')
    totals = Counter(row['status'] for row in rows)
    totals['untested'] += len(positions) - len(rows)
    counts = (report['verified'], report['failed'], report['untested'], report['missing'])
    if (any(type(n) is not int for n in counts) or
            counts != (totals['pass'], totals['fail'], totals['untested'], len(positions) - totals['pass'])):
        raise ValueError('NDK totals disagree with the measured calls')


def _add_capture(combined, extra, probe, pin, positions):
    # Reconstruct every measured call. Omitted rows are untested by definition.
    additions = {}
    for row in extra['results']:
        entry = row['id']
        if entry not in positions:
            raise ValueError('Unknown extension symbol')
        index = positions[entry]
        if index in additions or row['status'] == 'untested':
            raise ValueError('Duplicate or unmeasured extension row')
        if combined[index]['status'] != 'untested':
            raise ValueError('Overlapping NDK captures: ' + entry)
        additions[index] = row
    _validate(extra, probe, pin, positions)
    for index, row in additions.items():
        combined[index] = row


def merge_capture(rows, extra, probe):
    combined = list(rows)
    _add_capture(combined, extra, probe, *_inventory(rows))
    return combined


CAPTURES = {
    'self_vectors': (REPORT.with_name('android-ndk-self_vectors.json'), ndk_self_vectors, 'same-process vector transfers'),
    'arm64-base': (REPORT.with_name('android-ndk-arm64-base.json'), None, 'ARM64 math and libc'),
    'arm64-extensions': (REPORT.with_name('android-ndk-arm64-extensions.json'), ARM64_PROGRAMS['extensions'], 'ARM64 extensions'),
    'arm64-posix': (REPORT.with_name('android-ndk-arm64-posix.json'), ARM64_PROGRAMS['posix'], 'ARM64 POSIX'),
    'arm64-io': (REPORT.with_name('android-ndk-arm64-io.json'), ARM64_PROGRAMS['io'], 'ARM64 I/O'),
    'extensions': (EXTENSIONS, extensions, 'extension'),
    'posix': (POSIX, posix, 'POSIX'),
    'io': (IO, ndk_io, 'I/O'),
    'console': (REPORT.with_name('android-ndk-console.json'), ndk_console, 'standard streams and exit'),
    'records': (REPORT.with_name('android-ndk-records.json'), ndk_records, 'DNS and generator'),
    'special': (REPORT.with_name('android-ndk-special.json'), ndk_special, 'special functions and locale'),
    'objects': (REPORT.with_name('android-ndk-objects.json'), ndk_objects, 'file actions and conversion'),
    'fileops': (REPORT.with_name('android-ndk-fileops.json'), ndk_fileops, 'files and directories'),
    'quick': (REPORT.with_name('android-ndk-quick.json'), ndk_quick, 'quick exit and descriptor output'),
    'services': (REPORT.with_name('android-ndk-services.json'), ndk_services, 'service lookups and enumeration'),
    'diagnostics': (REPORT.with_name('android-ndk-diagnostics.json'), ndk_diagnostics, 'diagnostic formatting and state'),
    'err': (REPORT.with_name('android-ndk-err.json'), ndk_err, 'fatal error with errno'),
    'errx': (REPORT.with_name('android-ndk-errx.json'), ndk_errx, 'fatal error without errno'),
    'verr': (REPORT.with_name('android-ndk-verr.json'), ndk_verr, 'fatal variadic error with errno'),
    'verrx': (REPORT.with_name('android-ndk-verrx.json'), ndk_verrx, 'fatal variadic error without errno'),
    'zones': (REPORT.with_name('android-ndk-zones.json'), ndk_zones, 'timezone handles and process settings'),
    'calendar': (REPORT.with_name('android-ndk-calendar.json'), ndk_calendar, 'calendar parsing and locale arguments'),
    'back': (REPORT.with_name('android-ndk-back.json'), ndk_back, 'raw DEFLATE callbacks'),
    'filenames': (REPORT.with_name('android-ndk-filenames.json'), ndk_filenames, 'temporary names and IPC keys'),
    'priorities': (REPORT.with_name('android-ndk-priorities.json'), ndk_priorities, 'scheduler priority limits'),
    'randomdraws': (REPORT.with_name('android-ndk-randomdraws.json'), ndk_randomdraws, 'host entropy and resolver IDs'),
    'randomflags': (REPORT.with_name('android-ndk-randomflags.json'), ndk_randomflags, 'getrandom flags and lengths'),
    'questions': (REPORT.with_name('android-ndk-questions.json'), ndk_questions, 'offline DNS questions'),
    'loc': (REPORT.with_name('android-ndk-loc.json'), ndk_loc, 'DNS location records'),
    'pathlimits': (REPORT.with_name('android-ndk-pathlimits.json'), ndk_pathlimits, 'path configuration and terminal errors'),
    'hostnames': (REPORT.with_name('android-ndk-hostnames.json'), ndk_hostnames, 'numeric host records and caller buffers'),
    'trees': (REPORT.with_name('android-ndk-trees.json'), ndk_trees, 'DEFLATE block encoding'),
    'qualifiers': (REPORT.with_name('android-ndk-qualifiers.json'), ndk_qualifiers, 'resource configuration'),
    'mediaformat': (REPORT.with_name('android-ndk-mediaformat.json'), ndk_mediaformat, 'media format keys and values'),
    'engine': (REPORT.with_name('android-ndk-engine.json'), ndk_engine, 'OpenSL ES and OpenMAX AL discovery'),
    'time64': (REPORT.with_name('android-ndk-time64.json'), ndk_time64, '32-bit calendar conversions'),
    'rawadvice': (REPORT.with_name('android-ndk-rawadvice.json'), ndk_rawadvice, 'i686 file advice'),
    'rawcpu': (REPORT.with_name('android-ndk-rawcpu.json'), ndk_rawcpu, '32-bit CPU and NUMA node'),
    'rawaffinity': (REPORT.with_name('android-ndk-rawaffinity.json'), ndk_rawaffinity, '32-bit processor affinity'),
    'rawtimers': (REPORT.with_name('android-ndk-rawtimers.json'), ndk_rawtimers, '32-bit clock timer IDs'),
    'rawconnect': (REPORT.with_name('android-ndk-rawconnect.json'), ndk_rawconnect, '32-bit local socket connections'),
    'rawfds': (REPORT.with_name('android-ndk-rawfds.json'), ndk_rawfds, '32-bit descriptor controls'),
    'rawwaits': (REPORT.with_name('android-ndk-rawwaits.json'), ndk_rawwaits, '32-bit descriptor waits'),
    'rawsignals': (REPORT.with_name('android-ndk-rawsignals.json'), ndk_rawsignals, '32-bit signal masks and waits'),
    'rawcalls': (REPORT.with_name('android-ndk-rawcalls.json'), ndk_rawcalls, '32-bit process and file calls'),
    'pagealloc': (REPORT.with_name('android-ndk-pagealloc.json'), ndk_pagealloc, '32-bit page-aligned allocations'),
    'pathparts': (REPORT.with_name('android-ndk-pathparts.json'), ndk_pathparts, '32-bit path buffers'),
    'codetables': (REPORT.with_name('android-ndk-codetables.json'), ndk_codetables, 'DEFLATE length and distance codes'),
    'deflate': (REPORT.with_name('android-ndk-deflate.json'), ndk_deflate, 'streaming compression and dictionaries'),
    'inflate': (REPORT.with_name('android-ndk-inflate.json'), ndk_inflate, 'incremental decompression and recovery'),
    'assertions': (REPORT.with_name('android-ndk-assertions.json'), ndk_assertions, 'assertion failures'),
    'logmask': (REPORT.with_name('android-ndk-logmask.json'), ndk_logmask, 'system log masks'),
    'ifrelease': (REPORT.with_name('android-ndk-ifrelease.json'), ndk_ifrelease, 'interface list release'),
    'ioctl': (REPORT.with_name('android-ndk-ioctl.json'), ndk_ioctl, 'terminal I/O requests'),
    'aeabi': (REPORT.with_name('android-ndk-aeabi.json'), ndk_aeabi, 'ARM EABI memory helpers'),
    'cxxabi': (REPORT.with_name('android-ndk-cxxabi.json'), ndk_cxxabi, 'system C++ ABI'),
    'volumes': (REPORT.with_name('android-ndk-volumes.json'), ndk_volumes, 'filesystem statistics'),
    'nodes': (REPORT.with_name('android-ndk-nodes.json'), ndk_nodes, 'named pipes and file nodes'),
    'system': (REPORT.with_name('android-ndk-system.json'), ndk_system, 'shell commands and wait statuses'),
    'segments': (REPORT.with_name('android-ndk-segments.json'), ndk_segments, 'System V shared memory attachments'),
    'shmctl': (REPORT.with_name('android-ndk-shmctl.json'), ndk_shmctl, 'System V shared memory controls'),
    'semctl': (REPORT.with_name('android-ndk-semctl.json'), ndk_semctl, 'System V semaphore controls'),
    'semops': (REPORT.with_name('android-ndk-semops.json'), ndk_semops, 'System V semaphore operations'),
    'mappings': (REPORT.with_name('android-ndk-mappings.json'), ndk_mappings, 'private memory mappings'),
    'pages': (REPORT.with_name('android-ndk-pages.json'), ndk_pages, 'page residency, protection and locking'),
    'signal_stack': (REPORT.with_name('android-ndk-signal_stack.json'), ndk_signal_stack, 'alternate signal stacks and pause'),
    'intervals': (REPORT.with_name('android-ndk-intervals.json'), ndk_intervals, 'process interval timers'),
    'logins': (REPORT.with_name('android-ndk-logins.json'), ndk_logins, 'login names and Android utmp behavior'),
    'hostfile': (REPORT.with_name('android-ndk-hostfile.json'), ndk_hostfile, 'Android hosts database and reverse lookups'),
    'namedsem': (REPORT.with_name('android-ndk-namedsem.json'), ndk_namedsem, 'named semaphore errors'),
    'limits': (REPORT.with_name('android-ndk-limits.json'), ndk_limits, 'resource queries and descriptor limits'),
    'properties': (REPORT.with_name('android-ndk-properties.json'), ndk_properties, 'private Android property reads'),
    'resstate': (REPORT.with_name('android-ndk-resstate.json'), ndk_resstate, 'offline resolver state'),
    'libstate': (REPORT.with_name('android-ndk-libstate.json'), ndk_libstate, 'character flags, standard streams and thread yields'),
    'msgctl': (REPORT.with_name('android-ndk-msgctl.json'), ndk_msgctl, 'System V message queue controls'),
    'messages': (REPORT.with_name('android-ndk-messages.json'), ndk_messages, 'System V message queues'),
    'sigdelivery': (REPORT.with_name('android-ndk-sigdelivery.json'), ndk_sigdelivery, 'thread and queued signals'),
    'processkill': (REPORT.with_name('android-ndk-processkill.json'), ndk_processkill, 'process signals'),
    'watchqueues': (REPORT.with_name('android-ndk-watchqueues.json'), ndk_watchqueues, 'file change queues'),
    'watchadd': (REPORT.with_name('android-ndk-watchadd.json'), ndk_watchadd, 'file watch registration'),
    'metadata': (REPORT.with_name('android-ndk-metadata.json'), ndk_metadata, 'extended metadata and ownership'),
    'interfaces': (REPORT.with_name('android-ndk-interfaces.json'), ndk_interfaces, 'local network interfaces'),
    'ttypairs': (REPORT.with_name('android-ndk-ttypairs.json'), ndk_ttypairs, 'private terminal pairs'),
    'ttycontrols': (REPORT.with_name('android-ndk-ttycontrols.json'), ndk_ttycontrols, 'terminal controls'),
    'usable': (REPORT.with_name('android-ndk-usable.json'), ndk_usable, 'live allocation sizes'),
    'alignment': (REPORT.with_name('android-ndk-alignment.json'), ndk_alignment, 'aligned allocation'),
    'schedset': (REPORT.with_name('android-ndk-schedset.json'), ndk_schedset, 'scheduling policy, priority and CPU affinity'),
    'prctl': (REPORT.with_name('android-ndk-prctl.json'), ndk_prctl, 'prctl thread names'),
    'machine': (REPORT.with_name('android-ndk-machine.json'), ndk_machine, 'system, resource and thread queries'),
    'printq': (REPORT.with_name('android-ndk-printq.json'), ndk_printq, 'DNS message diagnostics'),
    'rrtext': (REPORT.with_name('android-ndk-rrtext.json'), ndk_rrtext, 'DNS resource record text'),
    'regex': (REPORT.with_name('android-ndk-regex.json'), ndk_regex, 'basic and extended regular expressions'),
    'numeric': (REPORT.with_name('android-ndk-numeric.json'), ndk_numeric, 'numeric address and service conversion'),
    'accounts': (REPORT.with_name('android-ndk-accounts.json'), ndk_accounts, 'Android user and group records'),
    'memfd': (REPORT.with_name('android-ndk-memfd.json'), ndk_memfd, 'anonymous files and seals'),
    'socketops': (REPORT.with_name('android-ndk-socketops.json'), ndk_socketops, 'local sockets and message queues'),
    'listeners': (REPORT.with_name('android-ndk-listeners.json'), ndk_listeners, 'socket listen states'),
    'threadexit': (REPORT.with_name('android-ndk-threadexit.json'), ndk_threadexit, 'main-thread destructors'),
    'finalizers': (REPORT.with_name('android-ndk-finalizers.json'), ndk_finalizers, 'scoped finalization and immediate exit'),
    'environ': (REPORT.with_name('android-ndk-environ.json'), ndk_environ, 'live environment vector'),
    'environment': (REPORT.with_name('android-ndk-environment.json'), ndk_environment, 'process names and environment mutation'),
    'filelocks': (REPORT.with_name('android-ndk-filelocks.json'), ndk_filelocks, 'advisory file locks'),
    'splices': (REPORT.with_name('android-ndk-splices.json'), ndk_splices, 'pipe transfers'),
    'timers': (REPORT.with_name('android-ndk-timers.json'), ndk_timers, 'timer descriptors and wakeups'),
    'memstreams': (REPORT.with_name('android-ndk-memstreams.json'), ndk_memstreams, 'memory, descriptor and cookie streams'),
    'sync': (REPORT.with_name('android-ndk-sync.json'), ndk_sync, 'single-thread synchronization'),
    'waitops': (REPORT.with_name('android-ndk-waitops.json'), ndk_waitops, 'descriptor waits, clocks and identity'),
    'pwait2': (REPORT.with_name('android-ndk-pwait2.json'), ndk_pwait2, 'epoll_pwait2 variants'),
    'storeops': (REPORT.with_name('android-ndk-storeops.json'), ndk_storeops, 'ranges, transfers and ownership'),
    'storekernel': (REPORT.with_name('android-ndk-storekernel.json'), ndk_storekernel, 'kernel-specific storage checks'),
    'linkmeta': (REPORT.with_name('android-ndk-linkmeta.json'), ndk_linkmeta, 'links and file metadata'),
    'zlib': (REPORT.with_name('android-ndk-zlib.json'), ndk_zlib, 'zlib compression and checksums'),
    'gzip': (REPORT.with_name('android-ndk-gzip.json'), ndk_gzip, 'gzip files'),
    'signals': (REPORT.with_name('android-ndk-signals.json'), ndk_signals, 'signal masks and jumps'),
    'lp32locks': (REPORT.with_name('android-ndk-lp32locks.json'), ndk_lp32locks, '32-bit mutex and condition deadlines'),
    'rawactions': (REPORT.with_name('android-ndk-rawactions.json'), ndk_rawactions, '32-bit signal actions'),
    'rawmapping': (REPORT.with_name('android-ndk-rawmapping.json'), ndk_rawmapping, '32-bit mapped file offsets'),
    'looper': (REPORT.with_name('android-ndk-looper.json'), ndk_looper, 'Android looper readiness and callbacks'),
    'obb': (REPORT.with_name('android-ndk-obb.json'), ndk_obb, 'Android expansion file metadata'),
    'sharedmem': (REPORT.with_name('android-ndk-sharedmem.json'), ndk_sharedmem, 'Android shared memory'),
    'configmatch': (REPORT.with_name('android-ndk-configmatch.json'), ndk_configmatch, 'resource matching and selection'),
    'armatomics': (REPORT.with_name('android-ndk-armatomics.json'), ndk_armatomics, 'ARMv7 atomic word operations'),
    'traps': (REPORT.with_name('android-ndk-traps.json'), ndk_traps, 'floating-point trap'),
}


def combine(base, captures):
    pin, positions = _inventory(base['results'])
    _validate(base, None, pin, positions)
    if targets.ARM64 in base['abis'] or captures.keys() != CAPTURES.keys():
        raise ValueError('Missing or unexpected NDK capture')
    combined = list(base['results'])
    device = base['device']
    targets_by_probe = {}
    for name, (_, probe, _) in CAPTURES.items():
        capture = captures[name]
        if name.startswith('arm64-') != (capture['abis'] == [targets.ARM64]):
            raise ValueError('Mislabeled ARM64 capture')
        _add_capture(combined, capture, probe, pin, positions)
        if targets.ARM in capture['abis']:
            if device is not None and device != capture['device']:
                raise ValueError('Inconsistent physical ARM references across NDK captures')
            device = capture['device']
        targets_by_probe[name] = capture['abis']
    totals = Counter(row['status'] for row in combined)
    return dict(results=combined, total=base['total'], verified=totals['pass'], failed=totals['fail'],
                untested=totals['untested'], missing=len(combined) - totals['pass'],
                abis=base['abis'], device=device, targets_by_probe=targets_by_probe)


def check_benchmark(evidence, recorded):
    """Bind launch timings to the exact programs and checks used for coverage."""
    cases = sum(len(row.get('arguments', ())) for row in evidence['results'])
    metric = 'Launch to exit including stdout, one warmup then nine rotating rounds'
    if 'ndk_assertions.py' in evidence['inputs']:
        metric += '. Each round observes nine signal exits and one ordinary exit control'
    if targets.ARM in evidence['abis']:
        metric += '. ARMv7 measured separately including USB ADB transport'
    elif targets.ARM64 in evidence['abis']:
        metric += '. ARM64 measured separately including wireless ADB transport'
    if (recorded.get('metric') != metric or not isinstance(recorded.get('host'), str)
            or not recorded['host'].strip()):
        raise ValueError('Missing NDK benchmark host or incorrect measurement method')
    metadata = {key: value for key, value in evidence.items() if key != 'results'}
    measured = {key: recorded[key] for key in metadata if key in recorded}
    if (not cases or type(recorded.get('cases')) is not int or recorded['cases'] != cases or
            json.dumps(measured, sort_keys=True) != json.dumps(metadata, sort_keys=True)):
        raise ValueError('NDK timings disagree with the measured program or case count')
    benchmark = recorded.get('benchmark', {})
    samples = benchmark.get('samples_ns', {})
    if (set(samples) != {*evidence['abis'], 'zx', 'native'} or
            any(len(values) != 9 or any(type(n) is not int or n <= 0 for n in values)
                for values in samples.values())):
        raise ValueError('Incomplete NDK benchmark samples')
    medians = {key: median(values) for key, values in samples.items()}
    if benchmark.get('median_ns') != medians or any(type(n) is not int for n in benchmark['median_ns'].values()):
        raise ValueError('Incorrect NDK benchmark medians')
    return cases, medians


# These five original captures stored the digest alone. Freeze those exact
# identities so a new measurement cannot use the same exception by name.
HISTORICAL_RECEIPTS = {
    'engine': '44b8c547b32c909779824ce6fcfcacd415f48b05e79e80a66a17db2ba785a4be',
    'mediaformat': '484fcfdf3bb50e18274f1c8f934844490ebb6a94240715739fb9516171d628fc',
    'pathparts': '9b257082ec8af56271e1a14189d7743abbbf1cd35079aa8fba2b5b61fd8f1f72',
    'qualifiers': '6dc261be3bd8e38ef5c82e9dc44546c2748dd312147130cec54c146a41627cbd',
    'time64': '7f4ffa4c3152a43b3a5f45625fa23e5a1574362d3c276132ba97538102f18aac',
}


# A report must not lose its physical provenance if both the file and the
# corresponding artifact key are accidentally dropped during regeneration.
REQUIRED_RECEIPTS = frozenset({
    'aeabi', 'armatomics', 'pagealloc', 'rawcalls', 'rawsignals', 'rawwaits', 'rawfds', 'rawconnect',
    'rawaffinity', 'rawcpu', 'rawtimers', 'usable', 'ioctl', 'ifrelease', 'logmask',
    'assertions', 'cxxabi', 'socketops', 'filelocks', 'watchqueues', 'sigdelivery', 'threadexit',
    'lp32locks', 'rawactions', 'rawmapping', 'looper', 'obb', 'sharedmem', 'configmatch', 'extractor', 'datasource', 'g711',
})


def check_arm64_receipt(suite, evidence, timing):
    # Reuse the recorder's offline decoder without loading an SDK or using ADB.
    paths = sys.path[:]
    try:
        sys.path.insert(0, str(ROOT / 'tests/benchmarks/coverage'))
        import android_arm64
    finally:
        sys.path[:] = paths
    abi = targets.ARM64
    probe = ARM64_PROGRAMS[suite]
    inputs, artifacts = evidence['inputs'], evidence['artifacts']
    receipt = ROOT / 'tests/benchmarks/coverage/android-ndk-arm64' / (suite + '.json')
    if (evidence['abis'] != [abi] or not receipt.is_file() or
            behavior.digest(receipt) != artifacts.get('arm64_capture')):
        raise ValueError(f'Unmatched ARM64 receipt for {suite}')
    files = ('android_arm64.py', 'ndk_arm64_reference.py', 'ndk_behavior.py', 'ndk_targets.py',
             'native.py', 'android-ndk.json', 'ndk_conversions.py', 'ndk_process.py', 'ndk_stdio.py',
             *(path.name for path in behavior.probe_inputs(probe)))
    identity = dict(pin=evidence['sha256'], abi=abi, source=artifacts['calls.c'], binary=artifacts[abi],
                    archives=inputs[abi], files={k: inputs[k] for k in files})
    payload = json.loads(receipt.read_text())
    values = android_arm64.validate(payload, identity, probe)
    if (payload['device'] != evidence['device'] or payload['device'] != ARM64_DEVICE or
            payload['samples_ns'] != timing['benchmark']['samples_ns'][abi]):
        raise ValueError(f'Inconsistent ARM64 measurements for {suite}')
    expected = {targets.exported_name(abi, key): row for key, row in values.items()}
    reported = {row['id'].split(':')[1].split('@@')[0]: row['reference'] for row in evidence['results']}
    if json.dumps(expected, sort_keys=True) != json.dumps(reported, sort_keys=True):
        raise ValueError(f'Inconsistent ARM64 output for {suite}')


def check_receipt(name, evidence, timing):
    """Bind separately measured phone runs to the report before rendering it."""
    if name.startswith('arm64-'):
        return check_arm64_receipt(name.removeprefix('arm64-'), evidence, timing)
    arm = targets.ARM
    inputs, artifacts = evidence['inputs'], evidence['artifacts']
    digest = artifacts.get('moto_capture')
    receipt = ROOT / 'tests/benchmarks/coverage/android-ndk-moto' / (name + '.json')
    if not receipt.is_file():
        if name not in REQUIRED_RECEIPTS and HISTORICAL_RECEIPTS.get(name) == digest:
            return
        raise ValueError(f'Missing Moto receipt for {name}')
    if arm not in evidence['abis'] or behavior.digest(receipt) != digest:
        raise ValueError(f'Unmatched Moto receipt for {name}')
    probe = CAPTURES[name][1]
    probe_files = {path.name: inputs[path.name] for path in behavior.probe_inputs(probe)}
    common = ('android-ndk.json', 'native.py', 'ndk_behavior.py', 'ndk_targets.py')
    if probe in SYSTEM_REFERENCES:
        ref = SYSTEM_REFERENCES[probe]
        files = (*common, 'android_system.py', Path(ref.__file__).name,
                 *(Path(module.__file__).name for module in getattr(ref, 'INPUTS', ())))
        identity = dict(pin=evidence['sha256'], source=artifacts[name + '.c'], binary=artifacts[arm],
                        reference=inputs[arm], files={**probe_files, **{k: inputs[k] for k in files}})
    elif PAIRED_DRIVERS.get(name, '').startswith('android_lp32.py '):
        files = {key: inputs[key] for key in (*common, 'android_lp32.py')}
        files.update({key: artifacts[key] for key in ('calls.c', arm)})
        identity = dict(pin=evidence['sha256'], header=getattr(probe, 'HEADER', None),
                        archives=inputs[arm], files={**probe_files, **files})
    else:
        identity = dict(pin=evidence['sha256'], source=artifacts['calls.c'], binary=artifacts[arm],
                        probe=probe_files, inventory=inputs['native.py'], runner=inputs['ndk_targets.py'],
                        harness=inputs['ndk_behavior.py'], benchmark=inputs['android_ndk.py'])
    raw, samples, device = behavior.read_moto(receipt, identity, 9)
    if (behavior.digest(receipt) != digest or device != evidence['device'] or
            samples[arm] != timing['benchmark']['samples_ns'][arm]):
        raise ValueError(f'Inconsistent Moto measurements for {name}')
    values = probe.parse(raw[arm])
    behavior.check_moto_results(probe, set(probe.groups()), values)
    expected = {targets.exported_name(arm, key): row for key, row in values.items()}
    reported = {row['id'].split(':')[1].split('@@')[0]: row['reference'] for row in evidence['results']
                if row['id'].startswith(arm + '/')}
    if expected != reported:
        raise ValueError(f'Inconsistent Moto output for {name}')


def read_report():
    base = json.loads(REPORT.read_text())
    captures = {key: json.loads(path.read_text()) for key, (path, _, _) in CAPTURES.items()}
    report = combine(base, captures)
    timings = {}
    for key, evidence in [('', base), *captures.items()]:
        if evidence['failed']:
            continue
        suffix = '-' + key if key else ''
        path = ROOT / 'tests/benchmarks/coverage' / f'android-ndk{suffix}.json'
        recorded = json.loads(path.read_text())
        timings[key] = check_benchmark(evidence, recorded)
        if key:
            check_receipt(key, evidence, recorded)
    return dict(report, timings=timings)


def benchmark_table(timings):
    if not timings:
        return ''
    rows = []
    for key, (cases, medians) in timings.items():
        label = CAPTURES[key][2] if key else 'Math and libc'
        cells = ''.join(f'<td>{medians[k] / 1_000_000:.3f}</td>' if k in medians else '<td>Untested</td>'
                        for k in (*targets.HOST, 'zx', 'native', targets.ARM, targets.ARM64))
        rows.append(f'<tr><th scope="row">{escape(label[0].upper() + label[1:])}</th>'
                    f'<td>{cases:,}</td>{cells}</tr>')
    return ('<h2 id="android-ndk-benchmarks">Program benchmarks</h2>'
            '<p>Times are median milliseconds from launch to exit, including output, over nine runs '
            'after one warmup. Each row times a complete passing program. Cases count each input '
            'once per measured reference ABI. ZX and native run on the Linux x86-64 host. '
            'Phone measurements include USB transport on Moto and wireless ADB on Pixel 4a.</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th>Program</th>'
            '<th>Cases</th><th>x86</th><th>x86-64</th><th>ZX</th><th>Native</th><th>Moto ARMv7</th><th>Pixel ARM64</th>'
            f'</tr></thead><tbody>{"".join(rows)}</tbody></table></div>')


PAIRED_DRIVERS = {
    'qualifiers': 'android_qualifiers.py', 'mediaformat': 'android_system.py mediaformat',
    'engine': 'android_engine.py', 'time64': 'android_lp32.py --suite time64',
    'looper': 'android_system.py looper', 'obb': 'android_system.py obb',
    'extractor': 'android_system.py extractor', 'datasource': 'android_system.py datasource',
    'g711': 'android_system.py g711',
    'sharedmem': 'android_system.py sharedmem', 'configmatch': 'android_system.py configmatch',
    'lp32locks': 'android_lp32.py --suite lp32locks',
    'rawactions': 'android_lp32.py --suite rawactions', 'rawmapping': 'android_lp32.py --suite rawmapping',
    'rawcpu': 'android_lp32.py --suite rawcpu',
    'rawaffinity': 'android_lp32.py --suite rawaffinity',
    'rawtimers': 'android_lp32.py --suite rawtimers',
    'rawconnect': 'android_lp32.py --suite rawconnect',
    'rawfds': 'android_lp32.py --suite rawfds',
    'rawwaits': 'android_lp32.py --suite rawwaits',
    'rawsignals': 'android_lp32.py --suite rawsignals',
    'rawcalls': 'android_lp32.py --suite rawcalls',
    'pagealloc': 'android_lp32.py --suite pagealloc',
    'armatomics': 'android_lp32.py --suite armatomics',
    'pathparts': 'android_lp32.py --suite pathparts', 'aeabi': 'android_lp32.py --suite aeabi',
}


def paired_commands(name):
    # Recheck behavior without overwriting an existing published benchmark.
    receipt = f'"$TMPDIR/ndk-{name}-arm.json"'
    prefix = 'python3 -B tests/benchmarks/coverage/' + PAIRED_DRIVERS[name]
    return [f'{prefix} --record-moto {receipt}', f'{prefix} --use-moto {receipt}']


def content(report, scorecard):
    counts = report['verified'], report['failed'], report['untested']
    card = scorecard('android-ndk', 'Android NDK', counts, scope='Native C APIs')
    groups = defaultdict(Counter)
    details = []
    for row in report['results']:
        abi, symbol = row['id'].split('/', 1)
        groups[abi][row['status']] += 1
        if row['status'] != 'untested':
            args = ' · '.join(escape(value) if row['relative_tolerance'] == 0 else f'({escape(value)})'
                              for value in row['arguments'])
            results = ''.join('<td>' + ('Passed' if row['executors'][key]['passed'] else 'Failed') + '</td>'
                              for key in ('zx', 'native'))
            details.append(f'<tr><th scope="row">{escape(abi)}/{escape(symbol)}</th><td>{args}</td>{results}</tr>')
    summary = ''.join(f'<tr><th scope="row">{escape(abi)}</th><td>{counts["pass"]:,}</td>'
                      f'<td>{counts["fail"]:,}</td><td>{counts["untested"]:,}</td></tr>'
                      for abi, counts in sorted(groups.items()))
    device = report['device']
    phone = (f' ARMv7 measurements use a Moto e6 play with Android API {int(device["api"])}.'
             if device else '')
    if any(targets.ARM64 in abis for abis in report['targets_by_probe'].values()):
        phone += ' ARM64 measurements use a Pixel 4a with Android API 33.'
    measured = {name: ', '.join(map(escape, abis)) for name, abis in report['targets_by_probe'].items()}
    downloads = [f'<a href="/assets/{REPORT.name}" download>Download the inventory and original measurements</a>']
    commands = []
    for name, abis in [('', report['abis']), *report['targets_by_probe'].items()]:
        options = f' --{name}' if name else ''
        if targets.ARM in abis:
            options += ' --moto'
        if name:
            path, _, title = CAPTURES[name]
            downloads.append(f'<a href="/assets/{path.name}" download>Download {title} measurements</a>')
        if name.startswith('arm64-'):
            suite = name.removeprefix('arm64-')
            directory = 'tests/benchmarks/coverage/android-ndk-arm64'
            commands.append(f'python3 -B tests/benchmarks/coverage/android_arm64.py {suite} --verify {directory}')
            commands.append(f'python3 -B tests/benchmarks/coverage/android_arm64_pair.py {suite} {directory}/{suite}.json')
            continue
        if name == 'rawadvice':
            commands.append('python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawadvice')
            continue
        if name in PAIRED_DRIVERS:
            commands.extend(paired_commands(name))
            continue
        commands.append(f'npm run coverage:android-ndk --{options}')
        commands.append(f'python3 tests/benchmarks/coverage/android_ndk.py{options}')
    instructions = escape('\n'.join(commands))
    system_checks = [escape(CAPTURES[key][2]) for key in measured if CAPTURES[key][1] in SYSTEM_REFERENCES]
    return (f'<section id="android-ndk"><h1>Android NDK</h1><div class="standards-grid">{card}</div>'
            '<p>The inventory counts each symbol per library and ABI at API 35. '
            'ZX and native run on Linux x86-64. The table lists the reference architectures for each '
            f'program. Static NDK references target API 35.{phone} Tests include number parsing, '
            'UTF-8 conversions, memory operations, reseeding, nonlocal jumps, floating-point classification, '
            'file operations, redirected streams, formatted output, UTC dates, '
            'clock and signal behavior, floating-point state and math results converted '
            'to double.</p>'
            '<p>On 32-bit x86 and ARMv7, the calendar checks cover the 2038 boundary, time zones and '
            'caller-owned buffers. Path checks cover size queries and truncation. The two 64-bit ABIs '
            'do not export these legacy entry points.</p>'
            f'<p>On ARMv7, {len(system_checks)} programs call Android system libraries on the phone. '
            f'They cover {", ".join(system_checks)}. Playback and recording remain untested.</p>'
            f'<p>DEFLATE block checks on {measured["trees"]} cover bit alignment, symbol buffers, '
            'resets and decoding stored, fixed and dynamic blocks.</p>'
            '<p>A separate program checks bounded strings, C locale handles and conversions, '
            'error messages, Unicode conversion, numeric addresses, math, signal sets, searches, paths, '
            'unlocked streams and file offsets on small files. '
            f'Its measured targets are {measured["extensions"]}. Each result counts once.</p>'
            '<p>The POSIX program checks thread, lock and process attributes, CPU sets, '
            'checked libc calls, floating-point classification and resolver data. '
            'It does not start threads or processes, change host scheduling or send DNS queries. '
            f'Its measured targets are {measured["posix"]}.</p>'
            '<p>The I/O program checks explicit stream buffers, option parsing, mount records, '
            'terminal settings, descriptor sets and owner tags, and resolver error messages. '
            f'Its measured targets are {measured["io"]}.</p>'
            f'<p>On {measured["codetables"]}, the two libz encoder tables map every length from 3 to 258 '
            'and every distance from 1 to 32,768 to its RFC 1951 code.</p>'
            f'<p>Streaming compression on {measured["deflate"]} checks input and output counters, '
            'allocation, flush modes, preset dictionaries, gzip headers, state copies, '
            'bounds and decoded payloads. Valid encoders may choose different block layouts.</p>'
            f'<p>Incremental decompression on {measured["inflate"]} compares one-byte input and '
            'output, gzip metadata limits, partial matches, dictionary negotiation, checksum '
            'errors, split flush markers and recovery.</p>'
            f'<p>Callback decompression on {measured["back"]} checks caller-owned windows, '
            'unused input, malformed headers, allocation, callback failures and reuse.</p>'
            f'<p>File name checks on {measured["filenames"]} validate temporary names without creating '
            'files at those paths and compare IPC keys with device and inode metadata. '
            f'Priority checks on {measured["priorities"]} read scheduling policy limits.</p>'
            f'<p>Path checks on {measured["pathlimits"]} compare 20 selectors, descriptor lifetime, '
            'symlink resolution and the errors from terminal queries on files, directories, '
            'pipes and invalid descriptors. An attached terminal is outside these checks.</p>'
            f'<p>Numeric host records on {measured["hostnames"]} cover IPv4 and IPv6 literals, '
            'network bytes, aliases, exact and short result buffers and invalid address families. '
            'No DNS service is used.</p>'
            f'<p>Entropy checks on {measured["randomdraws"]} compare request limits, guard bytes, '
            'uniform bounds and distinct resolver IDs without storing random bytes. '
            f'All 17 getrandom checks run together on {measured["randomflags"]}. '
            'Repeated launches on the Moto produced different results. The ARMv7 getrandom '
            'entry remains unverified.</p>'
            f'<p>Location checks on {measured["loc"]} compare DNS wire bytes, fractional coordinates, '
            'altitude, precision, invalid axes and output bounds.</p>'
            f'<p>Resolver checks on {measured["questions"]} compare packet bytes, compressed question '
            'names, class and type, and truncation in both argument positions. No queries are sent.</p>'
            f'<p>Service checks on {measured["services"]} cover primary names, aliases, network-order '
            'ports, protocol selection and enumeration across 545 Bionic service records.</p>'
            f'<p>Diagnostic checks on {measured["diagnostics"]} compare stderr bytes, error counts, '
            'duplicate locations, resolver errors and signal descriptions. Separate processes check '
            f'cleanup after err on {measured["err"]}, errx on {measured["errx"]}, '
            f'verr on {measured["verr"]} and verrx on {measured["verrx"]}.</p>'
            f'<p>Timezone checks on {measured["zones"]} cover independent handles, fixed offsets, '
            'calendar normalization and process settings. The pinned x86 libraries disagree on '
            'summer conversion for an explicit US daylight rule. That separate comparison earns '
            f'no credit. Calendar parsing on {measured["calendar"]} checks both exported entry points, '
            'including the first unmatched byte and field changes on failure.</p>'
            f'<p>Shell commands on {measured["system"]} use the host shell. The checks distinguish '
            'normal exit codes from termination by SIGHUP, SIGKILL and SIGTERM.</p>'
            f'<p>Shared memory on {measured["segments"]} checks 31 cases per target, including immediate '
            'visibility through distinct pointers, permissions and detach. Bionic timings include private namespace setup. '
            f'On {measured["shmctl"]}, 11 controls check metadata, removal and key reuse. '
            'The i686 control passed only 1 of 11 cases and remains unverified. '
            'ZX attachments share data within one C image.</p>'
            f'<p>Semaphore controls on {measured["semctl"]} check all 36 changes and error cases. '
            f'Queue controls on {measured["msgctl"]} check 24 metadata, capacity and removal cases. '
            'The i686 reference passed only 6 of 36 and 4 of 24 respectively on this kernel. '
            'The downloads retain both diagnostics. Neither i686 control counts toward coverage.</p>'
            f'<p>System V semaphores on {measured["semops"]} check atomic transactions, '
            'undo limits and timeout expiry. Bionic timings include namespace isolation.</p>'
            f'<p>Private memory mappings on {measured["mappings"]} check zeroed pages, '
            'file lifetime after close, relocation, partial unmapping and discard.</p>'
            f'<p>Page checks on {measured["pages"]} compare residency after reads, writes and discard, '
            'access faults, protected pipe transfers, and immediate and on-fault locks. '
            'Image locks do not pin host memory.</p>'
            f'<p>Signal handlers on {measured["signal_stack"]} check local addresses, nested calls, '
            'stack reuse after a nonlocal jump and interruption of pause with and without SA_RESTART. '
            'Each timing includes two 5 ms alarm waits.</p>'
            f'<p>Process timers on {measured["intervals"]} check replacement, cancellation, '
            'alarm rounding and blocked signal delivery.</p>'
            f'<p>Login checks on {measured["logins"]} verify real UID lookup, buffer limits and '
            'the absence of a login record database in Bionic.</p>'
            f'<p>Hosts file checks on {measured["hostfile"]} verify record order, aliases, IPv4 and IPv6 '
            'reverse lookups and exact caller buffer limits in a private root without network traffic.</p>'
            f'<p>Named semaphore checks on {measured["namedsem"]} compare Bionic errors for open, close '
            'and unlink and verify that a rejected close preserves the permit count.</p>'
            f'<p>Resource limit checks on {measured["limits"]} compare both widths, the value returned '
            'by an exchange and the effect of changing the soft limit on new and existing descriptors.</p>'
            f'<p>Android property checks on {measured["properties"]} use a private property area. They verify '
            'lookup, traversal, long values, callback snapshots, change serials, bounded waits and device API level parsing.</p>'
            f'<p>Resolver state checks on {measured["resstate"]} cover initialization, recursion, DNSSEC flags, '
            'server matching and ignored host aliases. They send no DNS traffic.</p>'
            f'<p>Checks of Bionic data on {measured["libstate"]} compare all byte classifications, exercise the '
            'three standard streams and check thread state across a yield.</p>'
            f'<p>System V queues on {measured["messages"]} check private messages, selection, '
            'capacity and payload copying. Bionic timings include namespace isolation.</p>'
            f'<p>Thread and queued signals on {measured["sigdelivery"]} check payload order, sender identity, '
            'coalescing, ignore rules and synchronous handlers within one process. '
            f'Process signal checks on {measured["processkill"]} exercise kill against the calling process.</p>'
            f'<p>Each assertion round on {measured["assertions"]} checks nine signal exits and one normal exit. '
            f'Log mask checks on {measured["logmask"]} compare changes and queries. '
            f'Interface list checks on {measured["ifrelease"]} release independent snapshots. '
            f'Terminal requests on {measured["ioctl"]} exercise ioctl on private pseudoterminals.</p>'
            f'<p>ARM EABI memory helpers on {measured["aeabi"]} check copies, overlapping moves, fills and '
            'clears at different alignments. Link traces identify the versioned Bionic definitions. '
            'The checks compare the entire destination buffer, including both guards.</p>'
            f'<p>System C++ checks on {measured["cxxabi"]} compare allocation, matching delete calls, '
            'the nothrow tag, pure virtual termination and initialization guards against the pinned Android libstdc++ archive.</p>'
            f'<p>Filesystem statistics on {measured["volumes"]} cover paths, open files after unlink, '
            'duplicate descriptors, symlink resolution and unchanged output on error. ZX reports its '
            'memory-backed volume. The checks compare counter relationships and stable mount attributes.</p>'
            f'<p>File node checks on {measured["nodes"]} exercise descriptor-relative creation, named pipe '
            'data transfer, independent readers and writers, replacement and hangups. '
            f'File metadata on {measured["metadata"]} checks mapped ownership, mode changes, '
            'link and descriptor lookup, timestamps and invalid flags. '
            f'File watch queues on {measured["watchqueues"]} check names, moves and descriptor lifetimes. '
            f'Watch registration on {measured["watchadd"]} covers mask changes and duplicate watches.</p>'
            f'<p>Local interface checks on {measured["interfaces"]} compare loopback names, addresses, masks '
            'and Android network database lookups without network traffic.</p>'
            f'<p>Private pseudoterminals on {measured["ttypairs"]} check names, modes, input queues and window sizes. '
            f'The remaining controls on {measured["ttycontrols"]} include bidirectional bytes and flow control. '
            'The Moto denied several slave-side operations. All seven affected exports remain unverified on ARMv7.</p>'
            f'<p>Aligned allocations on {measured["alignment"]} check pointer alignment, invalid inputs, '
            'data preservation during resizing and release with ordinary heap allocations. '
            f'On {measured["usable"]}, malloc_usable_size checks the exact byte count after '
            'alignment, reuse, resizing and failed reallocarray requests. '
            f'On {measured["pagealloc"]}, valloc and pvalloc checks cover page boundaries, '
            'zero sizes, growth and overflow.</p>'
            f'<p>On {measured["rawadvice"]}, <code>__fadvise64</code> checks 64-bit ranges, all six advice '
            'values, error reporting and preservation of file contents and offsets. Only i686 exports this entry.</p>'
            f'<p>On {measured["rawcpu"]}, processor and NUMA node queries check affinity membership, '
            'independent output pointers, guard words and untouched legacy cache storage.</p>'
            f'<p>On {measured["rawaffinity"]}, direct affinity queries check the kernel mask length, '
            'CPU membership, short buffers and untouched bytes after the mask.</p>'
            f'<p>On {measured["rawtimers"]}, integer timer IDs exercise five clock domains, replacement '
            'deadlines, independent timers, expired deadlines and rejected IDs without sending signals.</p>'
            f'<p>On {measured["rawconnect"]}, local socket checks cover connection errors, two-way stream and '
            'sequenced-packet traffic, and datagram connection and disconnection.</p>'
            f'<p>On {measured["rawfds"]}, direct descriptor controls check duplication, shared file flags, '
            'close-on-exec, nonblocking mode and queued data in pipes and sockets.</p>'
            f'<p>On {measured["rawwaits"]}, direct poll, select and epoll calls check descriptor readiness, '
            'timeouts, interruption and restoration of the calling thread’s signal mask.</p>'
            f'<p>On {measured["rawsignals"]}, four direct signal calls check mask restoration, bounded reads '
            'of pending signals, delivery order and sender identity within one process.</p>'
            f'<p>On {measured["rawcalls"]}, seven low-level Bionic calls check the process ID, '
            'working directory, priority encoding, relative file access, split 64-bit seek offsets '
            'and filesystem statistics by path and descriptor.</p>'
            f'<p>Scheduling checks on {measured["schedset"]} change and restore the calling thread’s policy '
            'and CPU affinity, check rejected requests and read back priority changes in fresh processes. '
            'The two worker thread checks run only on the reference library and earn no coverage credit.</p>'
            f'<p>Thread name checks on {measured["prctl"]} compare PR_SET_NAME and PR_GET_NAME with '
            'pthreads, including byte truncation, padding and errors. Other prctl operations are outside this probe.</p>'
            f'<p>System and thread calls on {measured["machine"]} check live CPU, memory and process data, '
            'resource limits, scheduling, affinity, thread names, nested cleanup and timers with no notifications. The 150 named '
            'configuration selectors and five invalid numbers test one sysconf export per ABI.</p>'
            f'<p>DNS diagnostics on {measured["printq"]} compare complete printed messages, output streams, '
            'packet preservation and error state for local packets, including truncated input.</p>'
            f'<p>DNS resource record formatting on {measured["rrtext"]} compares parsed and separate '
            'fields, compressed names, relative owners, service and address records, encoded data, '
            'malformed records and short output buffers without sending queries.</p>'
            f'<p>Regular expressions on {measured["regex"]} compare byte ranges, longest matches, '
            'nested and repeated captures, C locale classes, bounded inputs with embedded zeros, '
            'error messages, short buffers and reuse after release.</p>'
            f'<p>Numeric address checks on {measured["numeric"]} compare IPv4 and IPv6 address lists, '
            'ports, protocol filters, canonical names and buffer limits without DNS.</p>'
            f'<p>Account checks on {measured["accounts"]} compare built-in names, per-user IDs, '
            'storage groups, enumeration and reentrant lookups with caller-owned buffers. '
            'Vendor account files are outside the measured scope.</p>'
            f'<p>Anonymous file checks on {measured["memfd"]} verify inode lifetime and seal enforcement. '
            f'Local socket checks on {measured["socketops"]} use unnamed pairs and abstract Unix addresses. '
            'They exercise streams, packets, message vectors, readiness and shutdown within a process. '
            f'Listener checks on {measured["listeners"]} include datagram rejection.</p>'
            f'<p>On {measured["threadexit"]}, main-thread destructors run in reverse registration order, '
            'including registrations made during cleanup. They finish before process finalizers on return from main.</p>'
            f'<p>Finalizer checks on {measured["finalizers"]} compare callback order, reentrant registration, '
            'per-library selection and immediate exit. '
            f'Environment checks on {measured["environment"]} cover program names, copied and borrowed '
            'assignments, replacement and removal within one process. '
            f'The environ checks on {measured["environ"]} compare inherited pointers, ordering, '
            'duplicate removal, vector growth and caller-owned replacement arrays.</p>'
            '<p>The Moto disagreed on invalid flags for splice, tee and vmsplice, datagram listen, '
            'watch registration with IN_MASK_CREATE, kill and anonymous file seals and execution. '
            'These seven exports remain unverified on ARMv7.</p>'
            f'<p>File locks on {measured["filelocks"]} check descriptor sharing and lock release. '
            f'Pipe transfers on {measured["splices"]} compare bytes and offsets within one process. '
            'These checks exclude kernel page pinning and lock contention between processes. '
            f'Timer checks on {measured["timers"]} include periodic overruns, disarming and '
            'wakeups through poll, select and epoll. The timings include the waits.</p>'
            f'<p>Stream checks on {measured["memstreams"]} exercise fixed and growing buffers, '
            'wide conversion errors, shared descriptor offsets, recursive locking on one thread, '
            'formatted output, callback retries and close failures.</p>'
            f'<p>Single-thread checks on {measured["sync"]} exercise mutex ownership and recursion, '
            'read and write exclusion, semaphore counts, timed waits, thread identity, local keys and '
            'one-time callbacks. Timings include finite waits. These checks exclude thread creation, '
            'cross-thread wakeups, process sharing and thread exit destructors.</p>'
            f'<p>Readiness checks on {measured["waitops"]} exercise pipes, event counters, blocked '
            'signals and level, edge and one-shot notifications. Timings include finite waits. Clock '
            'checks compare readings in the same time domain. Identity checks read the executing process, '
            'thread, session, user and groups. The image handles its own pending signals. These cases '
            'exclude external senders, nested epoll queues and indefinite waits with no ready event.</p>'
            f'<p>File range and transfer checks on {measured["storeops"]} compare readback, size and '
            'offsets after allocation, hole punching, vector I/O and transfers. Temporary files '
            'and directories must preserve permissions and suffixes. Descriptor ownership checks cover '
            'tag changes, duplication and reuse. Binary user attributes follow the inode across renames and unlinking. The image keeps file data in memory. Host disk '
            'persistence and Android warning delivery are outside these measurements.</p>'
            f'<p>Both epoll_pwait2 variants have measurements on {measured["pwait2"]}. '
            f'Twelve storage exports have measurements on {measured["storekernel"]}. These include '
            'descriptor range closure, same-file copies, vector append, file advice and extended '
            'attributes. The Moto failed checks in these groups, so the ARMv7 entries remain unverified.</p>'
            f'<p>The quick exit program on {measured["quick"]} checks the exact order of repeated callbacks. '
            'A callback terminates the process with a new status. Descriptor writes must survive while '
            'pending stream output and older handlers stay silent.</p>'
            f'<p>The standard stream checks on {measured["console"]} compare exact wide output and '
            'return counts, error messages and line reads from fixed input files. Normal exit must '
            'run both handlers in reverse registration order and return status zero.</p>'
            '<p>The DNS and generator program checks names, compression pointers, message sections, '
            'resource records and seeded 48-bit sequences. It sends no network traffic. '
            'On 32-bit targets the NDK exports its ns_* functions with two leading underscores. '
            f'Its measured targets are {measured["records"]}.</p>'
            '<p>The special functions program checks integer-order Bessel functions, locale selection, '
            'column widths, signal names, DNS presentation and Base64 conversion. '
            f'Its measured targets are {measured["special"]}.</p>'
            '<p>The file actions program checks list lifetime and descriptor errors without starting '
            'a child process. It also checks catalog errors, conversion bytes, buffer positions, '
            'partial writes, seeded sequences and restored generator state. '
            f'Its measured targets are {measured["objects"]}.</p>'
            '<p>File checks compare image-local paths, descriptor offsets, tree walks, pathname matching, '
            f'permissions and timestamps against {measured["fileops"]}. '
            f'Link and metadata checks cover {measured["linkmeta"]}. On ARMv7 the Moto denied '
            'hard-link creation, preventing full tests of six exports. With '
            'AT_SYMLINK_NOFOLLOW, fstatat and fstatat64 reported 18 bytes for a link whose '
            'target readlinkat returned in four bytes. Both x86 references and both Ziran '
            'executors reported four bytes. All eight ARMv7 exports remain uncredited.</p>'
            '<p>Checks against the pinned static libz archives cover checksums, combining partial '
            f'checksums, buffer limits, compressed data and invalid streams on {measured["zlib"]}. '
            f'Gzip file checks on {measured["gzip"]} include appends, flushes, file positions, '
            'transparent data, corrupt members and pushback after format detection. Immediate '
            'pushback before detection remains unverified because the i686 reference crashed.</p>'
            '<p>The signal program checks blocked and pending signals, handler masks, recursive '
            'delivery and mask restoration across nonlocal jumps. It exercises synchronous delivery '
            'within one image. External signals and host threads remain untested. '
            f'Its measured targets are {measured["signals"]}.</p>'
            '<p>The trap program checks exception masks, held environments and synchronous SIGFPE '
            'delivery from explicit raises. It does not test implicit arithmetic traps. '
            f'Its measured targets are {measured["traps"]}.</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th>ABI</th><th>Passed</th>'
            f'<th>Failing</th><th>Untested</th></tr></thead><tbody>{summary}</tbody></table></div>'
            f'{benchmark_table(report["timings"])}'
            '<h2 id="android-ndk-features">Measured symbols</h2><div class="table-wrap">'
            '<table class="inventory"><thead><tr><th>ABI, library and symbol</th><th>Inputs</th>'
            f'<th>ZX</th><th>Native</th></tr></thead><tbody>{"".join(details)}</tbody></table></div>'
            f'<p>{" · ".join(downloads)}</p>'
            f'<details><summary>Reproduce</summary><pre><code>{instructions}</code></pre></details></section>')
