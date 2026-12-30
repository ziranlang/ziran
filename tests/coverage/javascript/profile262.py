"""Select pinned Test262 sources for cross-engine JavaScript checks."""

from collections import Counter
import hashlib
import re
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'conformance'))
from corpus import javascript
from test262 import SKIPPED, helpers, metadata, read


def classify(name, source):
    if name.endswith('_FIXTURE.js'):
        return 'Helper modules'
    if '/*---' not in source or re.search(r'[\ud800-\udfff]', source):
        return 'Missing metadata or non-UTF-8 source'
    data = metadata(source)
    flags = data['flags']
    # Require a direct collector request in an ordinary synchronous Script.
    # Keep multi-agent cases and aliases outside this host.
    if data['features'] == {'host-gc-required'}:
        if (flags <= {'noStrict', 'onlyStrict'} and not data['negative']
                and re.search(r'\$262\.gc\s*\(', source)
                and '$262' not in re.sub(r'\$262\.(?:gc|createRealm)\s*\(', '', source)
                and 'atomicsHelper.js' not in data['includes']):
            return {'includes': data['includes'], 'strict': 'noStrict' not in flags,
                    'async': False, 'collector': True}
        return 'Requires a specialized host'
    # Only HTML documents provide the exotic object required by Annex B.
    if 'IsHTMLDDA' in data['features']:
        if (flags <= {'async', 'onlyStrict'} and not data['negative']
                and not (data['features'] - {'IsHTMLDDA'}) & SKIPPED
                and '$262.IsHTMLDDA' in source and '$262' not in source.replace('$262.IsHTMLDDA', '')
                and 'atomicsHelper.js' not in data['includes']):
            return {'includes': data['includes'], 'strict': True, 'async': 'async' in flags,
                    'htmlDDA': True}
        return 'Requires a specialized host'
    # A Window cannot suspend its main agent. Use the original wait call
    # with a real shared buffer in a cross-origin isolated document.
    if (flags == {'CanBlockIsFalse'} and not data['negative'] and not data['includes']
            and {'Atomics', 'SharedArrayBuffer'} <= data['features']
            and not data['features'] & SKIPPED and '$262' not in source
            and re.search(r'\bAtomics\.wait\s*\(', source)):
        return {'includes': [], 'strict': True, 'async': False, 'canBlock': False}
    if flags & (SKIPPED - {'CanBlockIsTrue'}) or data['features'] & SKIPPED:
        return 'Requires a specialized host'
    module = 'module' in flags
    strict = not flags.intersection({'noStrict', 'raw'})
    if data['negative'] == {'phase': 'parse', 'type': 'SyntaxError'}:
        mode = dict(parse='module' if module else 'strict' if strict else 'script')
        # V8 defers some invalid assignment targets to evaluation and accepts
        # `new import(...).x`. Select the grammar before invoking either parser.
        if (data['features'] & {'dynamic-import', 'decorators', 'import-defer'} or
                name.startswith('test/language/expressions/assignmenttargettype/')):
            mode['parser'] = 'engine262'
            mode['decorators'] = 'decorators' in data['features']
        return mode
    # The pinned VM rejects import-defer in the entry. Use the specification
    # interpreter for that grammar and check the dependency's loading error.
    if module and data['negative'] == {'phase': 'resolution', 'type': 'SyntaxError'}:
        if 'import-defer' in data['features']:
            return {'module': True, 'resolution': True, 'deferredResolution': True}
        return {'module': True, 'resolution': True}
    if 'raw' in flags or source.startswith('#!'):
        # No prelude, function wrapper or directive may precede a hashbang.
        # The raw runner checks synchronous completion without a test harness.
        if ('raw' in flags and not data['negative'] and not data['includes']
                and 'async' not in flags):
            return {'raw': 'module' if module else 'script'}
        if (flags == {'raw'} and not data['includes'] and
                data['negative'] == {'phase': 'runtime', 'type': 'EvalError'}):
            return {'raw': 'eval-error'}
        return 'Raw Script goal'
    negative = data['negative']
    # Evaluation negatives run with the pinned sta.js and assert.js. The
    # graph must link and reject with the specified constructor at runtime.
    evaluation = (module and negative and negative['phase'] == 'runtime'
                  and negative['type'] in {'Test262Error', 'TypeError', 'RangeError', 'ReferenceError'}
                  and flags == {'module'} and not data['includes']
                  and not data['features'] - {'dynamic-import', 'top-level-await'})
    if negative and ((module and not evaluation) or negative['phase'] != 'runtime' or 'async' in flags):
        return 'Module resolution or evaluation errors'
    # A dedicated worker must start, receive shared memory and leave. Keep
    # timer-only cases on the simpler host and reject unrelated host hooks.
    if (flags <= {'async'} and not negative and 'Atomics' in data['features']
            and data['includes'] in (['atomicsHelper.js'], ['atomicsHelper.js', 'asyncHelpers.js'])
            and re.search(r'\$262\.agent\.start\s*\(', source)
            and re.search(r'\$262\.agent\.leaving\s*\(', source)
            and '$262' not in source.replace('$262.agent.', '')):
        return {'includes': data['includes'], 'strict': True, 'async': 'async' in flags,
                'workerAgent': True}
    # The pinned Atomics helper installs setTimeout from the host. Admit
    # only direct clock and timer calls, never worker or reporting operations.
    timer_agent = ('async' in flags and not module and not negative
                   and data['includes'] == ['atomicsHelper.js']
                   and '$262.agent.' in source
                   and '$262' not in re.sub(
                       r'\$262\.agent\.(?:monotonicNow|setTimeout)\s*\(', '', source))
    if (data['features'] == {'source-phase-imports', 'source-phase-imports-module-source'}
            and not negative and '$262.AbstractModuleSource' in source
            and '$262' not in source.replace('$262.AbstractModuleSource', '')
            and ((flags == {'module'} and not data['includes'])
                 or (flags == {'async'} and data['includes'] == ['asyncHelpers.js']))):
        return {'module': module, 'strict': True, 'async': 'async' in flags,
                'includes': data['includes'], 'moduleSourceIntrinsic': True,
                'moduleSourceGraph': True}
    # WebAssembly.Module exposes this realm's intrinsic through its parent.
    # Importing a module source requires a distinct loader and module format.
    if (data['features'] == {'source-phase-imports'} and flags == {'module'}
            and not negative and '$262.AbstractModuleSource' in source
            and '$262' not in source.replace('$262.AbstractModuleSource', '')
            and not re.search(r'\b(?:import|export)\b', source.split('---*/', 1)[1])):
        return {'module': True, 'strict': True, 'async': False,
                'includes': data['includes'], 'moduleSourceIntrinsic': True}
    if (not timer_agent and (re.search(r'\$262\.(?:agent|AbstractModuleSource)\b', source)
                            or 'atomicsHelper.js' in data['includes'])):
        return 'Requires a specialized host'
    # Preserve the original, independently checked strict SameValue profile.
    if len(source.encode()) <= 16384 and javascript(name, source) is None:
        return {}
    mode = {'includes': data['includes'], 'strict': strict, 'async': 'async' in flags}
    if 'immutable-arraybuffer' in data['features']:
        mode['immutable'] = True
    if timer_agent:
        mode['timerAgent'] = True
    if 'CanBlockIsTrue' in flags:
        mode['canBlock'] = True
    if negative:
        mode['throws'] = negative['type']
    # The VM may reject an unsupported dependency at parse time. That can
    # accidentally satisfy tests expecting a later linking or evaluation error.
    deferred = 'import-defer' in data['features']
    if module or deferred or re.search(r'\bimport\s*\(', source):
        mode['module'] = module
        if data['features'] & {'json-modules', 'import-text', 'import-bytes'}:
            mode['resource'] = True
            mode['immutable'] = 'immutable-arraybuffer' in data['features']
        elif not negative and (deferred or 'ShadowRealm' in data['features']):
            mode['specGraph'] = True
    return mode


def sample(seed, limit, only=None):
    resources = {}
    files, harness_files = read(original=True, resources=resources)
    excluded, cases = Counter(), []
    eligible = 0
    for name, source in files.items():
        mode = classify(name, source)
        if isinstance(mode, str):
            excluded[mode] += 1
        else:
            eligible += 1
            if only is None or name in only:
                cases.append(dict(id=name, source=source, **mode))
    cases.sort(key=lambda item: hashlib.sha256(f"{seed}:{item['id']}".encode()).digest())
    # Keep the complete inventory check above. Resolve graphs and transport
    # harness files only for selected cases, with all fixtures still available.
    if only is None:
        cases = cases[:limit]
    for item in cases:
        if 'module' in item:
            item['dependencies'] = helpers(item['id'], item['source'], files, resources)
    names = {'sta.js', 'assert.js'} | {n for item in cases for n in item.get('includes', [])}
    harness = {'harness/' + n: harness_files[n] for n in sorted(names)}
    return dict(excluded=excluded, eligible=eligible, cases=cases, harness=harness), files.keys()
