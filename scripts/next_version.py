#!/usr/bin/env python3
"""Print the next release tag for the current UTC month."""

import datetime
import subprocess

from version import check_sequence, parse_tag


def main():
    now = datetime.datetime.now(datetime.timezone.utc)
    prefix = f'{now:%y}.{now.month}'
    prefix = f'v{prefix}'
    tags = subprocess.check_output(['git', 'tag', '--list', f'{prefix}.*'], text=True).splitlines()
    iterations = []
    for tag in tags:
        try:
            parse_tag(tag)
        except ValueError:
            continue
        iterations.append(int(tag.rsplit('.', 1)[1]))
    number = max(iterations, default=0) + 1
    if number > 99:
        raise SystemExit('All 99 release numbers for this month are already used')
    tag = f'{prefix}.{number}'
    check_sequence(tag, tags)
    print(tag)


if __name__ == '__main__':
    main()
