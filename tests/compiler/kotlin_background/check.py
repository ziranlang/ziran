"""Run Kotlin job, widget and Activity Recognition callbacks on a Linux ZX host."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def run(*args, **kwargs):
    return subprocess.run(args, cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                          check=True, timeout=60, **kwargs)


def check(sleep):
    with tempfile.TemporaryDirectory() as directory:
        image = Path(directory) / 'background.zx'
        host = Path(directory) / 'host'
        run('build/ziran-compile', 'source', HERE / 'Background.kt', '-o', image)
        run('cc', '-std=gnu11', '-Isrc', '-Imodules/host', HERE / 'host.c',
            'modules/host/services.c', 'modules/json/host.c', 'src/zx/context.c',
            'build/libzx.a', '-lm', '-ldl', '-lpthread', '-o', host)
        lines = run(host, image, stdout=subprocess.PIPE, text=True).stdout.splitlines()
        if sleep:
            sys.path.insert(0, str(ROOT / 'tools'))
            import android_resources
            main = sleep.resolve() / 'src/main'
            package = main / 'java/xyz/waozi/sleep'
            bindings, _ = android_resources.link(main / 'res', 'xyz.waozi.sleep', 36, Path(directory))
            run('build/ziran-compile', 'source', HERE / 'Sleep.kt', package / 'AutoSleep.kt',
                package / 'SleepWidget.kt', package / 'CloudBackup.kt', bindings, '-o', image)
            trace = run(host, image, 'auto', stdout=subprocess.PIPE, text=True).stdout
            assert '#automatic:100:320' in trace, trace
            assert 'requestSleepSegmentUpdates' in trace and 'cancelPending' not in trace, trace
            assert 'Set an alarm' in trace and 'Open Sleep' in trace, trace
            assert trace.count('setOnClickPendingIntent') == 2, trace
            assert 'Folder access lost' in trace and 'jobFinished' in trace, trace
            print('PASS production AutoSleep, SleepWidget and CloudBackupJob callbacks')
    messages = {}
    for line in lines:
        if ' ' in line:
            service, body = line.split(' ', 1)
            item = json.loads(body)
            messages.setdefault((service, item.get('op')), []).append(item)
    assert '220' in lines and lines.count('failed') == 1, lines
    assert messages['background-jobs', 'schedule'][0]['job'] == {
        'id': 42, 'component': {'packageName': 'probe', 'className': 'probe.Backup'},
        'periodic': '86400000', 'persisted': True}
    assert messages['background-jobs', 'cancel'][0]['id'] == 42
    assert messages['started-services', 'jobFinished'] == [
        {'op': 'jobFinished', 'component': 'probe.Backup', 'token': '7', 'reschedule': False}]
    update, = messages['app-widgets', 'updateAppWidget']
    assert update['ids'] == [12, 13]
    assert update['views'] == {'packageName': 'probe', 'layout': 80, 'actions': [
        {'op': 'setTextViewText', 'id': 81, 'text': 'Wake up'},
        {'op': 'setOnClickPendingIntent', 'id': 81, 'intent': '8'}]}
    assert messages['sleep-segments', 'requestSleepSegmentUpdates'][0]['request'] == 1
    assert [item['task'] for item in messages['sleep-segments', 'task']] == ['1', '1', '2']
    assert messages['broadcasts', 'cancelPending'][0]['operation'] == '8'
    assert any(item['preferences'].get('values') == {'since': {'type': 'long', 'value': '100'},
                                                      'error': None}
               for item in messages['private-storage', None])
    print('PASS Kotlin job lifecycle, widget update, segment events, task success and failure')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path, nargs='?')
    check(parser.parse_args().sleep)
