"""Independently reopen both real editors' saved sheets outside timed trials."""
import os
import time
from pathlib import Path

import baseline_pilot as pilot
import documents
import document_check


def verify(env, path, seed):
    documents.check(env, path, seed)
    peer = 'B' if Path(env['HOME']).name == 'A' else 'A'
    document_check.check(env, path, seed, 'isolated-' + peer)


def edit_survivor(conn, active):
    app, = active.values()
    pilot.focus(conn, app['window'])
    app['value'] += 10
    pilot.keys(app['env'], 'ctrl+Home', *str(app['value']), 'Return', 'ctrl+s')
    time.sleep(.4)
    verify(app['env'], app['path'], app['value'])


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('document checks require assertions')
    os.umask(0o077)
    pilot.fixture, pilot.check = documents.fixture, verify
    for order in ('AB', 'BA'):
        for mode in ('eager', 'borrowed'):
            if mode == 'borrowed':
                os.environ['ZX_BENCH_BORROW_GUEST'] = '1'
            else:
                os.environ.pop('ZX_BENCH_BORROW_GUEST', None)
            run = dict(run=order+'-'+mode, pss={}, reject=[], startup={}, exit={})
            pilot.scenario(order, run, [], after_close=edit_survivor)
            assert not run['reject'] and run['exit'] == {'A': 0, 'B': 0}, run['reject']
            print(order, mode, 'persisted formulas and markers passed', flush=True)
