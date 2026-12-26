"""A versioned Formula inventory alongside the spreadsheet format measurements."""
from collections import Counter
from html import escape
from pathlib import Path
import re

SOURCE = Path(__file__).resolve().parents[1] / 'tests/coverage/formula'
SPEC = ('https://docs.oasis-open.org/office/OpenDocument/v1.3/os/part4-formula/'
        'OpenDocument-v1.3-os-part4-formula.html')


def inventory(name):
    if name in ('gnumeric', 'xlsx'):
        return '<p><a href="/coverage/ods#formula-inventory">Spreadsheet function inventory</a></p>'
    if name != 'ods':
        return ''
    revision, *registry = (SOURCE / 'registry.tsv').read_text().splitlines()
    if not re.fullmatch('[0-9a-f]{40}', revision):
        raise ValueError('Invalid Formula revision')
    source = 'https://git.waozi.xyz/ziran/formula/src/commit/' + revision
    entries = (SOURCE / 'inventory.tsv').read_text().splitlines()
    body = []
    counts = Counter()
    for line, result in zip(entries, registry, strict=True):
        function, section, workbook = line.split('\t')
        key, state, *cases = result.split('\t')
        if key != function:
            raise ValueError(f'Formula inventory mismatch at {function}')
        counts[state] += 1
        tests = escape(' '.join(cases)) or 'No reference'
        body.append(f'<tr><th scope="row">{escape(function)}</th><td>{escape(section)}</td>'
                    f'<td>{escape(workbook)}</td><td>{escape(state)}</td><td>{tests}</td></tr>')
    totals = ', '.join(f'{count} {escape(state)}' for state, count in sorted(counts.items()))
    return f'''<!-- prettier-ignore -->
<details id="formula-inventory">
<summary>Spreadsheet functions ({len(body)})</summary>
<p><a href="{SPEC}">OpenFormula 1.3</a> and the Workbook inventory at
<a href="{source}">Formula {revision[:7]}</a> include {totals}.</p>
<p>ATL_LAST needs a host feed. GETENV is isolated. DDE is disabled.
The <a href="{source}/tests/cases">case files</a> show where a function occurs.
Those references do not establish conformance or change the file format scores.</p>
<div class="table-wrap"><table class="inventory" aria-label="Spreadsheet functions">
<thead><tr><th scope="col">Function</th><th scope="col">OpenFormula section</th>
<th scope="col">Workbook</th><th scope="col">Registry state</th>
<th scope="col">Case files</th></tr></thead><tbody>
{chr(10).join(body)}
</tbody></table></div></details>'''
