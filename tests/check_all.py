#!/usr/bin/env python3
"""Run the SDK checks in order, or select groups with npm run check:all -- GROUP ..."""
import argparse
from pathlib import Path
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
GROUPS = {
    'repositories': [
        'npm run check:layout',
        'python3 tests/build_places.py',
        'sh src/ui/tests/run.sh',
        'sh src/platform/tests/run.sh',
        'python3 -B zx-runner/tests/provider_sources.py',
    ],
    'packages': [
        'python3 tools/packages/align.py check',
        'python3 tools/packages/tests/raise_pins.py',
        'python3 tests/check_committed.py',
        'python3 tools/packages/tests/published.py',
        'python3 tools/packages/tests/direct_address.py',
    ],
    'interfaces': [
        'python3 tools/zx-opcodes.py --check',
        'npm run bindings:check',
        'python3 tools/check-source-types.py',
        'npm run check:examples',
        'tsc -p src/platform/web/tsconfig.json',
    ],
    'compiler': [
        'make -s build/ziran-compile',
        'python3 tests/compiler/version.py',
        'python3 tests/compiler/library_on_demand.py',
        'python3 tests/compiler/languages.py',
        'python3 -B tests/compiler/check.py --regressions',
        'python3 tests/compiler/image_table_alignment.py',
        'python3 tests/compiler/native_ir_hygiene.py',
        'python3 tests/compiler/package_identity.py',
        'python3 tests/compiler/native_size.py',
        'python3 tests/compiler/native_patterns.py',
        'python3 tests/compiler/app_sizes.py',
        'python3 tests/compiler/host_header_cache.py',
        'python3 tests/compiler/native_routes.py',
        'python3 tests/compiler/host_calls.py',
    ],
    'values': [
        'python3 tests/zx-image/math_operations.py',
        'node --experimental-transform-types --no-warnings tests/zx-image/web_memory.ts',
        'python3 tests/zx-image/boxed.py',
        'python3 tests/zx-image/primitive_methods.py',
        'python3 tests/zx-image/function_methods.py',
        'python3 tests/zx-image/object_methods.py',
        'python3 tests/zx-image/object_conversions.py',
        'python3 tests/zx-image/symbol_statics.py',
        'python3 tests/zx-image/realm_methods.py',
        'python3 tests/zx-image/plain_constructors.py',
        'python3 tests/zx-image/too_deep.py',
        'python3 tests/zx-image/realm_libraries.py',
        'python3 tests/zx-image/script_values.py',
        'python3 tests/zx-image/host_parents.py',
        'python3 tests/zx-image/script_classes.py',
    ],
    'dom': [
        'python3 tests/zx-image/page_scripts.py',
        'python3 tests/zx-image/host_classes.py',
        'python3 tests/zx-image/custom_elements.py',
        'python3 tests/zx-image/node_classes.py',
        'python3 tests/zx-image/page_selectors.py',
        'python3 tests/zx-image/page_lists.py',
        'python3 tests/zx-image/page_form_controls.py',
        'python3 tests/zx-image/page_selection.py',
        'python3 tests/zx-image/page_tree.py',
        'python3 tests/zx-image/page_walkers.py',
        'python3 tests/zx-image/page_window.py',
        'python3 tests/zx-image/web_services.py',
        'python3 tests/zx-image/page_styles.py',
        'python3 tests/zx-image/page_sheets.py',
        'python3 tests/zx-image/page_events.py',
        'python3 tests/zx-image/page_boxes.py',
        'python3 tests/zx-image/page_rects.py',
        'python3 tests/zx-image/page_attributes.py',
        'python3 tests/zx-image/page_observers.py',
    ],
    'execution': [
        'python3 tests/zx-image/generator_calls.py',
        'python3 tests/zx-image/member_kinds.py',
        'python3 tests/zx-image/array_kinds.py',
        'python3 tests/zx-image/shared_methods.py',
        'python3 tests/zx-image/object_statics.py',
        'python3 tests/zx-image/library_order.py',
        'python3 tests/zx-image/lazy_members.py',
        'python3 tests/zx-image/numeric_random.py',
        'python3 tests/zx-image/loop_values.py',
        'python3 tests/zx-image/loop_shapes.py',
        'python3 tests/zx-image/loop_ranges.py',
        'python3 tests/zx-image/inner_loops.py',
        'python3 tests/zx-image/counted_ends.py',
        'python3 tests/zx-image/record_shapes.py',
        'python3 tests/zx-image/call_shapes.py',
        'python3 tests/zx-image/closure_shapes.py',
        'python3 tests/zx-image/console_lines.py',
        'python3 tests/zx-image/print_flush.py',
    ],
    'javascript': [
        'python3 tests/zx-image/number_methods.py',
        'python3 tests/zx-image/string_methods.py',
        'python3 tests/zx-image/js_regexp.py',
        'python3 tests/zx-image/array_methods.py',
        'python3 tests/zx-image/typed_array_methods.py',
        'python3 tests/zx-image/collection_methods.py',
        'python3 tests/zx-image/buffer_methods.py',
        'python3 tests/zx-image/pattern.py',
        'python3 tests/zx-image/destructuring.py',
        'python3 tests/zx-image/js_json_work.py',
        'python3 tests/zx-image/js_json_adapter.py',
    ],
    'images': [
        'python3 tests/compiler/native_early_targets.py',
        'python3 tests/zx-image/shipped_reader.py',
        'npm run check:packages',
        'python3 tests/zx-image/result_type.py',
        'python3 tests/zx-image/awaitables.py',
        'python3 tests/zx-image/web_programs.py --operations',
    ],
    'react-native': [
        'node --experimental-transform-types --no-warnings tests/coverage/react-native/properties.ts',
        'node --experimental-transform-types --no-warnings tests/coverage/react-native/names.ts',
    ],
    'native': [
        'python3 tests/compiler/power.py',
        'python3 tests/compiler/build_steady.py',
    ],
    'runtime': [
        'python3 tests/runtime/json_host.py',
        'python3 tests/runtime/kept_code.py',
        'python3 tests/runtime/number_conversions.py',
        'python3 tests/runtime/passed_values.py',
    ],
    'hosts': [
        'python3 tools/packages/tests/local_links.py',
        'python3 tests/build_folders.py',
        'python3 tests/old_cache.py',
        'python3 tests/android/openssl_abis.py',
        'python3 tests/android/tiny_png.py',
        'python3 tests/private_display.py',
        'python3 tests/private_app.py',
    ],
    'coverage': [
        'node --experimental-transform-types --no-warnings tests/coverage/scoring.test.ts',
    ],
    'integration': [
        'python3 tests/compiler/driver_uses_html_operands.py',
        'python3 tests/gpu_texture_test.py',
        'python3 tests/compiler/program_end.py',
        'python3 tests/compiler/freed_blocks.py',
        'python3 tests/compiler/date_places.py',
        'python3 tests/compiler/sdk_places.py',
        'python3 tests/compiler/text_joins.py',
        'python3 tests/compiler/call_depth.py',
    ],
    'runner': [
        'npm run check:runner',
    ],
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--list', action='store_true', help='print selected checks without running them')
    parser.add_argument('groups', nargs='*', metavar='GROUP', help=', '.join(GROUPS))
    args = parser.parse_args()
    unknown = set(args.groups) - GROUPS.keys()
    if unknown:
        parser.error('unknown groups: ' + ', '.join(sorted(unknown)))
    for name, commands in GROUPS.items():
        if args.groups and name not in args.groups:
            continue
        for command in commands:
            print(f'[{name}] {command}', flush=True)
            if not args.list:
                status = subprocess.run(shlex.split(command), cwd=ROOT).returncode
                if status:
                    return status
    return 0


if __name__ == '__main__':
    sys.exit(main())
