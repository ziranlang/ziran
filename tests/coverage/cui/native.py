"""Build only the engine and software renderer selected by the CUI provider."""
import json
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
module = here.parents[2] / 'modules/cui'
sources = json.loads((module / 'native.json').read_text())['sources']
with tempfile.TemporaryDirectory(prefix='cui-native-') as scratch:
    exe = Path(scratch) / 'behavior'
    subprocess.run(['cc', '-std=gnu99', '-O2', '-pthread', '-I', module,
                    here / 'behavior.c', here / 'editing.c', here / 'interaction.c',
                    here / 'layout.c', here / 'lifecycle.c', here / 'palette.c',
                    here / 'actions.c', here / 'widgets.c', here / 'overlays.c',
                    here / 'drawing.c', here / 'calendar.c', here / 'pickers.c',
                    module / 'engine.c', module / 'actions.c', module / 'dates.c',
                    module / 'pickers.c',
                    *(module / s for s in sources if s.startswith('upstream/')),
                    '-lm', '-o', exe], check=True)
    subprocess.run([exe], check=True)
