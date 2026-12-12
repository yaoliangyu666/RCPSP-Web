"""RCPSP algorithm implementations — pure Python, no Qt/C++ dependency.

Each algorithm is a function: (project, params, rng) -> {'makespan': int, 'starts': [int]}

Phase 1: Serial, Parallel, GA-List
Phase 2: GA-Rk, GA-Adapt, GA-List-FBI
Phase 3: DBGA, HGA, AIA, GANS, ASCE, GA-FBI, COAs, Population, OR-Tools
"""

from rcpsp.engine.sgs import serial_sgs_decode, generate_random_priority
from rcpsp.engine.ga_framework import (
    two_point_ox, swap_mutation, rank_population, elitist_selection
)
from rcpsp.engine.algo_ga_variants import ga_rk, ga_adapt, ga_list_fbi
from rcpsp import progress
import threading
import time

try:
    from ortools.sat.python import cp_model  # noqa: F401
    _ORTOOLS_AVAILABLE = True
except ImportError:
    _ORTOOLS_AVAILABLE = False


def demo_ga(project, params, rng):
    """演示 GA：保留原独立演示实现，用于对照。种子从 rng 派生，保证可复现。"""
    from rcpsp.demo_solver import solve as _demo_solve
    return _demo_solve(project, params, rng.randrange(2 ** 31))


# ── Serial SGS (single random pass) ──────────────────────────────────────────

def serial(project, params, rng):
    """Serial SGS: generate one random topological order, decode it once."""
    order = generate_random_priority(project, rng)
    makespan, starts = serial_sgs_decode(order, project)
    return {'makespan': makespan, 'starts': starts}


# ── Parallel SGS (single random pass) ────────────────────────────────────────

def parallel(project, params, rng):
    """Parallel SGS with random tie-breaking (original behaviour).

    At each time stage, builds the decision set D of eligible activities
    and selects one at random.
    """
    n = project['n']
    r = project['r']
    capacities = project['capacities']
    durations = project['durations']

    total_duration = sum(durations)
    resource = [[capacities[k] for k in range(r)] for _ in range(total_duration + 1)]
    starts = [0] * n

    # Build successor graph
    successors = [[] for _ in range(n)]
    remaining_preds = [len(project['predecessors'][i]) for i in range(n)]
    for i in range(n):
        for p in project['predecessors'][i]:
            successors[p - 1].append(i)

    completed = []
    active = []
    time = 0
    scheduled = 0

    while scheduled < n:
        # Find earliest finish among active
        if not active:
            t_next = 0
        else:
            t_next = min(starts[a] + durations[a] for a in active)

        # Move finished activities
        finished = [a for a in active if starts[a] + durations[a] <= t_next]
        for a in finished:
            active.remove(a)
            completed.append(a)
            # Release resources
            demands_a = project['demands'][a]
            for k in range(r):
                if demands_a[k]:
                    for u in range(starts[a], starts[a] + durations[a]):
                        resource[u][k] += demands_a[k]
            # Update successors
            for succ in successors[a]:
                remaining_preds[succ] -= 1

        time = t_next

        # Build decision set D
        D = []
        for i in range(n):
            if i in completed or i in active:
                continue
            if remaining_preds[i] == 0:
                ok = True
                demands_i = project['demands'][i]
                for k in range(r):
                    if demands_i[k] > resource[time][k]:
                        ok = False
                        break
                if ok:
                    D.append(i)

        # Random selection from D (original behaviour)
        while D:
            chosen = D[rng.randint(0, len(D) - 1)]
            starts[chosen] = time
            active.append(chosen)
            scheduled += 1

            demands_c = project['demands'][chosen]
            dur_c = durations[chosen]
            for k in range(r):
                if demands_c[k]:
                    for u in range(time, time + dur_c):
                        resource[u][k] -= demands_c[k]

            D.remove(chosen)
            # Remove activities that no longer have enough resources
            D = [a for a in D if all(
                project['demands'][a][k] <= resource[time][k]
                for k in range(r)
            )]

    makespan = max(starts[i] + durations[i] for i in range(n))
    return {'makespan': makespan, 'starts': starts}


# ── GA-List ──────────────────────────────────────────────────────────────────

