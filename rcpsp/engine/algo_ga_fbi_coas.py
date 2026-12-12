"""Pure-Python ports of the legacy C++ solvers GA_FBI (GA_FBI.cpp) and COAs (COAs.cpp).

GA_FBI: genetic algorithm whose chromosome has two segments — per-activity
priority genes and per-position delay genes.  Priorities are blended with the
unconstrained latest-start slack (llp/lcp), the delay genes open a time window
that gates which precedence-eligible activities may enter the scheduling set,
and selection ranks individuals by the "corrected makespan" (makespan plus the
normalized finish times of the makespan-defining activity's predecessors and
grand-predecessors).

COAs: co-evolution of two cooperating sub-algorithms — a GA branch on activity
lists (two-point order crossover group + uniform crossover group, credit-based
group probability) and a differential-evolution branch on a continuous position
encoding (normal-distribution Cr gate, Cauchy Fr step) — plus a
forward/backward-improvement (FBI) local search that rebuilds the activity list
from a backward (latest-first) schedule.

Contract: each solver is (project, params, rng) -> {'makespan': int, 'starts':
list[int]}.  Every returned schedule comes out of a precedence-feasible serial
SGS decode, so the output is always feasible; all randomness is drawn from the
provided rng so equal seeds reproduce equal results.
"""

import math
from heapq import heapify, heappop, heappush

from rcpsp.engine.sgs import serial_sgs_decode, successors_of, topological_order
from rcpsp.engine.ga_framework import two_point_ox
from rcpsp import progress


# ── GA_FBI ───────────────────────────────────────────────────────────────────

