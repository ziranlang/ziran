"""Check NDK probe selection and rejection of incomplete execution evidence."""

import argparse
from contextlib import redirect_stderr
import io
import json
from itertools import combinations
from pathlib import Path
import unittest

import ndk_behavior as behavior


class NdkProbes(unittest.TestCase):
    def setUp(self):
        self.parser = argparse.ArgumentParser()
        behavior.add_probes(self.parser)

    def test_configuration_selection_requires_matching_and_both_rank_directions(self):
        import ndk_configmatch_reference as ref
        import ndk_qualifiers
        groups = ref.probe.groups()
        self.assertEqual({key: len(cases) for key, cases in groups.items()}, {
            'AConfiguration_match': 64, 'AConfiguration_isBetterThan': 68})
        self.assertFalse(set(groups) & set(ndk_qualifiers.groups()))
        self.assertEqual(ref.probe.LIBRARIES, dict.fromkeys(groups, 'libandroid.so'))
        for body in groups['AConfiguration_isBetterThan'].values():
            self.assertIn('AConfiguration_isBetterThan(a, b,', body)
            self.assertIn('AConfiguration_isBetterThan(b, a,', body)
        rows = [name + ' 1' * len(cases) for name, cases in groups.items()]
        text = '\n'.join(rows)
        self.assertEqual(ref.validate(text), 132)
        with self.assertRaisesRegex(ValueError, 'country conflict'):
            ref.validate(text.replace(' 1\n', ' 0\n'))
        with self.assertRaisesRegex(ValueError, 'density 65534'):
            ref.validate(text[:-1] + '0')
        with self.assertRaises(ValueError):
            ref.validate(rows[0])

    def test_obb_requires_complete_metadata_and_rejection_checks(self):
        import ndk_obb_reference as ref
        groups = ref.probe.groups()
        self.assertEqual({key: len(cases) for key, cases in groups.items()}, {
            'AObbScanner_getObbInfo': 14, 'AObbInfo_getPackageName': 4,
            'AObbInfo_getVersion': 6, 'AObbInfo_getFlags': 5})
        self.assertEqual(ref.probe.LIBRARIES, dict.fromkeys(groups, 'libandroid.so'))
        rows = [name + ' 1' * len(cases) for name, cases in groups.items()]
        text = '\n'.join(rows)
        self.assertEqual(ref.validate(text), 29)
        for name, labels in groups.items():
            self.assertIn(f'from_system((const void *){name})', ref.device_program())
            for i, label in enumerate(labels):
                with self.subTest(name=name, label=label):
                    bad = text.replace(name + ' 1' * (i + 1), name + ' 1' * i + ' 0')
                    with self.assertRaises(ValueError) as failure:
                        ref.validate(bad)
                    self.assertIn(label, str(failure.exception))
        for bad in (text + ' 1', '\n'.join(rows[:-1]), text.replace('getVersion', 'delete')):
            with self.assertRaises(ValueError):
                ref.validate(bad)

    def test_sharedmem_requires_alias_and_protection_checks(self):
        import ndk_sharedmem_reference as ref
        groups = ref.probe.groups()
        self.assertEqual({key: len(cases) for key, cases in groups.items()}, {
            'ASharedMemory_create': 8, 'ASharedMemory_getSize': 8, 'ASharedMemory_setProt': 4})
        self.assertEqual(ref.probe.LIBRARIES, dict.fromkeys(groups, 'libandroid.so'))
        rows = [name + ' 1' * len(cases) for name, cases in groups.items()]
        text = '\n'.join(rows)
        self.assertEqual(ref.validate(text), 20)
        with self.assertRaisesRegex(ValueError, 'two simultaneous views'):
            ref.validate(text.replace(' 1\n', ' 0\n', 1))
        with self.assertRaisesRegex(ValueError, 'monotonic'):
            ref.validate(text[:-1] + '0')
        with self.assertRaises(ValueError):
            ref.validate('\n'.join(rows[:-1]))

    def test_looper_requires_complete_successful_dispatch_evidence(self):
        import ndk_looper_reference as ref
        groups = ref.probe.groups()
        expected = {'ALooper_' + name for name in ('forThread', 'prepare', 'wake', 'addFd',
                                                   'removeFd', 'pollOnce', 'pollAll')}
        self.assertEqual(set(groups), expected)
        self.assertEqual(ref.probe.LIBRARIES, dict.fromkeys(expected, 'libandroid.so'))
        rows = [name + ' 1' * len(cases) for name, cases in groups.items()]
        text = '\n'.join(rows)
        self.assertEqual(ref.validate(text), 24)
        for bad in ('\n'.join(rows[:-1]), text.replace('ALooper_wake', 'ALooper_release'),
                    text.replace(' 1', ' 0', 1), text + ' 1'):
            with self.subTest(output=bad), self.assertRaises(ValueError):
                ref.validate(bad)

    def test_each_option_selects_exactly_one_program(self):
        for name in [None, *behavior.PROBES]:
            with self.subTest(name=name):
                args = self.parser.parse_args(['--' + name] if name else [])
                selected = behavior.extra_program(**behavior.probe_options(args))
                self.assertEqual(selected.__name__ if selected else None, 'ndk_' + name if name else None)

    def test_conflicting_options_are_rejected_before_execution(self):
        for one, two in combinations(behavior.PROBES, 2):
            with self.subTest(one=one, two=two), redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as error:
                    self.parser.parse_args(['--' + one, '--' + two])
                self.assertEqual(error.exception.code, 2)
                with self.assertRaisesRegex(ValueError, 'Choose one'):
                    behavior.extra_program(**{k: k in (one, two) for k in behavior.PROBES})

    def test_unknown_probe_cannot_select_a_base_run(self):
        with self.assertRaisesRegex(ValueError, 'Unknown'):
            behavior.measure({}, object=True)

    def test_traps_never_use_an_arm_capture(self):
        pin = json.loads((behavior.HERE / 'android-ndk.json').read_text())
        with self.assertRaisesRegex(ValueError, 'x86'):
            behavior.record_moto(pin, Path(__file__), 9, traps=True)
        with self.assertRaisesRegex(ValueError, 'x86'):
            behavior.measure(pin, moto_capture=Path(__file__), traps=True)
        with self.assertRaisesRegex(ValueError, 'x86'):
            behavior.measure(pin, moto=True, traps=True)

    def test_file_partitions_preserve_every_call_and_postcondition(self):
        combined = behavior.extra_program(files=True).groups()
        paths = behavior.extra_program(fileops=True).groups()
        links = behavior.extra_program(linkmeta=True).groups()
        self.assertEqual(set(links), {'stat', 'stat64', 'lstat', 'lstat64', 'link', 'linkat',
                                      'fstatat', 'fstatat64'})
        self.assertTrue(paths.keys().isdisjoint(links))
        self.assertEqual({**paths, **links}, combined)
        self.assertEqual(len(combined), 106)
        self.assertEqual(sum(map(len, combined.values())), 425)
        for group in (paths, links):
            for name, checks in group.items():
                self.assertEqual(list(checks.items()), list(combined[name].items()))

    def test_kernel_partitions_preserve_every_call_and_postcondition(self):
        for group, common, specific, count in [('readiness', 'waitops', 'pwait2', 2),
                                               ('entropy', 'randomdraws', 'randomflags', 1),
                                               ('storage', 'storeops', 'storekernel', 12)]:
            original, first, second = [behavior.extra_program(**{name: True})
                                       for name in (group, common, specific)]
            with self.subTest(group=group):
                a, b = first.groups(), second.groups()
                self.assertEqual(len(b), count)
                self.assertTrue(a.keys().isdisjoint(b))
                self.assertEqual({**a, **b}, original.groups())
                for name, checks in original.groups().items():
                    self.assertEqual(list((a if name in a else b)[name].items()), list(checks.items()))
                for probe in (first, second):
                    self.assertEqual(getattr(original, 'MODULE_INPUTS', ()), getattr(probe, 'MODULE_INPUTS', ()))
                    self.assertTrue(set(original.INPUTS).issubset(probe.INPUTS))

    def test_kernel_differences_keep_whole_exports_and_exact_checks(self):
        import ndk_notify
        import ndk_processkill
        import ndk_senders
        import ndk_sigdelivery
        import ndk_watchadd
        import ndk_watchqueues
        import ndk_filelocks
        import ndk_listeners
        import ndk_pipes
        import ndk_rawconnect
        import ndk_rawcreate
        import ndk_rawsockets
        import ndk_socketops
        import ndk_sockets
        import ndk_splices

        for complete, common, specific, names, counts in [
            (ndk_notify, ndk_watchqueues, ndk_watchadd, {'inotify_add_watch'}, (17, 28)),
            (ndk_senders, ndk_sigdelivery, ndk_processkill, {'kill'}, (30, 7)),
            (ndk_rawsockets, ndk_rawconnect, ndk_rawcreate, {'__socket'}, (15, 19)),
            (ndk_sockets, ndk_socketops, ndk_listeners, {'listen'}, (128, 3)),
            (ndk_pipes, ndk_filelocks, ndk_splices, {'splice', 'tee', 'vmsplice'}, (27, 54)),
        ]:
            with self.subTest(probe=complete.__name__):
                left, right = common.groups(), specific.groups()
                self.assertEqual(set(right), names)
                self.assertTrue(left.keys().isdisjoint(right))
                self.assertEqual(set(left) | set(right), set(complete.groups()))
                for key, cases in complete.groups().items():
                    self.assertEqual(list((left if key in left else right)[key].items()), list(cases.items()))
                for part, count in zip((common, specific), counts, strict=True):
                    self.assertEqual(sum(map(len, part.groups().values())), count)
                    self.assertTrue(set(complete.INPUTS).issubset(part.INPUTS))
                    self.assertIn(complete, part.INPUTS)
                    self.assertEqual(getattr(part, 'MODULE_INPUTS', ()), getattr(complete, 'MODULE_INPUTS', ()))
                    self.assertEqual(part.LIBRARIES, complete.LIBRARIES)
                    with self.assertRaises(ValueError):
                        part.parse('')

    def test_arm_memory_abi_requires_direct_versioned_bionic_definitions(self):
        import ndk_aeabi
        groups = ndk_aeabi.groups()
        self.assertEqual((len(groups), sum(map(len, groups.values()))), (12, 336))
        for name in groups:
            reference = f'calls.o: reference to {name}'
            definition = f'libc.a(__aeabi.o): definition of {name}@@LIBC_N'
            builtin = f'libclang_rt.builtins-arm-android.a(runtime.o): definition of {name}'
            ndk_aeabi.check_link([reference, definition], 'calls.o', 'libc.a', {name})
            for lines in ([definition], [reference, builtin], [reference, definition, builtin],
                          [reference, definition.replace('@@LIBC_N', '@LIBC_PRIVATE')]):
                with self.subTest(name=name, lines=lines), self.assertRaises(ValueError):
                    ndk_aeabi.check_link(lines, 'calls.o', 'libc.a', {name})
        with self.assertRaises(ValueError):
            ndk_aeabi.parse('')

    def test_descriptor_interface_and_log_probes_require_every_result(self):
        for name, exports, checks in [('ioctl', 1, 31), ('ifrelease', 2, 16), ('logmask', 1, 16)]:
            with self.subTest(probe=name):
                self.check_complete_probe(name, exports, checks)

    def test_supervised_captures_bind_the_observer_and_all_dependencies(self):
        for name in ('cxxabi', 'assertions'):
            probe = behavior.extra_program(**{name: True})
            source = Path(probe.__file__)
            identity = behavior.moto_identity({'sha256': 'pin'}, source, source, probe)
            self.assertEqual(set(identity['probe']), {Path(m.__file__).name for m in (probe, *probe.INPUTS)})
            self.assertEqual(identity['probe'][source.name], behavior.digest(source))

    def test_pipe_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('pipes', 6, 81)

    def test_timer_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('timers', 3, 37)

    def test_environment_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('environment', 7, 32)

    def test_account_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('accounts', 15, 96)

    def test_memfd_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('memfd', 1, 25)

    def test_arm_reference_reports_failed_checks_before_saving_timings(self):
        probe = behavior.extra_program(memfd=True)
        groups = probe.groups()
        names = set(groups)
        rows = {name: [1] * len(cases) for name, cases in groups.items()}
        behavior.check_moto_results(probe, names, rows)
        for invalid in (0, 2, True):
            rows['memfd_create'][-1] = invalid
            with self.assertRaisesRegex(ValueError, 'memfd_create: sealed destination rejects pipe splice'):
                behavior.check_moto_results(probe, names, rows)
        rows['memfd_create'].pop()
        with self.assertRaisesRegex(ValueError, 'Incomplete ARM reference for memfd_create'):
            behavior.check_moto_results(probe, names, rows)
        with self.assertRaisesRegex(ValueError, 'Wrong ARM reference symbols'):
            behavior.check_moto_results(probe, names, {})

    def test_service_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('services', 5, 33)

    def test_diagnostic_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('diagnostics', 12, 44)

    def test_fatal_diagnostics_require_exact_output_and_cleanup(self):
        for name in ('err', 'errx', 'verr', 'verrx'):
            with self.subTest(name=name):
                probe = behavior.extra_program(**{name: True})
                self.assertEqual(list(probe.groups()), [name])
                reason = '' if name.endswith('x') else ': Permission denied'
                text = f'process: file=config code=0017{reason}\ncleanup\n'
                self.assertEqual(probe.parse(text), {name: [1, 1]})
                for bad in (text.replace('cleanup', ''), text.replace('0017', '17'), text + text):
                    with self.assertRaises(ValueError):
                        probe.parse(bad)

    def test_zone_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('zones', 8, 40)

    def test_calendar_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('calendar', 2, 122)

    def test_inflate_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('inflate', 18, 116)

    def test_deflate_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('deflate', 17, 154)

    def test_block_encoding_requires_all_six_exports(self):
        self.check_complete_probe('trees', 6, 102)

    def test_code_tables_require_every_symbol_interval(self):
        self.check_complete_probe('codetables', 2, 60)

    def test_back_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('back', 3, 37)

    def test_filename_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('filenames', 3, 31)

    def test_priority_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('priorities', 2, 22)

    def test_entropy_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('entropy', 6, 46)
        flags = behavior.extra_program(randomflags=True).groups()
        self.assertEqual(list(flags), ['getrandom'])
        self.assertEqual(len(flags['getrandom']), 17)

    def test_question_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('questions', 3, 58)

    def test_location_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('loc', 2, 57)

    def test_path_limits_are_distinct_and_require_every_result(self):
        self.check_complete_probe('pathlimits', 5, 88)

    def test_host_records_are_distinct_and_require_every_result(self):
        self.check_complete_probe('hostnames', 4, 66)

    def test_cxx_allocation_exports_follow_target_size_t(self):
        self.check_complete_probe('cxxabi', 13, 61)
        targets = behavior.targets
        names = behavior.extra_program(cxxabi=True).groups()
        for abi in (targets.X86, targets.X64, targets.ARM):
            exports = targets.exported_names(abi, names)
            size = 'm' if abi == targets.X64 else 'j'
            for base in ('_Znw', '_Zna'):
                for suffix in ('', 'RKSt9nothrow_t'):
                    self.assertEqual(exports[base + size + suffix], base + 'm' + suffix)
            self.assertEqual(exports['_ZdaPv'], '_ZdaPv')
            self.assertEqual(targets.exported_name(abi, '_ZnwmPv'), '_ZnwmPv')
        with self.assertRaises(ValueError):
            targets.exported_names(targets.X86, ('_Znwj', '_Znwm'))

    def test_pure_virtual_needs_both_the_diagnostic_and_signal(self):
        import sys
        from ndk_cxxabi import DIAGNOSTIC, observe_exit
        setup = 'import os, resource, sys; resource.setrlimit(resource.RLIMIT_CORE, (0, 0)); '
        for message, end, expected in [
            (DIAGNOSTIC, 'os.abort()', 1),
            ('unrelated error', 'os.abort()', 0),
            (DIAGNOSTIC, 'sys.exit(134)', 0),
            (DIAGNOSTIC + '\nnormal exit', 'os.abort()', 0),
        ]:
            source = setup + f'print({message!r}, file=sys.stderr, flush=True); ' + end
            self.assertEqual(observe_exit([sys.executable, '-c', source]),
                             f'__cxa_pure_virtual {expected}\n')

    def test_device_observer_requires_a_real_abort_and_exact_diagnostic(self):
        import os
        import subprocess
        import tempfile
        from ndk_cxxabi import DIAGNOSTIC, supervised_program

        # Exercise the supervisor independently of the pinned C++ library.
        source = r"""#define _GNU_SOURCE 1
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    fputs(getenv("MESSAGE"), stderr);
    if (getenv("RETURN")) return 134;
    abort();
}
"""
        with tempfile.TemporaryDirectory(prefix='cxx-observer-') as tmp:
            binary = Path(tmp) / 'supervisor'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-x', 'c', '-', '-o', binary],
                           input=supervised_program(source), text=True, check=True)
            for message, returns, expected in [
                ('allocator warning\n' + DIAGNOSTIC + '\n', False, 1),
                (DIAGNOSTIC + '\n', True, 0),
                ('', False, 0),
                ('prefix ' + DIAGNOSTIC, False, 0),
                (DIAGNOSTIC + '\n' + DIAGNOSTIC, False, 0),
                (DIAGNOSTIC + '\nnormal exit', False, 0),
                (DIAGNOSTIC + '\n' + 'x' * 8192, False, 0),
            ]:
                env = dict(os.environ, MESSAGE=message)
                env.pop('RETURN', None)
                if returns:
                    env['RETURN'] = '1'
                output = subprocess.check_output([binary], env=env, text=True, timeout=5)
                self.assertEqual(output, f'__cxa_pure_virtual {expected}\n')

    def test_node_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('nodes', 4, 50)

    def test_notification_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('notify', 4, 45)

    def test_shared_memory_partitions_keep_all_reference_checks(self):
        import ndk_shm
        segments = behavior.extra_program(segments=True)
        control = behavior.extra_program(shmctl=True)
        self.assertEqual({**segments.groups(), **control.groups()}, ndk_shm.groups())
        self.assertEqual(set(segments.groups()), {'shmget', 'shmat', 'shmdt'})
        self.assertEqual(set(control.groups()), {'shmctl'})
        for probe in (segments, control):
            self.assertIn('capset(&header, empty)', probe.program())
            self.assertIn(ndk_shm, probe.INPUTS)
            self.assertTrue(set(ndk_shm.INPUTS).issubset(probe.INPUTS))

    def test_ipc_controls_require_complete_vectors_and_isolated_execution(self):
        for key, count in [('semctl', 36), ('msgctl', 24), ('shmctl', 11), ('segments', 31)]:
            self.check_complete_probe(key, 3 if key == 'segments' else 1, count)
            options = {key: True}
            probe = behavior.extra_program(**options)
            self.assertIn('unshare(CLONE_NEWUSER | CLONE_NEWIPC)', probe.program())
            self.assertIn('build/zx-modules.so', probe.MODULE_INPUTS)
            with self.assertRaisesRegex(ValueError, 'private Linux namespaces'):
                behavior.record_moto({}, None, 0, **options)
            with self.assertRaisesRegex(ValueError, 'private Linux namespaces'):
                behavior.measure({'version': 'test'}, moto=True, **options)

    def test_ipc_control_diagnostics_reject_unexpected_reference_failures(self):
        for key in ('semctl', 'msgctl', 'shmctl'):
            probe = behavior.extra_program(**{key: True})
            ipc = behavior.ndk_mapped_ipc
            bits = [int(label in ipc.IA32_SUCCESSES[key]) for label in probe.groups()[key]]
            def line(values):
                return key + ' ' + ' '.join(map(str, values))
            ipc.check_ia32_diagnostic(probe, line(bits))
            for i in range(len(bits)):
                changed = bits.copy()
                changed[i] ^= 1
                with self.assertRaisesRegex(ValueError, 'Unexpected i686'):
                    ipc.check_ia32_diagnostic(probe, line(changed))

    def test_semaphore_transaction_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('semops', 3, 39)

    def test_mappings_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('mappings', 7, 56)

    def test_self_vectors_require_both_directions_and_every_transfer(self):
        self.check_complete_probe('self_vectors', 2, 62)
        probe = behavior.extra_program(self_vectors=True)
        groups = probe.groups()
        self.assertEqual({name: len(cases) for name, cases in groups.items()},
                         {'process_vm_readv': 31, 'process_vm_writev': 31})
        self.assertEqual(list(groups['process_vm_readv']), list(groups['process_vm_writev']))
        self.assertEqual({path.name for path in behavior.probe_inputs(probe)},
                         {'ndk_self_vectors.py', 'ndk_io.py', 'ndk_machine.py', 'ndk_mappings.py'})
        self.assertTrue({'modules/host/process_info.h', 'build/zx-modules.so'} <= set(probe.MODULE_INPUTS))
        for name, cases in groups.items():
            for i, label in enumerate(cases):
                outputs = {key: [1] * len(rows) for key, rows in groups.items()}
                outputs[name][i] = 0
                with self.subTest(name=name, case=label), self.assertRaises(ValueError) as error:
                    behavior.check_moto_results(probe, set(groups), outputs)
                self.assertIn(f'{name}: {label}', str(error.exception))

    def test_page_controls_require_all_access_and_lock_checks(self):
        self.check_complete_probe('pages', 7, 34)
        probe = behavior.extra_program(pages=True)
        self.assertEqual(set(probe.groups()), {'mincore', 'mprotect', 'mlock', 'mlock2',
                                               'munlock', 'mlockall', 'munlockall'})

    def test_signal_stack_checks_include_nested_delivery_and_alarm_interruption(self):
        self.check_complete_probe('signal_stack', 2, 9)
        probe = behavior.extra_program(signal_stack=True)
        self.assertEqual({key: len(rows) for key, rows in probe.groups().items()}, {'sigaltstack': 7, 'pause': 2})
        self.assertIn('build/zx-modules.so', probe.MODULE_INPUTS)

    def test_intervals_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('intervals', 3, 47)

    def test_logins_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('logins', 7, 30)

    def test_hostfile_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('hostfile', 5, 46)

    def test_namedsem_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('namedsem', 3, 20)

    def test_limits_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('limits', 4, 68)

    def test_properties_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('properties', 11, 81)

    def test_resstate_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('resstate', 6, 80)

    def test_volume_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('volumes', 8, 56)

    def test_libstate_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('libstate', 3, 42)

    def test_message_queue_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('messages', 3, 37)

    def test_signal_sender_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('senders', 5, 37)

    def test_metadata_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('metadata', 5, 53)

    def test_interface_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('interfaces', 10, 41)

    def test_terminal_calls_are_distinct_and_require_every_result(self):
        import ndk_terminals
        self.check_complete_probe('ttypairs', 10, 33)
        self.check_complete_probe('ttycontrols', 7, 24)
        pairs = behavior.extra_program(ttypairs=True).groups()
        controls = behavior.extra_program(ttycontrols=True).groups()
        self.assertTrue(pairs.keys().isdisjoint(controls))
        self.assertEqual(pairs | controls, ndk_terminals.groups())

    def test_aligned_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('alignment', 3, 150)

    def test_scheduling_requires_all_single_thread_cases(self):
        import ndk_scheduling
        self.check_complete_probe('schedset', 7, 22)
        measured = behavior.extra_program(schedset=True).groups()
        reference = ndk_scheduling.groups()
        self.assertEqual(measured.keys(), reference.keys())
        for name, checks in measured.items():
            self.assertEqual(checks, {k: reference[name][k] for k in checks})
        self.assertEqual({(name, label) for name, checks in reference.items()
                          for label in checks.keys() - measured[name].keys()},
                         {('nice', 'increment worker only'), ('setpriority', 'lower priority by worker TID')})

    def test_usable_requires_every_live_allocation_size_check(self):
        import ndk_heap
        self.check_complete_probe('usable', 1, 16)
        self.assertEqual(behavior.extra_program(usable=True).groups()['malloc_usable_size'],
                         ndk_heap.groups()['malloc_usable_size'])

    def test_environ_requires_all_process_state_vector_checks(self):
        import ndk_process_state
        self.check_complete_probe('environ', 1, 10)
        self.assertEqual(behavior.extra_program(environ=True).groups()['environ'],
                         ndk_process_state.groups()['environ'])

    def test_auxiliary_vector_preserves_the_process_state_checks(self):
        import ndk_auxv
        import ndk_process_state
        cases = ndk_auxv.groups()['getauxval']
        self.assertEqual(len(cases), 11)
        self.assertEqual(cases, ndk_process_state.groups()['getauxval'])
        for key in ('AT_EXECFN', 'AT_SECURE', 'AT_NULL', 'AT_CLKTCK', 'AT_PAGESZ'):
            self.assertIn(key, ndk_auxv.program())

    def test_arm64_link_inputs_match_the_full_library_inventory(self):
        import ndk_arm64_reference as arm
        from importlib import import_module
        from native import inventory
        entries = {key.split('@@')[0] for key in inventory('android-ndk', symbols=True)['symbols']}
        self.assertEqual(len(arm.SUITES), len(set(arm.SUITES)))
        symbols = set()
        for name in arm.SUITES:
            probe = None
            if name in arm.EXTRA:
                probe = import_module('ndk_' + name)
            elif name != 'base':
                probe = behavior.extra_program(**{name: True})
            for key, library in arm.declarations(probe).items():
                symbol = arm.targets.exported_name(arm.targets.ARM64, key)
                entry = f'{arm.targets.ARM64}/{library}:{symbol}'
                self.assertIn(entry, entries)
                symbols.add(entry)
        self.assertEqual(len(symbols), 1743)

    def test_prctl_preserves_all_thread_name_checks(self):
        import ndk_process_state
        self.check_complete_probe('prctl', 1, 9)
        self.assertEqual(behavior.extra_program(prctl=True).groups()['prctl'],
                         ndk_process_state.groups()['prctl'])

    def test_machine_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('machine', 32, 313)
        checks = behavior.extra_program(machine=True).groups()['sysconf']
        self.assertEqual(len(checks), 155)

    def test_dns_diagnostics_require_exact_text_and_return_state(self):
        probe = behavior.extra_program(printq=True)
        groups = probe.groups()
        self.assertEqual((len(groups), sum(map(len, groups.values()))), (3, 49))
        self.assertTrue(groups.keys().isdisjoint(name for name, _, _ in behavior.cases()))
        for name in behavior.PROBES.keys() - {'printq'}:
            self.assertTrue(groups.keys().isdisjoint(behavior.extra_program(**{name: True}).groups()), name)
        output = ''.join(f'{text}|{name} 1\n' for name, _, _, text, _ in probe.cases())
        self.assertEqual(probe.parse(output), {name: [1] * len(group) for name, group in groups.items()})
        for name in groups:
            marker = f'|{name} 1\n'
            for damaged in (output.replace(marker, 'x' + marker, 1),
                            output.replace(marker, f'|{name} 0\n', 1)):
                self.assertIn(0, probe.parse(damaged)[name])
            for damaged in (output.replace(marker, '', 1), output.replace(marker, f'|{name} 2\n', 1),
                            output[:-1], output + 'trailing'):
                with self.assertRaises(ValueError):
                    probe.parse(damaged)

    def test_record_text_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('rrtext', 2, 202)

    def test_regex_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('regex', 4, 118)

    def test_numeric_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('numeric', 3, 37)

    def test_sockets_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('sockets', 23, 131)

    def test_memstream_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('memstreams', 13, 77)

    def test_sync_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('sync', 73, 128)

    def test_readiness_calls_are_distinct_and_require_every_result(self):
        self.check_complete_probe('readiness', 56, 235)

    def check_complete_probe(self, key, symbols, assertions):
        probe = behavior.extra_program(**{key: True})
        groups = probe.groups()
        self.assertEqual((len(groups), sum(map(len, groups.values()))), (symbols, assertions))
        self.assertTrue(groups.keys().isdisjoint(name for name, _, _ in behavior.cases()))
        children = {'readiness': {'waitops', 'pwait2'},
                    'sockets': {'socketops', 'listeners'},
                    'pipes': {'filelocks', 'splices'},
                    'notify': {'watchqueues', 'watchadd'},
                    'senders': {'sigdelivery', 'processkill'},
                    'entropy': {'randomdraws', 'randomflags'}}.get(key, set())
        for name in behavior.PROBES.keys() - {key} - children:
            self.assertTrue(groups.keys().isdisjoint(behavior.extra_program(**{name: True}).groups()), name)
        output = ''.join(name + ' 1' * len(cases) + '\n' for name, cases in groups.items())
        self.assertEqual(probe.parse(output), {key: [1] * len(v) for key, v in groups.items()})
        for damaged in (output.replace(' 1', '', 1), output.replace(' 1', ' 2', 1), output + output):
            with self.assertRaises(ValueError):
                probe.parse(damaged)

    def test_storage_checks_have_distinct_symbols_and_fixed_case_counts(self):
        probe = behavior.extra_program(storage=True)
        groups = probe.groups()
        self.assertEqual(len(groups), 47)
        self.assertEqual(sum(map(len, groups.values())), 299)
        for name in ('files', 'io', 'objects', 'console'):
            self.assertTrue(groups.keys().isdisjoint(behavior.extra_program(**{name: True}).groups()))
        output = ''.join(name + ' 1' * len(cases) + '\n' for name, cases in groups.items())
        self.assertEqual(probe.parse(output), {key: [1] * len(v) for key, v in groups.items()})
        with self.assertRaises(ValueError):
            probe.parse(output.replace(' 1', '', 1))
        with self.assertRaises(ValueError):
            probe.parse(output + output)

    def test_console_requires_exact_text_counts_and_exit_order(self):
        probe = behavior.extra_program(console=True)
        output = ''.join(f'{text}|{name} 1\n' for name, _, text, _ in probe.cases())
        self.assertEqual(probe.parse(output), {name: [1] * len(group)
                                               for name, group in probe.groups().items()})
        for old, new, name in [('BA|', 'AB|', 'exit'), ('🙂', '?', 'putwchar'),
                               ('  λ', ' λ', 'wprintf'), ('ab   ||vw', 'ab  ||vw', 'vwprintf'),
                               ('perror 1', 'perror 0', 'perror'), ('gets 1', 'gets 0', 'gets')]:
            with self.subTest(name=name):
                self.assertIn(0, probe.parse(output.replace(old, new, 1))[name])
        for text in (output[:-1], output + 'extra\n', output.replace('BA|exit 1\n', '')):
            with self.assertRaises(ValueError):
                probe.parse(text)

    def test_finalization_requires_order_reentry_and_no_flush(self):
        probe = behavior.extra_program(finalizers=True)
        self.assertEqual(probe.parse('(CDA)//FPEB.'), {'__cxa_atexit': [1, 1], '__cxa_finalize': [1, 1, 1, 1],
                                                        '_Exit': [1]})
        self.assertTrue(probe.groups().keys().isdisjoint(name for name, _, _ in behavior.cases()))
        for name in behavior.PROBES.keys() - {'finalizers'}:
            self.assertTrue(probe.groups().keys().isdisjoint(behavior.extra_program(**{name: True}).groups()))
        for text in ('(CA)//FPEB.', '(CDA)/A/FPEB.', '(CDA)//EFPB.', '(CDA)//FPEB.!', '(CDA)//FPEB.pending'):
            with self.assertRaises(ValueError):
                probe.parse(text)

    def test_main_thread_destructors_are_distinct_from_process_finalizers(self):
        probe = behavior.extra_program(threadexit=True)
        self.assertEqual(probe.parse('(X)BCAP'), {'__cxa_thread_atexit_impl': [1, 1, 1, 1]})
        for text in ('(XA)BCP', '(X)BACP', '(X)BC?P', '(X)P', '(X)PBCA', '(X)BCAPP', '(X)BCAP\n'):
            with self.subTest(text=text), self.assertRaises(ValueError):
                probe.parse(text)

    def test_quick_exit_requires_exact_order_and_no_flush(self):
        probe = behavior.extra_program(quick=True)
        self.assertEqual(probe.parse('>BBA.'), {'quick_exit': [1], '_exit': [1], 'at_quick_exit': [1]})
        for text in ('>BA.', '>ABB.', '>BBA.!', '>BBA.pending', '>BBA', '>BBA.\n'):
            with self.assertRaises(ValueError):
                probe.parse(text)

    def test_invalid_rows_never_count_as_evidence(self):
        for name in ('records', 'special', 'traps', 'objects', 'signals', 'files',
                     'fileops', 'linkmeta', 'storage', 'zlib', 'gzip', 'console', 'quick', 'sync', 'memstreams', 'readiness',
                     'waitops', 'pwait2', 'storeops', 'storekernel', 'finalizers', 'threadexit', 'timers', 'pipes', 'environment'):
            args = self.parser.parse_args(['--' + name])
            probe = behavior.extra_program(**behavior.probe_options(args))
            with self.subTest(name=name):
                for text in ('', 'unrelated 1\n', next(iter(probe.groups())) + ' 2\n'):
                    with self.assertRaises(ValueError):
                        probe.parse(text)


if __name__ == '__main__':
    unittest.main()
