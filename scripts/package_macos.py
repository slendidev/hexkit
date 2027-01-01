#!/usr/bin/env python3
"""Create a portable macOS app from a Nix-built executable."""

import argparse
import plistlib
import shutil
import subprocess
import tempfile
from pathlib import Path


def run(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def dependencies(path):
    output = subprocess.check_output(['otool', '-L', str(path)], text=True)
    return [line.strip().split(' (compatibility version', 1)[0]
            for line in output.splitlines()[1:]]


def bundle(binary, destination, version):
    root = Path(__file__).resolve().parent.parent
    contents = destination / 'Contents'
    executable = contents / 'MacOS' / 'hexkit'
    frameworks = contents / 'Frameworks'
    resources = contents / 'Resources'
    for directory in (executable.parent, frameworks, resources):
        directory.mkdir(parents=True, exist_ok=True)
    shutil.copy2(binary, executable)
    executable.chmod(0o755)
    info = {
        'CFBundleName': 'HexKit', 'CFBundleDisplayName': 'HexKit',
        'CFBundleExecutable': 'hexkit', 'CFBundleIdentifier': 'org.hexkit.desktop',
        'CFBundlePackageType': 'APPL', 'CFBundleShortVersionString': version,
        'CFBundleVersion': version, 'CFBundleIconFile': 'hexkit.icns',
        'LSMinimumSystemVersion': '14.0', 'NSHighResolutionCapable': True,
    }
    # Xcode 26.5 can crash when compiling Icon Composer documents; CI uses
    # Xcode 26.4.1 and fails if the compiled icon is missing.
    with tempfile.TemporaryDirectory() as tmp:
        partial = Path(tmp) / 'info.plist'
        run(
            'xcrun', 'actool', str(root / 'assets/hexkit.icon'),
            '--compile', str(resources), '--app-icon', 'hexkit',
            '--output-format', 'human-readable-text',
            '--output-partial-info-plist', str(partial), '--include-all-app-icons',
            '--target-device', 'mac', '--minimum-deployment-target', '14.0',
            '--platform', 'macosx',
        )
        if not partial.is_file() or not (resources / 'Assets.car').is_file() or not (resources / 'hexkit.icns').is_file():
            raise RuntimeError('actool did not produce the Icon Composer assets')
        with partial.open('rb') as f:
            info.update(plistlib.load(f))
        if info.get('CFBundleIconName') != 'hexkit':
            raise RuntimeError('actool did not set the expected app icon')

    with (contents / 'Info.plist').open('wb') as f:
        plistlib.dump(info, f)

    pending = [executable]
    copied = {}
    while pending:
        current = pending.pop()
        linked = dependencies(current)
        if current != executable:
            linked = linked[1:]  # The first entry in a dylib is its own ID.
        for dependency in linked:
            if dependency.startswith(('/usr/lib/', '/System/Library/')):
                continue
            if dependency.startswith('@'):
                raise RuntimeError(f'Unsupported relative dependency in {current}: {dependency}')
            source = Path(dependency)
            if not source.is_file():
                raise RuntimeError(f'Missing dependency: {dependency}')
            name = source.name
            if name in copied and copied[name] != source.resolve():
                raise RuntimeError(f'Duplicate library name: {name}')
            target = frameworks / name
            if name not in copied:
                copied[name] = source.resolve()
                shutil.copy2(source, target)
                target.chmod(0o755)
                run('install_name_tool', '-id', f'@executable_path/../Frameworks/{name}', str(target))
                pending.append(target)
            run('install_name_tool', '-change', dependency,
                f'@executable_path/../Frameworks/{name}', str(current))
    for library in frameworks.iterdir():
        run('codesign', '--force', '--sign', '-', str(library))
    run('codesign', '--force', '--sign', '-', str(destination))
    run('codesign', '--verify', '--deep', '--strict', str(destination))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('version')
    args = parser.parse_args()
    if args.destination.exists():
        raise SystemExit(f'Destination already exists: {args.destination}')
    bundle(args.binary.resolve(), args.destination.resolve(), args.version)