def ga_fbi(project, params, rng):
    """GA_FBI — priority/delay two-segment chromosome GA (GA_FBI.cpp).

    Search strategy: the chromosome stores a priority gene and a positional
    delay gene; decoding blends the priority with the CPM latest-start slack,
    lets the delay gene widen the time window that admits precedence-eligible
    activities into the scheduling set, and places each chosen activity at its
    earliest resource-feasible start.  Selection uses the corrected makespan,
    the middle 65% of the population receives elite genes gene-by-gene, and
    the worst 20% is re-randomised each generation.
    """
    n = project['n']
    r = project['r']
    durations = project['durations']
    preds = project['predecessors']
    demands = project['demands']
    capacities = project['capacities']
    succ = successors_of(project)
    preds0 = [[p - 1 for p in row] for row in preds]
    # per-activity list of (resource index, demand) with non-zero demand
    act_res = [[(k, d) for k, d in enumerate(dem) if d] for dem in demands]

    iteration_num = params.get('iteration_num', 25)
    # C++ hard-codes the population at 5*(Activity::num-2) individuals
    # (GA_FBI.cpp initpopulation / all loop bounds) — kept as-is.
    pop = 5 * (n - 2)
    elite_cnt = (n - 2) * 3 // 4    # top 15% of the population
    worst_start = (n - 2) * 4       # bottom 20% of the population
    maxdur = max(durations)         # C++ member `maxduration`; computed locally

    # decode_pr: unconstrained CPM earliest starts -> lcp / llp (= lcp - ES).
    es = [0] * n
    for i in topological_order(project):
        e = 0
        for p in preds[i]:
            v = es[p - 1] + durations[p - 1]
            if v > e:
                e = v
        es[i] = e
    lcp = max(es[i] + durations[i] for i in range(n))
    base = [(lcp - es[i]) / lcp for i in range(n)]

    T = sum(durations)  # any serial-SGS placement finishes within Σdurations
    indeg0 = [len(p) for p in preds]

    rnd = rng.random

    # initpopulation: priority genes and delay genes, each U{0.01..0.99}
    # (the C++ value set (rand()%99+1)/100, drawn with one rng call per gene).
    chrom = [([(int(rnd() * 99) + 1) / 100.0 for _ in range(n)],
              [(int(rnd() * 99) + 1) / 100.0 for _ in range(n)])
             for _ in range(pop)]

    fitness = [0.0] * pop
    best_mk = None
    best_st = None

    def decode(ind):
        """first/schedule_generation for one chromosome.

        Event-driven decode: at time t an activity may join the eligible set
        when all predecessors are scheduled and its earliest start is within
        t + delay[g] (g = number of activities scheduled so far); the highest
        priority member (ties: latest admitted, as in the C++ Eg scan) is then
        placed at its earliest resource-feasible start.
        """
        nonlocal best_mk, best_st
        pg, dg = chrom[ind]
        # decode_delay: priority = llp/lcp * (1+gene)/2, delay = gene*1.5*maxdur
        pri = [b * (1.0 + c) * 0.5 for b, c in zip(base, pg)]
        delays = [int(c * 1.5 * maxdur) for c in dg]
        res = [[cap] * T for cap in capacities]
        starts = [0] * n
        ends = [0] * n
        indeg = indeg0[:]
        es_a = [0] * n
        ready = [(0, i) for i in range(n) if not indeg[i]]
        heapify(ready)
        # eligible heap keyed (-priority, -admission order): the C++ picks the
        # last maximum of Eg (admission order), which is exactly this key.
        eg = []
        seq = 0
        end_heap = []
        t = 0
        scheduled = 0
        hpop, hpush = heappop, heappush
        mn = min
        while scheduled < n:
            # admit ready activities whose ES fits the current delay window;
            # C++ scans activities in index order and appends in that order.
            window = t + delays[scheduled]
            newly = []
            while ready and ready[0][0] <= window:
                newly.append(hpop(ready)[1])
            if newly:
                newly.sort()
                for a in newly:
                    hpush(eg, (-pri[a], -seq, a))
                    seq += 1
            if not eg:
                while end_heap and end_heap[0] <= t:
                    hpop(end_heap)
                if end_heap:
                    t = end_heap[0]   # advance to the next finishing activity
                    continue
                # Unreachable for a valid DAG; C++ jumps t to 10000 and reads
                # resourcep out of bounds instead — here we simply admit all.
                while ready:
                    a = hpop(ready)[1]
                    hpush(eg, (-pri[a], -seq, a))
                    seq += 1
                if not eg:
                    break
            while eg:
                best = hpop(eg)[2]
                start = es_a[best]
                d_a = durations[best]
                if d_a:
                    # earliest start >= ES where every resource fits.  Like the
                    # C++ (goto Flag1) the resource scan restarts from the first
                    # resource after each conflict; jumping past the whole
                    # blocking run instead of one unit is an exact shortcut
                    # (every skipped start still covers a violation).
                    while True:
                        for k, d in act_res[best]:
                            rk = res[k]
                            if d_a <= 12:
                                # short durations: one fused scan finds the
                                # first violation directly
                                u = start
                                e = start + d_a
                                while u < e and rk[u] >= d:
                                    u += 1
                                if u >= e:
                                    continue
                            elif mn(rk[start:start + d_a]) >= d:
                                continue
                            else:
                                u = start
                                while rk[u] >= d:
                                    u += 1
                            start = u + 1
                            while start < T and rk[start] < d:
                                start += 1
                            break
                        else:
                            break
                end = start + d_a
                starts[best] = start
                ends[best] = end
                hpush(end_heap, end)
                for k, d in act_res[best]:
                    rk = res[k]
                    for u in range(start, end):
                        rk[u] -= d
                scheduled += 1
                for s2 in succ[best]:
                    indeg[s2] -= 1
                    if not indeg[s2]:
                        e2 = 0
                        for p in preds0[s2]:
                            v = ends[p]
                            if v > e2:
                                e2 = v
                        es_a[s2] = e2
                        hpush(ready, (e2, s2))
                if scheduled < n:
                    # C++ re-scans after every placement; at g == n it reads
                    # chromosome[..][122+n] out of row bounds (harmless garbage
                    # there) — that final scan is skipped here.
                    window = t + delays[scheduled]
                    newly = []
                    while ready and ready[0][0] <= window:
                        newly.append(hpop(ready)[1])
                    if newly:
                        newly.sort()
                        for a in newly:
                            hpush(eg, (-pri[a], -seq, a))
                            seq += 1
        # corrected makespan: makespan + end/MS of the sink's preds and
        # grand-preds (flag3 is the first strict argmax of the end times).
        flag3 = 0
        max_end = -1
        for i in range(n):
            if ends[i] > max_end:
                max_end = ends[i]
                flag3 = i
        mk = max_end
        fit = float(mk)
        if mk > 0:
            for p in preds0[flag3]:
                fit += ends[p] / mk
                for gp in preds0[p]:
                    fit += ends[gp] / mk
        fitness[ind] = fit
        # C++ only inspects decode[rank[0]] after each evolution; tracking the
        # best decode seen is strictly better and always defined.
        if best_mk is None or mk < best_mk:
            best_mk = mk
            best_st = starts

    def evolution():
        nonlocal rank
        # C++ resets rank to identity then bubble-sorts by corrected makespan;
        # a stable sort over identity reproduces the tie behaviour.
        rank = sorted(range(pop), key=lambda i: fitness[i])
        # gene-level crossover: the middle 65% copies genes from random elites
        for pos in range(elite_cnt, worst_start):
            ind = rank[pos]
            pg, dg = chrom[ind]
            for j in range(n):
                # C++ tests (rand()%100)/1000 > 0.3, which is never true, so
                # its crossover never fires; restored to the evident intent
                # (uniform draw, copy an elite gene with p = 0.7).
                if rnd() > 0.3:
                    pg[j] = chrom[rank[int(rnd() * elite_cnt)]][0][j]
            for j in range(n):
                if rnd() > 0.3:
                    dg[j] = chrom[rank[int(rnd() * elite_cnt)]][1][j]
        # the worst 20% is fully re-randomised
        for pos in range(worst_start, pop):
            ind = rank[pos]
            pg, dg = chrom[ind]
            for j in range(n):
                pg[j] = (int(rnd() * 99) + 1) / 100.0
                dg[j] = (int(rnd() * 99) + 1) / 100.0

    rank = list(range(pop))
    for ind in range(pop):          # first_schedule_generation: decode everyone
        decode(ind)
    evolution()                     # first evolution
    for generation in range(iteration_num):  # iteration loop
        progress.advance(generation + 1, iteration_num)
        # schedule_generation: re-decode the worse 85% (rank positions >= elite)
        for pos in range(elite_cnt, pop):
            decode(rank[pos])
        evolution()
    return {'makespan': best_mk, 'starts': best_st}


