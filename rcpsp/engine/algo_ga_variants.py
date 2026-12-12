"""Phase-2 GA variants (GA-Rk, GA-Adapt, GA-List-FBI), reimplemented in pure Python.

Source of record: engine/legacy/GAs_Rk.cpp, GA_Adapt.cpp, GA_List_FBI.cpp.

The search strategies follow the originals. Legacy hazards are fixed on purpose:
- fixed C arrays and their silent overflows -> Python structures sized to the instance;
- the RK decoder's non-updating maximum (GAs_Rk.cpp) -> true argmax over eligible keys;
- stale cross-individual state in shared member arrays -> per-individual records;
- GA-Adapt's deadline pruning is anchored at the worst survivor of the previous round
  (which is what GA_Adapt::decode actually does), and only fully decoded schedules
  are ever returned;
- GA-List-FBI's backward pass is a clean right-justification anchored at the forward
  makespan, and re-sorted orders keep topological validity via tie-break on the
  current order position.
"""

from rcpsp.engine.sgs import (
    serial_sgs_decode, parallel_sgs_decode, serial_sgs_keys,
    generate_random_priority, successors_of, topological_order,
)
from rcpsp.engine.ga_framework import two_point_ox, swap_mutation
from rcpsp import progress


# ── GA-Rk ─────────────────────────────────────────────────────────────────────

