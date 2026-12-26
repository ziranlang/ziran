"""Compare the portable recurrence entry with python-dateutil on the same rules."""

import json
import subprocess
import tempfile
from datetime import datetime
from itertools import islice
from pathlib import Path

from dateutil.rrule import rrulestr

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
START = '20240131T091527'
CASES = [
    ('Daily count', START, 'RRULE:FREQ=DAILY;COUNT=4'),
    ('Monthly gaps', START, 'FREQ=MONTHLY;COUNT=8'),
    ('Leap anniversaries', '20200229', 'FREQ=YEARLY;COUNT=5'),
    ('Date cutoff', '20240226', 'FREQ=DAILY;UNTIL=20240229'),
    ('UTC cutoff', START+'Z', 'FREQ=HOURLY;UNTIL=20240131T121527Z'),
    ('Weekly default', START, 'FREQ=WEEKLY;INTERVAL=3'),
    ('Week from Monday', START, 'FREQ=WEEKLY;INTERVAL=2;BYDAY=SU,WE;WKST=MO'),
    ('Week from Sunday', START, 'FREQ=WEEKLY;INTERVAL=2;BYDAY=SU,WE;WKST=SU'),
    ('Last weekday', START, 'FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1'),
    ('Ordinal weekdays', START, 'FREQ=MONTHLY;BYDAY=1TU,-2FR'),
    ('Year ordinals', START, 'FREQ=YEARLY;BYDAY=-1SU,+2MO'),
    ('Month ordinals', START, 'FREQ=YEARLY;BYMONTH=3,11;BYDAY=2SU'),
    ('Year days', START, 'FREQ=YEARLY;BYYEARDAY=1,-1,60,366'),
    ('Month days', START, 'FREQ=MONTHLY;BYMONTHDAY=1,-1,31'),
    ('Weeks across years', START, 'FREQ=YEARLY;BYWEEKNO=1,-1;BYDAY=MO,SU'),
    ('Sunday weeks', START, 'FREQ=YEARLY;BYWEEKNO=2,-2;WKST=SU;BYDAY=WE'),
    ('Friday 13th', START, 'FREQ=MONTHLY;BYMONTHDAY=13;BYDAY=FR'),
    ('Time product', START, 'FREQ=DAILY;BYHOUR=19,9;BYMINUTE=15,45;BYSECOND=0,30'),
    ('Time positions', START, 'FREQ=DAILY;BYHOUR=6,9,18;BYSETPOS=-1,1,3'),
    ('Hourly phase', START, 'FREQ=HOURLY;INTERVAL=5;BYHOUR=9,14;BYMINUTE=5,55'),
    ('Minute phase', START, 'FREQ=MINUTELY;INTERVAL=17;BYSECOND=5,55;BYMINUTE=15,32'),
    ('Second phase', START, 'FREQ=SECONDLY;INTERVAL=7;BYSECOND=0,7,14'),
    ('Midnight', '20231231T235958', 'FREQ=SECONDLY;COUNT=5'),
    ('Case and order', START, 'count=3;freq=daily;byday=fr'),
    ('End of calendar', '99991230T235958', 'FREQ=DAILY;COUNT=4'),
    ('First week', '00010101', 'FREQ=WEEKLY;WKST=SU;BYDAY=MO,SA;COUNT=3'),
    ('Before epoch', '18991231', 'FREQ=MONTHLY;COUNT=4'),
    ('Non-leap century', '20960229', 'FREQ=YEARLY;COUNT=3'),
    ('Capped count', START, 'FREQ=DAILY;COUNT=25'),
    ('Partial first period', START, 'FREQ=MONTHLY;BYDAY=MO;BYSETPOS=1;COUNT=2'),
    ('Full final period', START, 'FREQ=MONTHLY;BYDAY=MO;BYSETPOS=-1;UNTIL=20240318T091527'),
    ('Large product', START, 'FREQ=YEARLY;BYDAY=MO,TU,WE,TH,FR;BYHOUR=0,1,2,3;BYSETPOS=1,-1'),
    ('Repeated values', START, 'FREQ=DAILY;BYSECOND=30,30,10;COUNT=3'),
    ('Minute positions', START, 'FREQ=MINUTELY;BYSECOND=11,22,33;BYSETPOS=-2'),
    ('Empty interval', START, 'FREQ=MONTHLY;BYMONTH=2;BYMONTHDAY=31;UNTIL=20251231T000000'),
]
INVALID = ['COUNT=4', 'FREQ=BAD', 'FREQ=DAILY;COUNT=0', 'FREQ=DAILY;INTERVAL=0',
           'FREQ=DAILY;COUNT=1;UNTIL=20250101T000000', 'FREQ=DAILY;BYDAY=2MO',
           'FREQ=MONTHLY;BYMONTHDAY=0', 'FREQ=DAILY;BYHOUR=24', 'FREQ=DAILY;BYMINUTE=60',
           'FREQ=DAILY;BYSECOND=61', 'FREQ=DAILY;BYSETPOS=1', 'FREQ=DAILY;BYMONTH=1,',
           'FREQ=DAILY;FREQ=MONTHLY', 'FREQ=WEEKLY;BYMONTHDAY=5', 'FREQ=DAILY;WKST=XY',
           'FREQ=YEARLY;BYWEEKNO=1;BYDAY=1MO', 'FREQ=DAILY;COUNT=2147483648']


def reference(start, rule, limit):
    values = rrulestr(rule, dtstart=datetime.fromisoformat(start))
    pattern = '%m%d' if len(start) == 8 else '%m%dT%H%M%S'
    if start.endswith('Z'):
        pattern += 'Z'
    return ','.join(f'{v.year:04d}' + v.strftime(pattern) for v in islice(values, limit))


def main():
    rows = []
    lines = [f'import {{expandRRule}} from "{ROOT}/modules/time/recurrence.c";',
             'import {print} from "ziran";',
             'function show(values: string[] | null) { print(values === null ? "invalid" : "[" + values.join(",") + "]"); }']
    for label, start, rule in CASES + [('Reject invalid rule', START, x) for x in INVALID]:
        expression = f'expandRRule("{start}", "{rule}", 12)'
        expected = 'invalid' if rule in INVALID else '[' + reference(start, rule, 12) + ']'
        rows.append(dict(label=label, expression=expression, expected=expected))
        lines.append(f'show({expression});')
    # dateutil raises or searches to year 9999 for these empty sets.
    for rule in ('FREQ=SECONDLY;INTERVAL=2;BYSECOND=0',
                 'FREQ=HOURLY;INTERVAL=24;BYHOUR=10',
                 'FREQ=SECONDLY;BYSECOND=10;BYSETPOS=2'):
        expression = f'expandRRule("{START}", "{rule}", 12)'
        rows.append(dict(label='Unreachable selection', expression=expression, expected='[]'))
        lines.append(f'show({expression});')
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'recurrences.ts'
        path.write_text('\n'.join(lines))
        output = subprocess.check_output(['./ziran', 'run', path], cwd=ROOT, text=True, timeout=90)
    for row, actual in zip(rows, output.splitlines(), strict=True):
        row['actual'] = actual
    (HERE / 'recurrence-results.json').write_text(json.dumps(rows, indent=2) + '\n')
    failures = [row for row in rows if row['expected'] != row['actual']]
    for row in failures[:5]:
        print(row)
    print(f'{len(rows)-len(failures)}/{len(rows)} recurrence cases passed')
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