def ga_list(project, params, rng):
    """GA with activity-list encoding, two-point OX, and serial SGS decoding."""
    n = project['n']
    pop_size = params.get('pop_size', 40)
    iterations = params.get('iteration_num', 25)
    mutation_prob = params.get('mutation_pro', 0.05)
    predecessors = project['predecessors']

    def decode(chromosome):
        return serial_sgs_decode(chromosome, project)

    # Initialize population (random topological orders)
    population = [generate_random_priority(project, rng) for _ in range(pop_size)]

    # First evolution: expand to 2*pop_size, decode, rank
    def evolve_and_select(pop, is_first):
        # Crossover: produce pop_size more children
        children = []
        for _ in range(pop_size // 2):
            while True:
                a_idx = rng.randint(0, pop_size - 1)
                b_idx = rng.randint(0, pop_size - 1)
                if a_idx != b_idx:
                    break
            c1, c2 = two_point_ox(pop[a_idx], pop[b_idx], n, rng)
            children.append(c1)
            children.append(c2)

        # Mutation on children
        for child in children:
            swap_mutation(child, predecessors, mutation_prob, rng)

        # Combine and decode
        combined = pop + children
        ranked_indices, makespans, decodes = rank_population(combined, decode)

        # Select best pop_size
        best_indices = ranked_indices[:pop_size]
        new_pop = [combined[i] for i in best_indices]
        best_idx = ranked_indices[0]
        best_makespan = makespans[best_idx]
        best_starts = decodes[best_idx]

        return new_pop, best_makespan, best_starts

    pop = population
    best_makespan = float('inf')
    best_starts = None
    curve = []

    # First evolution
    pop, best_makespan, best_starts = evolve_and_select(pop, True)
    curve.append(best_makespan)

    # Remaining iterations
    for generation in range(iterations):
        progress.advance(generation + 1, iterations)
        pop, makespan, starts = evolve_and_select(pop, False)
        if makespan < best_makespan:
            best_makespan = makespan
            best_starts = starts
        curve.append(best_makespan)

    # `iterations` = 每代最优工期，供测试中心画收敛曲线。
    return {'makespan': best_makespan, 'starts': best_starts, 'iterations': curve}


# ── OR-Tools ─────────────────────────────────────────────────────────────────

def ortools_solve(project, params, rng):
    """Solve using OR-Tools CP-SAT — mirrors legacy Or_tools.cpp:

    one mandatory interval per activity (end = start + duration), precedence
    constraints, one cumulative constraint per resource carrying each
    activity's demand, and the objective minimises the virtual end node's
    finish time (equal to the project makespan).
    """
    try:
        from ortools.sat.python import cp_model
    except ImportError:
        raise RuntimeError(
            'OR-Tools 未安装。请运行: pip install ortools'
        )

    n = project['n']
    r_types = project['r']
    durations = project['durations']
    capacities = project['capacities']
    demands = project['demands']
    predecessors = project['predecessors']
    time_limit = params.get('time', 5.0)
    # Note: seed from rng is not used by OR-Tools; parallel search is not
    # fully reproducible (same caveat as the original).

    horizon = sum(durations)  # a serial schedule always fits inside this bound

    model = cp_model.CpModel()

    # Variables: one start per activity; the virtual start is pinned to 0
    # (required by the result contract; the original left it floating).
    starts_vars = [model.NewIntVar(0, horizon, f'start_{i}') for i in range(n)]
    model.Add(starts_vars[n - 1] == 0)
    intervals = [
        model.NewIntervalVar(starts_vars[i], durations[i], starts_vars[i] + durations[i], f'act_{i}')
        for i in range(n)
    ]

    # Precedence: start_i >= end of every predecessor.
    for i in range(n):
        for p in predecessors[i]:
            model.Add(starts_vars[i] >= starts_vars[p - 1] + durations[p - 1])

    # Resource constraints: one cumulative per resource.
    for k in range(r_types):
        model.AddCumulative(intervals, [demands[i][k] for i in range(n)], capacities[k])

    # Objective: minimise the virtual end node's finish time (= makespan).
    model.Minimize(starts_vars[0] + durations[0])

    solver = cp_model.CpSolver()
    solver.parameters.max_time_in_seconds = time_limit
    solver.parameters.num_search_workers = 8
    solver.parameters.log_search_progress = False

    stop = threading.Event()

    def _tick():
        began = time.monotonic()
        while not stop.wait(0.4):
            elapsed = round(time.monotonic() - began, 1)
            progress.report('search', elapsed, round(float(time_limit), 1), unit='sec', force=True)

    ticker = threading.Thread(target=_tick, daemon=True)
    ticker.start()
    try:
        status = solver.Solve(model)
    finally:
        stop.set()
        ticker.join(timeout=1)

    if status in (cp_model.OPTIMAL, cp_model.FEASIBLE):
        starts = [solver.Value(starts_vars[i]) for i in range(n)]
        return {
            'makespan': max(starts[i] + durations[i] for i in range(n)),
            'starts': starts,
            # 求解质量证据：OPTIMAL 表示已证明最优，否则给出 CP-SAT 的当前下界。
            'status': 'optimal' if status == cp_model.OPTIMAL else 'feasible',
            'solver_bound': int(round(solver.BestObjectiveBound())),
        }
    else:
        raise RuntimeError('OR-Tools 未找到可行解')


# ── Registry ─────────────────────────────────────────────────────────────────

ALGORITHMS = {
    'serial': serial,
    'parallel': parallel,
    'ga_list': ga_list,
    'ga_rk': ga_rk,
    'ga_adapt': ga_adapt,
    'ga_list_fbi': ga_list_fbi,
    'demo_ga': demo_ga,
}

# OR-Tools needs the Python package; register only when it is importable so the
# web UI shows it as available exactly when it can actually run.
if _ORTOOLS_AVAILABLE:
    ALGORITHMS['ortools'] = ortools_solve

# Phase 3 (translated by dedicated modules, registered when present and importable):
import sys as _sys


def _register(module_name, names):
    try:
        module = __import__(f'rcpsp.engine.{module_name}', fromlist=list(names))
        for name in names:
            ALGORITHMS[name] = getattr(module, name)
    except Exception as exc:  # module missing or still being written
        print(f'[engine] {module_name} not loaded: {exc}', file=_sys.stderr)


_register('algo_dbga_hga', ('dbga', 'hga'))
_register('algo_aia_gans_asce', ('aia', 'gans', 'asce'))
_register('algo_ga_fbi_coas', ('ga_fbi', 'coas'))
_register('algo_ours', ('ours',))