"""Compare full language catalog reconstruction with one measured suite."""
import sys
from pathlib import Path
from statistics import median
from time import process_time_ns

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'website/scripts'))
import site_reports as site


def compare(name):
    saved = site.saved_cards()
    full = site.saved_catalog()
    expected = {**saved, name: full[name]}
    assert name in saved and site.saved_catalog((name,)) == expected
    samples = [[], []]
    for run in range(7):
        for focused in (run % 2, 1 - run % 2):
            start = process_time_ns()
            cards = site.saved_catalog((name,)) if focused else site.saved_catalog()
            elapsed = process_time_ns() - start
            assert cards == (expected if focused else full)
            samples[focused].append(elapsed / 1e6)
            del cards
    before, after = map(median, samples)
    print(f'{name}: {before:.3f} ms -> {after:.3f} ms ({before / after:.2f}x)')


if __name__ == '__main__':
    for suite in ('go', 'typescript', 'javascript'):
        compare(suite)
