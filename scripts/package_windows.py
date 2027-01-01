#!/usr/bin/env python3
"""Copy a Windows executable and its non-system DLLs into a directory."""

import argparse
import os
import re
import shutil
import subprocess
from pathlib import Path


def package(executable, dll_dir, destination):
    destination.mkdir(parents=True, exist_ok=False)
    sources = {path.name.lower(): path for path in dll_dir.glob('*.dll')}
    system = Path(os.environ['SYSTEMROOT']) / 'System32'
    pending = [executable]
    visited = set()
    while pending:
        source = pending.pop()
        name = source.name.lower()
        if name in visited:
            continue
        visited.add(name)
        shutil.copy2(source, destination / source.name)
        output = subprocess.check_output(['llvm-objdump', '-p', str(source)], text=True)
        for dependency in re.findall(r'^\s*DLL Name:\s*(\S+)', output, re.MULTILINE | re.IGNORECASE):
            dll = sources.get(dependency.lower())
            if dll:
                pending.append(dll)
            elif not (system / dependency).exists() and not dependency.lower().startswith(('api-ms-win-', 'ext-ms-win-')):
                raise RuntimeError(f'Missing dependency {dependency} required by {source}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('executable', type=Path)
    parser.add_argument('dll_dir', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    package(args.executable, args.dll_dir, args.destination)
