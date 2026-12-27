"""Resolve the host tools used by the Windows target before compiling a game."""
from pathlib import Path
import shutil


def windows_tools(env):
    tools = {}
    for key in ('ZIRAN_CLANG', 'ZIRAN_WINDOWS_CC', 'ZIRAN_WINDOWS_PKG_CONFIG'):
        tool = shutil.which(env[key], path=env.get('PATH')) if env.get(key) else None
        if not tool:
            raise ValueError(f'Set {key} to the executable used by the Windows build')
        tools[key] = Path(tool).absolute()
    return tools
