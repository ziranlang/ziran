"""Compare real imports on CPython and Linux ZX. Use the README's PYTHONPATH.

Inventory each package's __all__, dateutil's exported submodules and public
members on exported classes, including inherited methods. dateutil.utils lacks
__all__, so count the public functions defined there. A pass records only the
exercise in the named program, never every overload or the whole class.
"""

from collections import Counter
from difflib import unified_diff
from importlib import import_module
from importlib.metadata import version
import inspect
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
VERSIONS = {'python-dateutil': '2.9.0', 'pendulum': '3.1.0'}
CALENDAR_FIELDS = 'week_of_year week_of_month day_of_week isocalendar is_long_year is_leap_year ctime timetuple is_same_day is_anniversary is_birthday'.split()
CASES = {
    'python_libraries_clocks': {
        'dateutil': ' '.join('tz.' + cls + '.' + method for cls in ('tzutc', 'tzoffset')
                             for method in ('dst', 'utcoffset', 'tzname', 'fromutc', 'is_ambiguous')),
        'pendulum': 'Date.fromordinal Date.fromisocalendar Date.fromisoformat DateTime.fromordinal '
                    'DateTime.fromisocalendar DateTime.fromisoformat DateTime DateTime.for_json Date.for_json Time time Time.min Time.max Time.resolution '
                    'Time.fromisoformat Time.hour Time.minute Time.second Time.microsecond Time.fold '
                    'Time.tzinfo Time.tzname Time.utcoffset Time.dst Time.isoformat Time.for_json '
                    'Time.strftime Time.format Time.add Time.subtract Time.add_timedelta '
                    'Time.subtract_timedelta Time.replace',
    },
    'python_libraries_calendar': {
        'pendulum': ' '.join(cls + '.' + name for cls in ('Date', 'DateTime') for name in CALENDAR_FIELDS)
                    + ' DateTime.to_time_string DateTime.to_datetime_string DateTime.naive DateTime.int_timestamp '
                    'DateTime.float_timestamp DateTime.timezone_name DateTime.offset DateTime.offset_hours '
                    'DateTime.get_offset DateTime.is_utc DateTime.tz DateTime.timezone DateTime.tzinfo '
                    'DateTime.utcoffset DateTime.utctimetuple DateTime.timetz',
    },
    'python_libraries_fields': {
        'dateutil': 'easter.EASTER_JULIAN easter.EASTER_ORTHODOX easter.EASTER_WESTERN '
                    'easter.easter relativedelta.relativedelta tz.UTC ' + ' '.join(
                        'relativedelta.' + day for day in 'MO TU WE TH FR SA SU'.split()),
        'pendulum': 'Date UTC datetime Date.year Date.month Date.day Date.weekday Date.isoweekday '
                    'Date.toordinal Date.strftime Date.replace Date.isoformat DateTime.year '
                    'DateTime.month DateTime.day DateTime.hour DateTime.minute DateTime.second '
                    'DateTime.microsecond DateTime.weekday DateTime.isoweekday DateTime.toordinal '
                    'DateTime.days_in_month DateTime.day_of_year DateTime.quarter DateTime.to_date_string '
                    'DateTime.format DateTime.strftime DateTime.subtract DateTime.replace DateTime.date '
                    'DateTime.time DateTime.tzname DateTime.timestamp DateTime.start_of DateTime.end_of '
                    'DateTime.isoformat',
    },
    'python_libraries_cases': {
        'dateutil': 'relativedelta.relativedelta relativedelta.MO parser.parse parser.isoparse '
                    'tz.tzutc tz.tzoffset easter.easter',
        'pendulum': 'date datetime naive parse from_timestamp Date.add Date.subtract '
                    'Date.format Date.to_date_string Date.days_in_month Date.day_of_year '
                    'Date.quarter Date.start_of Date.end_of Date.isoformat DateTime.add '
                    'DateTime.start_of DateTime.end_of DateTime.isoformat',
    },
}


def inventory():
    for package in ('dateutil', 'pendulum'):
        root = import_module(package)
        modules = [root]
        if package == 'dateutil':
            modules.extend(import_module(f'dateutil.{name}') for name in root.__all__)
        for module in modules:
            names = getattr(module, '__all__', None)
            if names is None:
                assert module.__name__ == 'dateutil.utils'
                names = [name for name, value in inspect.getmembers(module, inspect.isfunction)
                         if not name.startswith('_') and value.__module__ == module.__name__]
            for name in names:
                path = f'{module.__name__}.{name}'
                yield path
                obj = vars(module).get(name)
                if inspect.isclass(obj):
                    for member in dir(obj):
                        if not member.startswith('_'):
                            yield f'{path}.{member}'


def main():
    for package, pin in VERSIONS.items():
        if version(package).split('+')[0] != pin:
            raise SystemExit(f'Requires {package}=={pin}')
    members = {key: {'status': 'untested', 'cases': []} for key in sorted(set(inventory()))}
    cases = CASES.copy()
    for package in ('pendulum', 'dateutil'):
        for path in sorted(HERE.glob(f'python_libraries_{package}*.txt')):
            names = path.read_text().split()
            if not names or len(names) != len(set(names)) or any(
                not key.startswith(package + '.') or key not in members for key in names
            ):
                raise ValueError(f'Invalid comparison names in {path}')
            cases[path.stem] = {package: ' '.join(key.split('.', 1)[1] for key in names)}
    for case, groups in cases.items():
        source = HERE / (case + '.py')
        expected, actual = [subprocess.check_output([*cmd, source], cwd=ROOT, text=True, timeout=120)
                            for cmd in ([sys.executable], ['./ziran', 'run'])]
        if not expected.strip():
            raise ValueError(f"Empty reference output for {case}")
        if actual != expected:
            raise SystemExit(''.join(unified_diff(expected.splitlines(True), actual.splitlines(True),
                                                  'CPython', 'Ziran')))
        for package, names in groups.items():
            for name in names.split():
                record = members[f'{package}.{name}']
                record['cases'].append(case)
                record['status'] = 'pass'
        print(case, len(actual.splitlines()), 'matching lines')
    for package in ('dateutil', 'pendulum'):
        print(package, Counter(v['status'] for k, v in members.items() if k.startswith(package + '.')))
    report = {'versions': VERSIONS, 'members': members}
    HERE.joinpath('python_libraries.json').write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
