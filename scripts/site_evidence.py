"""Keep verified reports publishable after their sources move on.

A report records hashes of the sources it measured. Rendering normally refuses
a report whose sources changed. The website build sets ``keep_stale`` so one old
report does not block the rest: its page keeps the last verified numbers and
says which day they are from.
"""
import datetime
import json
import subprocess
from html import escape
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
keep_stale = False
stale = {}


def changed(report, message):
    """Call when ``report`` (a path under the root) measured older sources."""
    if not keep_stale:
        raise ValueError(message)
    stale.setdefault(report, message)


def verified_day(report):
    """The day the report was measured, or else the day it was committed."""
    data = json.loads((ROOT / report).read_bytes())
    for key in ('utc', 'generated_at', 'timestamp'):
        if isinstance(data.get(key), str):
            return datetime.date.fromisoformat(data[key][:10]).isoformat()
    day = subprocess.check_output(['git', 'log', '-1', '--format=%cs', '--', report],
                                  cwd=ROOT, text=True).strip()
    if not day:
        raise ValueError(f'No recorded date for {report}')
    return day


def note(page, day, reason='The code changed after this measurement.'):
    """Say on a kept page which day its numbers come from."""
    marker = '<p class="verified-date">'
    text = page.read_text()
    if marker in text:
        return
    head, found, tail = text.partition('</h1>')
    if not found:
        raise ValueError(f'No heading to date in {page}')
    line = (f'{marker}<strong>Last verified {escape(day)}.</strong> '
            f'{escape(reason)}</p>')
    page.write_text(head + found + line + tail)
