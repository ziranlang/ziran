"""Stream the pinned independent TypeScript fixtures to the inventory runner."""
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'conformance'))
from corpus import SOURCES, sample

if __name__ == '__main__':
    profile = sample('typescript', 262, None, {})
    Path(sys.argv[1]).write_text(json.dumps({
        'archive': SOURCES['typescript']['archive'],
        'cases': profile['cases'],
        'excluded': sum(profile['excluded'].values()),
    }))
