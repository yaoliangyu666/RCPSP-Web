"""Unified Python solver entry point — replaces both demo_solver.py and rcpsp_engine.exe.

Reads JSON from stdin, dispatches to the requested algorithm, writes JSON to stdout.

Request format (same as bridge.cpp):
{
    "project": { "n": int, "r": int, "capacities": [...], "durations": [...],
                 "predecessors": [[...]], "demands": [[...]] },
    "parameters": { ... },
    "seed": int,
    "algorithm": str,     # e.g. "serial", "ga_list"
    "index": int          # algorithm index (0-14)
}
"""

import json
import random
import sys

from rcpsp import progress
from rcpsp.engine.algorithms import ALGORITHMS


def solve(request):
    project = request['project']
    parameters = request.get('parameters', {})
    seed = request.get('seed', 42)
    algo_id = request.get('algorithm', '')

    rng = random.Random(seed)
    solver_fn = ALGORITHMS.get(algo_id)
    if solver_fn is None:
        raise ValueError(f'未知算法: {algo_id}')
    progress.phase('prepare')
    return solver_fn(project, parameters, rng)


if __name__ == '__main__':
    try:
        request = json.load(sys.stdin)
        result = solve(request)
        print(json.dumps(result))
    except Exception as e:
        print(json.dumps({'error': str(e)}))
        sys.exit(1)