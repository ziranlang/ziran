"""Emit a diagnostic patch selecting the original record lookup per process."""
import difflib
from pathlib import Path
import subprocess

repo = Path(__file__).resolve().parents[4] / 'src/compiler'
path = 'core/profile.c'
source = (repo / path).read_text()
base = subprocess.check_output(['git', 'show', 'ac5cd25:' + path], cwd=repo, text=True)
start = 'static ProfileRecord *record('
end = 'void compiler_profile_enter('
old = base[base.index(start):base.index(end)]
text = source.replace('static int enabled = -1;', 'static int enabled = -1, linear;')
text = text.replace('      started = now();', '''      linear = getenv("ZIRAN_PROFILE_LINEAR") != NULL;
      started = now();''')
text = text.replace(start, old.replace(start, 'static ProfileRecord *linear_record(') + start)
signature = start + 'const char *phase, const char *module) {'
text = text.replace(signature, signature + '''
  if (linear) {
    return linear_record(phase, module);
  }''')
assert text.count('return linear_record(') == 1
print(''.join(difflib.unified_diff(source.splitlines(True), text.splitlines(True), 'a/'+path, 'b/'+path)), end='')
