"""Verify prescribed text boundaries with the API 37 SegmentFinder implementation."""
import json
from pathlib import Path
import sys

import value_classes as values

BASE = 'android/text/SegmentFinder'
PRESCRIBED = BASE + '$PrescribedSegmentFinder'
CHECKS = 'com/android/internal/util/Preconditions'
METHODS = ('previousStartBoundary', 'previousEndBoundary', 'nextStartBoundary', 'nextEndBoundary')


def sources(archive):
    # Keep the full class hierarchy. Drop only annotations and imports used by
    # annotations or Javadoc. Include the original throwing validation helper.
    finder = archive.read('src/' + BASE + '.java').decode()
    for fragment in ('import android.annotation.IntRange;', 'import androidx.annotation.NonNull;',
                     'import android.graphics.RectF;', '@android.ravenwood.annotation.RavenwoodKeepWholeClass',
                     '@IntRange(from = 0)', '@NonNull'):
        finder = finder.replace(fragment, '')
    lines = archive.read('src/' + CHECKS + '.java').decode().splitlines(keepends=True)
    checks = ''.join(lines[61:67] + lines[858:861]).replace('@CompileTimeConstant ', '')
    return {BASE: finder, CHECKS: 'package com.android.internal.util; public class Preconditions {\n' + checks + '}\n'}


def generate(archive, platform):
    ids = [PRESCRIBED + '#<init>([I)V', *(PRESCRIBED + '#' + method + '(I)I' for method in METHODS)]
    if set(ids) != values.members(platform.read(PRESCRIBED + '.class'), PRESCRIBED):
        raise ValueError('Unexpected SDK prescribed segment surface')
    lines = ['import android.text.SegmentFinder.PrescribedSegmentFinder;',
             'public class Boundaries { public static void main(String[] args) {',
             'int[] ranges = new int[]{2,5,5,7,11,14,17,20};',
             'PrescribedSegmentFinder f = new PrescribedSegmentFinder(ranges);',
             'int before = f.nextEndBoundary(12);',
             'ranges[5] = 15;',
             'System.out.println(before + "/" + f.nextEndBoundary(12));']
    for method in METHODS:
        # Compare strict neighbors, including a shared endpoint and a gap.
        calls = [f'f.{method}({offset})' for offset in (-1, 0, 2, 4, 5, 6, 7, 9, 11, 15, 19, 20, 21)]
        lines.append('System.out.println(' + ' + "/" + '.join(calls) + ');')
    return sources(archive), {'Boundaries': dict(ids=ids, source='\n'.join([*lines, '}}', '']))}


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
