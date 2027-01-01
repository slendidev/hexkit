#!/usr/bin/env python3
"""Validate release tags and derive Android's monotonic version code."""

import argparse
import os
import re
import subprocess
from pathlib import Path


def parse_tag(tag):
    match = re.fullmatch(r'v([0-9]{2})\.([1-9]|1[0-2])\.([1-9][0-9]?)', tag)
    if not match:
        raise ValueError('release tag must have the form vYY.M.I')
    year, month, iteration = map(int, match.groups())
    if not 1 <= month <= 12 or not 1 <= iteration <= 99:
        raise ValueError('month must be 1–12 and iteration must be 1–99')
    return tag[1:], year * 1200 + month * 100 + iteration


def check_sequence(tag, tags):
    prefix, iteration = tag.rsplit('.', 1)
    missing = [f'{prefix}.{number}' for number in range(1, int(iteration))
               if f'{prefix}.{number}' not in tags]
    if missing:
        raise ValueError(f'previous tags missing: {", ".join(missing)}')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('tag')
    parser.add_argument('--check-sequence', action='store_true')
    args = parser.parse_args()
    try:
        version, code = parse_tag(args.tag)
        if args.check_sequence:
            prefix, _ = args.tag.rsplit('.', 1)
            tags = subprocess.check_output(
                ['git', 'tag', '--list', f'{prefix}.*'], text=True
            ).splitlines()
            check_sequence(args.tag, tags)
    except ValueError as error:
        parser.error(str(error))
    print(f'version={version}\nversion_code={code}')
    if output := os.environ.get('GITHUB_OUTPUT'):
        with Path(output).open('a', encoding='utf-8') as file:
            file.write(f'version={version}\nversion_code={code}\n')


if __name__ == '__main__':
    main()
