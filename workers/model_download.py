#!/usr/bin/env python3
"""Explicit, resumable, pinned model download with checksum verification."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import urllib.parse
import urllib.request


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--repo', required=True)
    parser.add_argument('--revision', required=True)
    parser.add_argument('--file', required=True)
    parser.add_argument('--sha256', required=True)
    parser.add_argument('--size', required=True, type=int)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r'[\w.-]+/[\w.-]+', args.repo) or not re.fullmatch(r'[0-9a-fA-F]{40}', args.revision):
        parser.error('A repository and full commit hash are required')
    if not re.fullmatch(r'[0-9a-fA-F]{64}', args.sha256) or args.size <= 0:
        parser.error('Invalid checksum or size')
    if any(part in ('', '.', '..') for part in args.file.split('/')):
        parser.error('Invalid file path')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    partial = args.output.with_name(args.output.name + '.part')
    offset = partial.stat().st_size if partial.exists() else 0
    if shutil.disk_usage(args.output.parent).free < max(0, args.size - offset):
        raise RuntimeError('Not enough free disk space')
    url = f'https://huggingface.co/{args.repo}/resolve/{args.revision}/{urllib.parse.quote(args.file)}'
    request = urllib.request.Request(url, headers={'Range': f'bytes={offset}-'} if offset else {})
    if offset and offset == args.size:
        with partial.open('rb') as file:
            if hashlib.file_digest(file, 'sha256').hexdigest().lower() == args.sha256.lower():
                os.replace(partial, args.output)
                print('Verified model:', args.output, flush=True)
                return
        partial.rename(partial.with_suffix(partial.suffix + '.invalid'))
        offset = 0
        request = urllib.request.Request(url)
    with urllib.request.urlopen(request, timeout=60) as response:
        append = offset > 0 and response.status == 206
        if not append:
            offset = 0
        with partial.open('ab' if append else 'wb') as file:
            while chunk := response.read(1024 * 1024):
                file.write(chunk)
                offset += len(chunk)
                percent = min(99, int(offset * 100 / args.size))
                print(f'Downloaded {offset // 1048576} MiB ({percent}%)', flush=True)
    with partial.open('rb') as file:
        checksum = hashlib.file_digest(file, 'sha256').hexdigest()
    if checksum.lower() != args.sha256.lower():
        raise RuntimeError('SHA-256 mismatch. Partial file retained for inspection.')
    os.replace(partial, args.output)
    print('Verified model:', args.output, flush=True)


if __name__ == '__main__':
    main()
