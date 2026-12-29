"""Verify and time navigation on a 1,500-page document with sparse and dense links."""
import argparse
from pathlib import Path
import re
import statistics
import subprocess
import tempfile
from run import HERE, MODULE, document
from test_links import linked_index
from test_files import dense_portfolio


def build(binary, revision=None, timer=HERE/'benchmark.c'):
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
    command = ['cc', '-std=c99', '-O3', '-Wall', '-Wextra', '-Werror', '-I', MODULE]
    if revision:
        # Only these reader files differ. Include matching public types in both
        # translation units and keep the same benchmark and compiler flags.
        args = ['git', '-C', MODULE]
        sources = ['reader.h', 'dictionary.h', 'links.h', 'annotations.h', 'reader.c']
        subprocess.run([*args, 'diff', '--exit-code', '--quiet', revision, '--', '*.h', '*.inc',
                        ':(exclude)files.h', ':(exclude)reader.h', ':(exclude)dictionary.h', ':(exclude)links.h',
                        ':(exclude)annotations.h', ':(exclude)outlines.h', ':(exclude)viewer.h', ':(exclude)widgets.h'], check=True)
        header, dictionary, links, annotations, reader = [subprocess.check_output([*args, 'show', revision+':'+s]) for s in sources]
        if b'"widgets.h"' in annotations:
            widgets = subprocess.check_output([*args, 'show', revision+':widgets.h'])
            annotations = annotations.replace(b'#include "widgets.h"', widgets)
        if b'"outlines.h"' in reader:
            outlines = subprocess.check_output([*args, 'show', revision+':outlines.h'])
            reader = reader.replace(b'#include "outlines.h"', outlines)
        files = subprocess.check_output([*args, 'show', revision+':files.h'])
        reader = reader.replace(b'#include "files.h"', files)
        timer_body = timer.read_bytes()
        if b'PdfCollectionFolder' not in header:
            timer_body = b'#define BEFORE_FOLDERS 1\n' + timer_body
        if b'PdfCollection' not in header:
            timer_body = b'#define BEFORE_COLLECTION 1\n' + timer_body
        if b'PdfRequirement' not in header:
            timer_body = b'#define BEFORE_REQUIREMENTS 1\n' + timer_body
        if b'PdfProfileReference' not in header:
            timer_body = b'#define BEFORE_PROFILE_REFERENCE 1\n' + timer_body
        if b'PdfOutputIntent' not in header:
            timer_body = b'#define BEFORE_OUTPUT_INTENTS 1\n' + timer_body
        if b'PdfGeospatial' not in header:
            timer_body = b'#define BEFORE_GEO 1\n' + timer_body
        if b'PdfBoxGuide' not in header:
            timer_body = b'#define BEFORE_PRINT_OPTIONS 1\n' + timer_body
        if b'PdfViewport' not in header:
            timer_body = b'#define BEFORE_VIEWPORTS 1\n' + timer_body
        if b'PdfMetadata' not in header:
            timer_body = b'#define BEFORE_METADATA 1\n' + timer_body
        if b'PdfTransition' not in header:
            timer_body = b'#define BEFORE_TRANSITION 1\n' + timer_body
        if b'PdfPresentation' not in header:
            timer_body = b'#define BEFORE_PRESENTATION 1\n' + timer_body
        if b'PdfArticle' not in header:
            timer_body = b'#define BEFORE_ARTICLES 1\n' + timer_body
        if b'PdfOutline' not in header:
            timer_body = b'#define BEFORE_OUTLINES 1\n' + timer_body
        if b'PdfTarget' not in header:
            timer_body = b'#define BEFORE_EMBEDDED_TARGETS 1\n' + timer_body
        if b'page_actions_complete' not in header:
            timer_body = b'#define BEFORE_PAGE_ACTIONS 1\n' + timer_body
        if b'widget_actions_complete' not in header:
            timer_body = b'#define BEFORE_WIDGET_ACTIONS 1\n' + timer_body
        if b'PdfWidgetIcon' not in header:
            timer_body = b'#define BEFORE_WIDGET_ICONS 1\n' + timer_body
        if b'PdfWidgetAppearance' not in header:
            timer_body = b'#define BEFORE_WIDGET_APPEARANCE 1\n' + timer_body
        if b'PdfBorderDetails' not in header:
            timer_body = b'#define BEFORE_BORDER_DETAILS 1\n' + timer_body
        if b'start_ending' not in header:
            timer_body = b'#define BEFORE_LINE_DETAILS 1\n' + timer_body
        if b'PdfWidget' not in header:
            timer_body = b'#define BEFORE_WIDGETS 1\n' + timer_body
        for name, body in [('timer', timer_body), ('reader', b'\n'.join((dictionary, links, annotations, reader)))]:
            subprocess.run([*command, '-x', 'c', '-', '-c', '-o', binary.with_suffix('.'+name), *flags.split()],
                           input=(b'#define _POSIX_C_SOURCE 200809L\n'+header+b'\n'+body), check=True)
        subprocess.run(['cc', binary.with_suffix('.timer'), binary.with_suffix('.reader'), '-o', binary,
                        *flags.split(), '-lm'], check=True)
    else:
        subprocess.run([*command, timer, MODULE/'reader.c', '-o', binary, *flags.split(), '-lm'], check=True)