def ga_rk(project, params, rng):
    """GA-Rk: random-key GA.

    Genes are per-activity priority values in [0,1). Serial SGS repeatedly
    schedules the eligible activity with the highest key. Two-point crossover
    on the key vectors, per-gene reset mutation, mu+lambda elitist selection
    (best pop_size of 2*pop_size survive, parents drawn from the survivors).
    """
    n = project['n']
    pop_size = params.get('pop_size', 40)
    iterations = params.get('iteration_num', 25)
    mutation_pro = params.get('mutation_pro', 0.05)

    def crossover(a, b):
        if n < 4:
            return a[:], b[:]
        q1 = rng.randint(1, n - 2)
        q2 = rng.randint(q1, n - 1)
        return (a[:q1] + b[q1:q2] + a[q2:], b[:q1] + a[q1:q2] + b[q2:])

    population = [[rng.random() for _ in range(n)] for _ in range(pop_size)]

    def generation(pop):
        children = []
        for _ in range(max(1, pop_size // 2)):
            a, b = rng.sample(range(len(pop)), 2)
            children.extend(crossover(pop[a], pop[b]))
        for keys in children:
            for i in range(n):
                if rng.random() < mutation_pro:
                    keys[i] = rng.random()
        results = [(serial_sgs_keys(keys, project), keys) for keys in pop + children]
        results.sort(key=lambda x: x[0][0])
        best = results[0][0]
        return [keys for _, keys in results[:pop_size]], best

    best = None
    pop = population
    for gen in range(iterations + 1):
        progress.advance(gen, iterations + 1)
        pop, (makespan, starts) = generation(pop)
        if best is None or makespan < best[0]:
            best = (makespan, starts)
    return {'makespan': best[0], 'starts': best[1]}


# ── GA-Adapt ───────────────────────────────────────────────────────────────────

def _deadline_schedule(project, anchor_makespan):
    """Latest finish/start times anchored at `anchor_makespan` (GA_Adapt::decode
    re-anchors LFT at the worst survivor; caculate_LFT anchors at the critical path).

    Returns (lft, lst): latest finish time and latest start time per activity.
    """
    n = project['n']
    durations = project['durations']
    order = topological_order(project)
    succ = successors_of(project)
    lft = [anchor_makespan] * n
    for i in reversed(order):
        for s in succ[i]:
            bound = lft[s] - durations[s]
            if bound < lft[i]:
                lft[i] = bound
    lst = [lft[i] - durations[i] for i in range(n)]
    return lft, lst


def ga_adapt(project, params, rng):
    """GA-Adapt: adaptive GA with LFT/LST-biased sampling and a decoder gene.

    1. Critical-path earliest starts give the lower bound; LFT/LST are computed
       by a backward pass (caculate_LFT).
    2. Each individual is (activity order, decoder mode). Orders are built with
       regret-biased random sampling on LFT or LST (50/50); the mode bit picks
       serial vs parallel SGS decoding.
    3. OX crossover on orders (mode inherited from the matching parent),
       precedence-safe swap mutation plus mode flip.
    4. From the second round on, offspring whose activity starts exceed the
       latest start times — anchored at the previous round's worst survivor —
       are pruned (ranked last, never returned).
    5. Early exit when the critical-path lower bound is reached.
    """
    n = project['n']
    durations = project['durations']
    preds = project['predecessors']
    succ = successors_of(project)
    pop_size = params.get('pop_size', 40)
    iterations = params.get('iteration_num', 25)
    mutation_pro = params.get('mutation_pro', 0.05)

    # Earliest starts via forward pass; the virtual end's ES is the CP length.
    order = topological_order(project)
    es = [0] * n
    for i in order:
        for p in preds[i]:
            if es[p - 1] + durations[p - 1] > es[i]:
                es[i] = es[p - 1] + durations[p - 1]
    min_span = es[0]
    lft0, lst0 = _deadline_schedule(project, min_span)

    def biased_order(values):
        """Topological order via regret-biased sampling: more urgent activities
        (smaller value) get larger weights: w = max(values) - value + 1."""
        indeg = [len(p) for p in preds]
        eligible = [i for i in range(n) if indeg[i] == 0]
        seq = []
        for _ in range(n):
            hi = max(values[i] for i in eligible)
            weights = [hi - values[i] + 1 for i in eligible]
            pick = rng.randrange(sum(weights))
            acc = 0
            chosen = eligible[-1]
            for i, w in zip(eligible, weights):
                acc += w
                if pick < acc:
                    chosen = i
                    break
            seq.append(chosen)
            eligible.remove(chosen)
            for s in succ[chosen]:
                indeg[s] -= 1
                if indeg[s] == 0:
                    eligible.append(s)
        return seq

    def decode(ind):
        if ind[1]:  # mode bit: 1 = serial decode
            return serial_sgs_decode(ind[0], project)
        return parallel_sgs_decode(ind[0], project)

    # Individual = [order, serial_mode].
    population = []
    for _ in range(pop_size):
        if rng.random() < 0.5:
            seq = biased_order(lft0)
        else:
            seq = biased_order(lst0)
        population.append([seq, rng.getrandbits(1)])

    # Initial evaluation — no pruning (decode_first).
    records = []
    for ind in population:
        makespan, starts = decode(ind)
        records.append([makespan, makespan, starts, ind])
    records.sort(key=lambda x: x[0])
    best = (records[0][1], records[0][2])
    if best[0] <= min_span:
        return {'makespan': best[0], 'starts': best[1]}
    survivors = [rec[3] for rec in records[:pop_size]]

    for generation in range(iterations):
        progress.advance(generation + 1, iterations)
        # Deadlines anchored at the worst survivor of the previous round.
        worst = records[pop_size - 1][1]
        _, lst_d = _deadline_schedule(project, worst)
        children = []
        for _ in range(max(1, pop_size // 2)):
            a, b = rng.sample(range(pop_size), 2)
            o1, o2 = two_point_ox(survivors[a][0], survivors[b][0], n, rng)
            children.append([o1, survivors[a][1]])
            children.append([o2, survivors[b][1]])
        for child in children:
            swap_mutation(child[0], preds, mutation_pro, rng)
            if rng.random() < mutation_pro:
                child[1] = not child[1]
        new_records = []
        for ind in children:
            makespan, starts = decode(ind)
            if any(starts[i] > lst_d[i] for i in range(n)):
                # Pruned: ranked behind every real survivor, never returned.
                new_records.append([worst + 1, None, starts, ind])
            else:
                new_records.append([makespan, makespan, starts, ind])
        records = sorted(records[:pop_size] + new_records, key=lambda x: x[0])
        survivors = [rec[3] for rec in records[:pop_size]]
        if records[0][1] is not None and records[0][1] < best[0]:
            best = (records[0][1], records[0][2])
        if best[0] <= min_span:
            break
    return {'makespan': best[0], 'starts': best[1]}


# ── GA-List-FBI ────────────────────────────────────────────────────────────────

def ga_list_fbi(project, params, rng):
    """GA-List-FBI: activity-list GA with forward-backward improvement.

    1. Random topological orders, serial SGS decoding.
    2. FBI on every individual: right-justify the schedule (backward pass),
       re-sort activities by backward start times (ties keep the current order
       position, so the new order stays topological), re-decode forward, and
       adopt the improved schedule.
    3. OX crossover + precedence-safe swap mutation; mu+lambda selection.
    """
    n = project['n']
    r = project['r']
    durations = project['durations']
    preds = project['predecessors']
    succ = successors_of(project)
    capacities = project['capacities']
    pop_size = params.get('pop_size', 40)
    iterations = params.get('iteration_num', 25)
    mutation_pro = params.get('mutation_pro', 0.05)

    def backward_starts(order, makespan):
        """Right-justified starts for the given order, anchored at `makespan`.

        Activities are placed at their latest feasible start (bounded by
        successors and shifted left past resource conflicts). Returns None
        when the pass degenerates (pushed below time 0) — the caller then
        keeps the forward schedule.
        """
        horizon = makespan
        resource = [[capacities[k] for k in range(r)] for _ in range(horizon + 1)]
        bstarts = [0] * n
        for act in reversed(order):
            if succ[act]:
                bound = min(bstarts[s] for s in succ[act]) - durations[act]
            else:
                bound = horizon - durations[act]
            dur = durations[act]
            demands = project['demands'][act]
            ls = bound
            while True:
                conflict = -1
                for k in range(r):
                    if demands[k] == 0:
                        continue
                    for u in range(ls, ls + dur):
                        if resource[u][k] < demands[k]:
                            conflict = u
                            break
                    if conflict >= 0:
                        break
                if conflict < 0:
                    break
                ls = conflict - dur  # move the window so it ends at the conflict
                if ls < 0:
                    return None
            bstarts[act] = ls
            for k in range(r):
                if demands[k]:
                    for u in range(ls, ls + dur):
                        resource[u][k] -= demands[k]
        return bstarts

    def fbi(order, starts, makespan):
        bstarts = backward_starts(order, makespan)
        if bstarts is None:
            return order, starts, makespan
        # Re-sort by backward start; ties keep the current order position so
        # the result stays a valid topological order (the C++ tie-break pushed
        # the virtual start first, which the position tie-break reproduces).
        pos = {act: i for i, act in enumerate(order)}
        new_order = sorted(range(n), key=lambda i: (bstarts[i], pos[i]))
        mk, st = serial_sgs_decode(new_order, project)
        if mk < makespan:
            return new_order, st, mk
        return order, starts, makespan

    def assess(order):
        makespan, starts = serial_sgs_decode(order, project)
        order, starts, makespan = fbi(order, starts, makespan)
        return [makespan, order, starts]

    population = [generate_random_priority(project, rng) for _ in range(pop_size)]
    records = sorted((assess(o) for o in population), key=lambda x: x[0])
    best = (records[0][0], records[0][2])
    if best[0] <= project['lower_bound']:
        return {'makespan': best[0], 'starts': best[1]}
    survivors = [rec[1] for rec in records[:pop_size]]

    for generation in range(iterations):
        progress.advance(generation + 1, iterations)
        children = []
        for _ in range(max(1, pop_size // 2)):
            a, b = rng.sample(range(pop_size), 2)
            children.extend(two_point_ox(survivors[a], survivors[b], n, rng))
        for child in children:
            swap_mutation(child, preds, mutation_pro, rng)
        new_records = [assess(o) for o in children]
        records = sorted(records[:pop_size] + new_records, key=lambda x: x[0])
        survivors = [rec[1] for rec in records[:pop_size]]
        if records[0][0] < best[0]:
            best = (records[0][0], records[0][2])
        if best[0] <= project['lower_bound']:
            break
    return {'makespan': best[0], 'starts': best[1]}