"""Describe where a benchmark ran, keeping a compatibility layer explicit."""

import platform
from pathlib import Path


def metadata(platform_id, *, os_name=None, arch=None, execution=None, device=None):
    if platform_id not in ('linux', 'windows', 'android', 'web'):
        raise ValueError(f'Unknown platform {platform_id}')
    execution = execution or ('browser' if platform_id == 'web' else 'native')
    if execution == 'browser' and platform_id == 'web':
        os_name = os_name or platform.system()
    elif execution == 'wine' and platform_id == 'windows':
        os_name = 'Windows'
    elif execution == 'native' and platform_id == 'android':
        if not device or not arch:
            raise ValueError('Android measurements require the device model and ABI')
        os_name = 'Android'
    elif execution == 'native' and platform_id == platform.system().lower():
        os_name = os_name or platform.system()
    else:
        raise ValueError(f'Cannot report {platform_id} {execution} on {platform.system()}')
    result = {'id': platform_id, 'os': os_name, 'arch': arch or platform.machine(),
              'execution': execution}
    if device:
        result['device'] = device
    return result


def host_cpu():
    if platform.system() == 'Linux':
        for line in Path('/proc/cpuinfo').read_text().splitlines():
            if line.startswith('model name'):
                return line.partition(':')[2].strip()
    return platform.processor() or platform.machine()
