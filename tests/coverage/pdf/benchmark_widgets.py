"""Compare complete AcroForm page reads against the original widget implementation."""
import argparse
import json
from pathlib import Path
from statistics import median
import subprocess
import tempfile
from benchmark_links import build
from run import HERE, MODULE, document
from test_widgets import ICON, TYPES, dense, fixture


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compare', default='c7f07128b7eb6d6489f98c37994962c55565e933')
    parser.add_argument('--borders', action='store_true', help='Add an explicit dashed border to every timed widget')
    parser.add_argument('--icons', action='store_true', help='Time push buttons sharing a compressed icon')
    args = parser.parse_args()

    def timed_document(content, **kwargs):
        if args.borders:
            kwargs['extra'] = [obj.replace(b'/Subtype /Widget', b'/Subtype /Widget /BS << /W 2 /S /D /D [4 2] >>')
                               for obj in kwargs['extra']]
        if args.icons:
            objects = kwargs['extra']
            objects[0] = objects[0].replace(b'/FT /Tx /Ff 1', b'/FT /Btn /Ff 65536')
            mk = f'/MK << /TP 1 /I {8+len(objects)} 0 R /IF << /FB true >> >>'.encode()
            for i in range(1, len(objects)):
                objects[i] = objects[i].split(b' /V (')[0] + b' ' + mk + b' >>'
            objects.append(ICON)
        return document(content, **kwargs)

    with tempfile.TemporaryDirectory() as tmp:
        baseline, current = Path(tmp)/'baseline', Path(tmp)/'current'
        timer = HERE/'benchmark_widgets.c'
        build(baseline, args.compare, timer)
        build(current, timer=timer)
        # Compare entire JSON records and RGB frames independently of timing.
        old_probe, new_probe = Path(tmp)/'old-probe', Path(tmp)/'new-probe'
        header = subprocess.check_output(['git', '-C', MODULE, 'show', args.compare+':reader.h'])
        if args.icons and b'PdfWidgetAppearance' not in header:
            parser.error('--icons requires a comparison reader with MK support')
        if b'PdfWidget' in header:
            build(old_probe, args.compare, HERE/'probe.c')
            build(new_probe, timer=HERE/'probe.c')

            def verify_output(data):
                before, after = [subprocess.check_output([probe, '--widgets', '120'], input=data, timeout=15)
                                 for probe in (old_probe, new_probe)]
                if b'PdfWidgetIcon' not in header:
                    old_header, old_records, old_rgb = before.split(b'\n', 2)
                    new_header, new_records, new_rgb = after.split(b'\n', 2)
                    result = json.loads(new_records)
                    for w in result['widgets']:
                        if b'PdfWidgetAppearance' not in header:
                            assert w.pop('H') == 'I' and w.pop('MK') is None
                        elif w['MK'] is not None:
                            mk = w['MK']
                            assert mk.pop('SW') == 'A' and mk.pop('S') == 'P' and mk.pop('A') == [0.5, 0.5]
                            assert mk.pop('FB') == 1 and len(mk.pop('icons')) == 1
                    assert (old_header, json.loads(old_records), old_rgb) == (new_header, result, new_rgb)
                else:
                    assert before == after, 'Widget metadata or raster mismatch'

            for model in TYPES:
                for merged in (True, False):
                    verify_output(fixture(document, model, merged=merged))
            verify_output(fixture(document, FT=None, Ff=None, ancestor='/FT /Tx /Ff 3 /MaxLen 21 /V (family) /Q 1'))
            verify_output(fixture(document, 'FieldChoice', Ff='2097152', Opt='[(X) (Y)]', I='[0 1]', V='[(X) (Y)]'))
        for count in (1, 8, 128, 512, 1024):
            data = dense(timed_document, count)
            if old_probe.exists():
                verify_output(data)
            samples = {baseline: [], current: []}
            for batch in range(6):
                for binary in list(samples)[::(-1 if batch%2 else 1)]:
                    result = subprocess.check_output([binary, str(count), str(int(args.borders)), str(int(args.icons))], input=data, timeout=30)
                    reads = list(map(float, result.splitlines()))
                    assert len(reads) == 9
                    samples[binary].append(median(reads))
            for binary, runs in samples.items():
                print(count, binary.name, runs, 'median ms', round(median(runs), 6))