def map_sheet(count):
    views = []
    for j in range(count):
        x, y = 30*(j % 4), 30*(j//4)
        views.append(f'<< /BBox [{x} {y} {x+30} {y+30}] /Measure << /Subtype /GEO /GCS 8 0 R '
                     f'/PCSM [100 5 0 -2 200 0 0 0 1 {300+j} 400 0] /LPTS [0 0 0 1 1 1 1 0] '
                     f'/GPTS [{300+j} 400 {298+j} 600 {398+j} 605 {400+j} 405] >> >>')
    return document('1 0 0 rg 0 0 60 120 re f', media='0 0 120 120', catalog='/Version /2.0',
                    attributes='/VP ['+' '.join(views)+']', extra=[b'<< /Type /PROJCS /EPSG 3857 >>'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compare')
    parser.add_argument('--pairs', type=int, default=6, help='alternating timing pairs per case')
    parser.add_argument('--requirements', action='store_true')
    parser.add_argument('--profiles', action='store_true')
    parser.add_argument('--maps', action='store_true')
    parser.add_argument('--portfolio', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        current, baseline = Path(tmp)/'current', Path(tmp)/'baseline'
        build(current)
        if args.compare:
            build(baseline, args.compare)
        cases = [('single', 1), ('destinations', 480), ('ascending', 480), ('screens', 480),
                 ('legacy', 480), ('named', 480), ('branched', 480), ('wide', 480),
                 ('many', 480), ('large', 48), ('four', 480), ('repeated', 480), ('articles', 480)]
        if args.portfolio:
            cases = [('narrow', 4), ('portfolio', 64), ('single', 1), ('destinations', 480)]
        if args.maps:
            cases = [('map', 1), ('atlas', 16), ('single', 1), ('destinations', 480)]
        if args.profiles:
            cases = [('external-profile', 1), ('profile', 1), ('compressed-profile', 1), ('single', 1), ('destinations', 480)]
        if args.requirements:
            cases = [('requirement', 1), ('requirements', 27), ('single', 1), ('destinations', 480)]
        for mode, count in cases:
            if mode in ('requirement', 'requirements'):
                from test_pages import timed_requirements
                pdf = timed_requirements(document, count)
            elif mode == 'external-profile':
                from test_pages import referenced_profile
                pdf = referenced_profile(document, media='0 0 120 120', content='1 0 0 rg 0 0 60 120 re f')
            elif mode in ('profile', 'compressed-profile'):
                import zlib
                from test_pages import gray_profile, output_document
                raw = gray_profile()
                attrs = f'/N 1 /DL {len(raw)}'
                if mode == 'compressed-profile':
                    attrs += ' /Filter /FlateDecode'
                    raw = zlib.compress(raw)
                pdf = output_document(document, attrs=attrs, raw=raw, media='0 0 120 120', content='1 0 0 rg 0 0 60 120 re f')
            elif mode in ('map', 'atlas'):
                pdf = map_sheet(count)
            elif mode in ('portfolio', 'narrow'):
                pdf = dense_portfolio(document, count)
            else:
                pdf = linked_index(document, count, ascending=mode == 'ascending', screens=mode == 'screens',
                                   legacy=mode == 'legacy', named=mode == 'named', branched=mode == 'branched',
                                   leaf_size={'many': 720, 'large': 4200, 'wide': 1024, 'four': 1280}.get(mode, 0),
                                   leaf_links={'many': 30, 'large': 24, 'four': 120}.get(mode, 240),
                                   repeated=mode == 'repeated', articles=mode == 'articles')
            samples = {baseline: [], current: []} if args.compare else {current: []}
            for batch in range(args.pairs):
                for binary in list(samples)[::(-1 if batch%2 else 1)]:
                    line = subprocess.check_output([binary, mode, 'once'], input=pdf).decode()
                    samples[binary].append(float(re.search(r'median wall ([\d.]+)', line)[1]))
            for binary, values in samples.items():
                print(mode, binary.name, values, 'median ms', round(statistics.median(values), 4))
