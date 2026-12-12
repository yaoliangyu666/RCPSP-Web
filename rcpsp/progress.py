"""Solver → runner progress reporting.

The solver runs in a separate process. When the runner passes
`RCPSP_PROGRESS_FILE`, algorithms write their latest iteration/time budget to
that file; the runner polls it and turns it into live progress for the UI.

All helpers are no-ops when the environment variable is absent, so unit tests,
direct calls and any other entry point behave exactly as before.
"""
from __future__ import annotations

import json
import os
import time

_PATH = os.environ.get('RCPSP_PROGRESS_FILE')
_INTERVAL = 0.35
_last = 0.0


def enabled() -> bool:
    return bool(_PATH)


def report(phase: str, current=None, total=None, unit: str = 'gen', force: bool = False) -> None:
    """Write the latest progress snapshot (throttled to ~3 writes/second)."""
    global _last
    if not _PATH:
        return
    now = time.monotonic()
    if not force and now - _last < _INTERVAL:
        return
    _last = now
    payload = {'phase': phase, 'current': current, 'total': total, 'unit': unit, 'ts': time.time()}
    temporary = f'{_PATH}.{os.getpid()}.tmp'
    try:
        with open(temporary, 'w', encoding='utf-8') as handle:
            json.dump(payload, handle)
        os.replace(temporary, _PATH)
    except OSError:
        pass


def phase(name: str, force: bool = True) -> None:
    """Report a phase without a known denominator (rendered as indeterminate)."""
    report(name, force=force)


def advance(current, total, phase: str = 'evolve') -> None:
    """Report iteration-based progress, e.g. generation 320 / 1000."""
    report(phase, current, total, unit='gen')