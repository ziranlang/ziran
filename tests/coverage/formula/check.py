"""Verify the rendered function table without running or changing format suites."""
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'website/scripts'))
import site_formula


def main():
    fragment = site_formula.inventory('ods')
    table = ET.fromstring(fragment)
    rows = {r[0].text: [cell.text for cell in r[1:]] for r in table.findall('.//tbody/tr')}
    assert len(rows) == 667
    assert sum(row[0] != '-' for row in rows.values()) == 392
    assert sum(row[1] == 'yes' for row in rows.values()) == 653
    assert rows['DDE'][1:3] == ['no', 'unsupported']
    assert rows['GETENV'][2] == 'restricted'
    assert rows['ATL_LAST'][2] == 'host-dependent'
    assert rows['FORMULA'] == ['6.13.12', 'no', 'implemented', 'inventory.txt']
    assert all(row[3] != 'No reference' for row in rows.values())
    assert site_formula.inventory('csv') == ''
    for name in ('ods', 'xlsx', 'gnumeric'):
        html = (ROOT / f'website/site/coverage/{name}.html').read_text()
        assert html.count('formula-inventory') == 1, name
        if name == 'ods':
            assert fragment.split('<details', 1)[1] in html
        else:
            assert '/coverage/ods#formula-inventory' in html
    print('667 function rows, status, case references and three report links passed')


if __name__ == '__main__':
    main()