# ── COAs ─────────────────────────────────────────────────────────────────────

def coas(project, params, rng):
    """COAs — co-evolutionary GA + differential evolution with FBI (COAs.cpp).

    Search strategy: two sub-algorithms co-evolve on a shared (mu+lambda)
    population.  algorithm1 is a GA over activity lists — parents are split
    into a two-point order crossover group and a uniform crossover group, and
    the split probability is adapted by the credit each group earns.  algorithm2
    is a differential evolution over a continuous position encoding, mutating
    x -> x + Fr*(a+b-x-c) with a Cauchy Fr under a normal Cr gate.  Every child
    is repaired to a topological list, decoded with serial SGS, and improved by
    an FBI local search that schedules backwards from the forward makespan and
    re-orders the activity list from the backward start times when the
    backward span compresses.
    """
    n = project['n']
    r = project['r']
    durations = project['durations']
    preds = project['predecessors']
    demands = project['demands']
    capacities = project['capacities']
    succ = successors_of(project)

    pop_size = params.get('pop_size', 20)
    iteration_num = params.get('iteration_num', 25)
    if pop_size < 1:
        pop_size = 1   # guard: C++ assumes pop_size >= 1
    total = 2 * pop_size
    indeg0 = [len(p) for p in preds]

    codes = [None] * total      # activity lists (0-based, topological)
    scodes = [None] * total     # continuous position encoding
    mks = [None] * total        # cached forward makespans
    best_mk = None
    best_st = None
    rank = list(range(total))   # rank positions -> individual slots

    # --- convert_code: repair any permutation into a topological list -------
    def repair(code):
        # C++ repeatedly picks the ready activity appearing earliest in the
        # gene; a heap keyed by gene position gives the same picks in O(n log n).
        pos = [0] * n
        for i, a in enumerate(code):
            pos[a] = i
        indeg = indeg0[:]
        heap = [(pos[a], a) for a in range(n) if indeg[a] == 0]
        heapify(heap)
        out = []
        while heap:
            a = heappop(heap)[1]
            out.append(a)
            for s2 in succ[a]:
                indeg[s2] -= 1
                if indeg[s2] == 0:
                    heappush(heap, (pos[s2], s2))
        return out

    # --- SGS: serial decode of one activity list -----------------------------
    def decode_ind(ind):
        nonlocal best_mk, best_st
        mk, st = serial_sgs_decode(codes[ind], project)
        mks[ind] = mk
        # C++ inspects the population leader once per pass; the best decode
        # seen is tracked instead (never worse, always defined).
        if best_mk is None or mk < best_mk:
            best_mk = mk
            best_st = st

    # --- convert_itos: activity list -> continuous encoding ------------------
    def itos(ind):
        code = codes[ind]
        sc = [0.0] * n
        # virtual end gets a random key in [0,1], virtual start n + key
        # (C++ rand()%101/100); real activities keep position + jitter.
        sc[0] = rng.randint(0, 100) / 100.0
        pm = [0] * n
        for i, a in enumerate(code):
            pm[a] = i + 1
        for a in range(1, n - 1):
            sc[a] = pm[a] + rng.randint(0, 100) / 100.0
        sc[n - 1] = n + rng.randint(0, 100) / 100.0
        scodes[ind] = sc

    # --- convert_stoi: continuous encoding -> activity list ------------------
    def stoi(ind):
        sc = scodes[ind]
        # C++ inserts into std::map<double,int>: duplicate keys silently drop
        # activities and leave stale genes behind; a stable sort keeps them all.
        codes[ind] = sorted(range(n), key=lambda a: sc[a])

    # --- local_search: FBI backward pass -------------------------------------
    def local_search(begin, end):
        for k in range(begin, end):
            ind = rank[k]
            code = codes[ind]
            mk = mks[ind]
            horizon = mk + 100   # C++ anchors the backward pass at makespan+100
            # C++ initialises resourcep only up to Σdurations but scans up to
            # the anchor (stale reads above it); the whole range is initialised
            # here.  No duration exceeds the makespan, so indices stay inside.
            res = [[c] * (horizon + 1) for c in capacities]
            bstart = [0] * n
            for m in range(n - 1, -1, -1):   # reverse gene order = reverse topo
                act = code[m]
                bound = horizon
                for s2 in succ[act]:
                    v = bstart[s2] - durations[act]
                    if v < bound:
                        bound = v
                if bound < 0:
                    bound = 0   # C++ indexes resourcep negatively (UB); clamp
                d_a = durations[act]
                dem = demands[act]
                start = bound
                if d_a:
                    while True:  # slide left past resource conflicts
                        conflict = -1
                        for k2 in range(r):
                            d = dem[k2]
                            if d:
                                rk = res[k2]
                                if min(rk[start:start + d_a]) < d:
                                    for u in range(start, start + d_a):
                                        if rk[u] < d:
                                            conflict = u
                                            break
                                    break
                        if conflict < 0:
                            break
                        new_start = conflict - d_a
                        if new_start < 0:
                            new_start = 0
                        if new_start >= start:
                            break   # pinned at 0; keep this placement
                        start = new_start
                bstart[act] = start
                for k2 in range(r):
                    d = dem[k2]
                    if d:
                        rk = res[k2]
                        for u in range(start, start + d_a):
                            rk[u] -= d
            # C++: |start[0] - start[n-1]| < decode[0] with start[0] == horizon
            if horizon - bstart[n - 1] < mk:
                # rebuild the gene from the backward start order (ties: virtual
                # start first, virtual end last — the C++ bubble-sort rules)
                order = sorted(range(n), key=lambda a: (bstart[a],
                                                        1 if a == 0 else 0,
                                                        0 if a == n - 1 else 1))
                # accept only a precedence-valid reorder (defensive; the C++
                # assumes it) — the returned schedule always comes from a
                # repaired list, so feasibility is unaffected either way.
                pm = [0] * n
                for i, a in enumerate(order):
                    pm[a] = i
                ok = True
                for i in range(n):
                    pi = pm[i]
                    for p in preds[i]:
                        if pm[p - 1] > pi:
                            ok = False
                            break
                    if not ok:
                        break
                if ok:
                    codes[ind] = order

    # --- algorithm1: GA branch (two-point OX group + uniform crossover group) -
    def algorithm1():
        ga_group = []
        uni_group = []
        visit1 = [False] * pop_size
        for i in range(pop_size):
            if rng.random() <= prob_ga1:
                ga_group.append(i)
                visit1[i] = True
            else:
                uni_group.append(i)
        if not ga_group and uni_group:
            ga_group.append(uni_group.pop(rng.randrange(len(uni_group))))
        elif not uni_group and ga_group:
            uni_group.append(ga_group.pop(rng.randrange(len(ga_group))))

        # two-point order crossover: 2 children per pair, both parents consumed
        while ga_group:
            if len(ga_group) == 1:
                p = ga_group[0]
                codes[rank[p + pop_size]] = list(codes[rank[p]])
                ga_group.clear()
            else:
                mi = rng.randrange(len(ga_group))
                fi = rng.randrange(len(ga_group))
                while mi == fi:
                    mi = rng.randrange(len(ga_group))
                    fi = rng.randrange(len(ga_group))
                mother = ga_group[mi]
                father = ga_group[fi]
                c1, c2 = two_point_ox(codes[rank[mother]], codes[rank[father]], n, rng)
                # C++ child1 (father prefix/suffix) uses the framework's c2
                codes[rank[father + pop_size]] = c2
                codes[rank[mother + pop_size]] = c1
                ga_group.remove(father)
                ga_group.remove(mother)

        # uniform crossover: one child per pairing, only the father leaves
        while uni_group:
            if len(uni_group) == 1:
                p = uni_group[0]
                codes[rank[p + pop_size]] = list(codes[rank[p]])
                uni_group.clear()
            else:
                mi = rng.randrange(len(uni_group))
                fi = rng.randrange(len(uni_group))
                while mi == fi:
                    mi = rng.randrange(len(uni_group))
                    fi = rng.randrange(len(uni_group))
                mother = uni_group[mi]
                father = uni_group[fi]
                mc = codes[rank[mother]]
                fc = codes[rank[father]]
                child = [0] * n
                visited = [False] * n
                gaps = []
                for i in range(n):
                    if rng.random() <= 0.5:
                        a = fc[i]
                        child[i] = a
                        visited[a] = True
                    else:
                        gaps.append(i)
                dig = 0
                for a in mc:
                    if not visited[a]:
                        child[gaps[dig]] = a
                        dig += 1
                codes[rank[father + pop_size]] = child
                uni_group.remove(father)
        return visit1

    # --- algorithm2: differential evolution on the continuous encoding -------
    def algorithm2():
        de_group = []
        other_group = []
        visit2 = [False] * pop_size
        for i in range(pop_size):
            if rng.random() <= prob_ed1:
                de_group.append(i)
                visit2[i] = True
            else:
                other_group.append(i)
        if not de_group and other_group:
            de_group.append(other_group.pop(rng.randrange(len(other_group))))
        elif not other_group and de_group:
            other_group.append(de_group.pop(rng.randrange(len(de_group))))

        def copy_child(p):
            scodes[rank[p + pop_size]] = list(scodes[rank[p]])

        def de_child(loc0, others):
            # C++ generate_cauchy(0.5, 0.1) is redrawn per individual from the
            # shared rng so runs stay reproducible (C++ used random_device).
            fr = 0.5 + 0.1 * math.tan(math.pi * (rng.random() - 0.5))
            base = scodes[rank[loc0]]
            va = scodes[rank[others[0]]]
            vb = scodes[rank[others[1]]]
            vc = scodes[rank[others[2]]]
            scodes[rank[loc0 + pop_size]] = [
                base[i] + fr * (va[i] + vb[i] - base[i] - vc[i]) for i in range(n)
            ]

        if len(de_group) <= 3:
            for p in de_group:
                copy_child(p)
        else:
            for location in range(len(de_group)):
                # Cr ~ Normal(0.5, 0.1) gates the mutation (C++ per individual)
                cr = rng.gauss(0.5, 0.1)
                if rng.random() <= cr:
                    v = list(de_group)
                    loc0 = v[location]
                    v.remove(loc0)
                    loc1 = v[rng.randrange(len(v))]
                    v.remove(loc1)
                    loc2 = v[rng.randrange(len(v))]
                    v.remove(loc2)
                    loc3 = v[rng.randrange(len(v))]
                    de_child(loc0, [loc1, loc2, loc3])
                else:
                    copy_child(de_group[location])
        if len(other_group) <= 3:
            for p in other_group:
                copy_child(p)
        else:
            for location in range(len(other_group)):
                cr = rng.gauss(0.5, 0.1)
                if rng.random() <= cr:
                    v = list(other_group)
                    loc0 = v[location]
                    v.remove(loc0)
                    loc1 = v[rng.randrange(len(v))]
                    v.remove(loc1)
                    loc2 = v[rng.randrange(len(v))]
                    v.remove(loc2)
                    # 4th vector: half from own group, half from the DE group
                    if rng.random() < 0.5:
                        loc4 = v[rng.randrange(len(v))]
                    else:
                        loc4 = de_group[rng.randrange(len(de_group))]
                    de_child(loc0, [loc1, loc2, loc4])
                else:
                    copy_child(other_group[location])
        return visit2

    def run_children_decode():
        for i in range(pop_size, total):
            ind = rank[i]
            codes[ind] = repair(codes[ind])
        for i in range(pop_size, total):
            itos(rank[i])
        for i in range(pop_size, total):
            decode_ind(rank[i])
        local_search(pop_size, total)

    # ---- run() ----
    # init_populaiton: random permutations (repaired to topological next)
    for k in range(pop_size):
        code = list(range(n))
        rng.shuffle(code)
        codes[k] = code
    for k in range(pop_size):
        codes[k] = repair(codes[k])
    for k in range(pop_size):
        decode_ind(k)
    local_search(0, pop_size)    # rank is still the identity here (C++ rank_all)
    for k in range(pop_size):
        itos(k)

    # iteration(): rank the parents, then co-evolve.
    # C++ counts 2*pop_size generated schedules per algorithm run against
    # iteration_num (its default 1000 ≈ 12 passes); iteration_num is read here
    # directly as the number of co-evolution passes, matching the other
    # framework solvers' parameter semantics.
    rank = sorted(range(pop_size), key=lambda i: mks[i]) + list(range(pop_size, total))
    prob1 = 1.0
    prob2 = 1.0
    prob_ga1 = 0.5
    prob_ed1 = 0.5
    fit0 = [mks[rank[0]]]
    fit1 = [mks[rank[0]]]
    eval_counter = 0
    cycle_time = 0

    for generation in range(iteration_num):
        progress.advance(generation + 1, iteration_num)
        cycle_time += 1
        if cycle_time == 50 and len(fit0) >= 50 and len(fit1) >= 50:
            # C++ 50-cycle adaptation of which sub-algorithm runs; guarded
            # against its division-by-zero / NaN paths.
            c0 = 0.0
            c1 = 0.0
            for i in range(49):
                if fit0[i] > 0:
                    c0 += (fit0[i] - fit0[i + 1]) / fit0[i]
                if fit1[i] > 0:
                    c1 += (fit1[i] - fit1[i + 1]) / fit1[i]
            tot = c0 + c1
            if tot > 0:
                prob1 = max(0.1, min(0.9, c0 / tot))
                prob2 = max(0.1, min(0.9, c1 / tot))
        if cycle_time == 100:
            prob1 = 1.0
            prob2 = 1.0
            cycle_time = 0

        flag = False
        if rng.random() <= prob1:
            flag = True
            visit1 = algorithm1()
            # insertion mutation with an adaptive rate (C++ mu_prob; its
            # 50/0 division gives -inf on the first run, i.e. no mutation)
            if eval_counter > 0:
                mu = 0.05 * (1.0 - 50.0 / eval_counter)
            else:
                mu = -1.0
            if mu > 0:
                for i in range(pop_size, total):
                    code = codes[rank[i]]
                    for j in range(1, n):
                        if rng.random() <= mu:
                            code.insert(rng.randrange(j), code.pop(j))
            run_children_decode()
            # credit-based update of the crossover-group split probability
            g1 = 0.0
            g2 = 0.0
            for i in range(pop_size):
                imp = mks[rank[i]] - mks[rank[i + pop_size]]
                if imp > 0:
                    if visit1[i]:
                        g1 += imp
                    else:
                        g2 += imp
            tot = g1 + g2
            if tot > 0:
                # C++ gets 0/0 -> NaN -> 0.9 here; the probability is kept
                # unchanged instead when neither group improved.
                prob_ga1 = max(0.1, min(0.9, g1 / tot))
            rank = sorted(range(total), key=lambda i: mks[i])
            fit0.append(mks[rank[0]])
            eval_counter += 2 * pop_size
        else:
            fit0.append(fit0[-1])

        if (not flag) or rng.random() <= prob2:
            visit2 = algorithm2()
            for i in range(pop_size, total):
                stoi(rank[i])
            run_children_decode()
            e1 = 0.0
            e2 = 0.0
            for i in range(pop_size):
                imp = mks[rank[i]] - mks[rank[i + pop_size]]
                if imp > 0:
                    if visit2[i]:
                        e1 += imp
                    else:
                        e2 += imp
            tot = e1 + e2
            if tot > 0:
                # C++ reuses visit1 here (copy-paste bug); visit2 — this
                # branch's own partition — is used instead.
                prob_ed1 = max(0.1, min(0.9, e1 / tot))
            rank = sorted(range(total), key=lambda i: mks[i])
            fit1.append(mks[rank[0]])
            eval_counter += 2 * pop_size
        else:
            fit1.append(fit1[-1])

    return {'makespan': best_mk, 'starts': best_st}
