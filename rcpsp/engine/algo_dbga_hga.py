"""Pure-Python ports of the legacy C++ solvers DBGA (DBGA.cpp) and HGA (HGA.cpp).

DBGA — "double bidirectional" genetic algorithm.  Two populations share one
pool of per-activity priority genes: the left population is decoded by a
forward serial SGS that always schedules the eligible activity with the
smallest key, the right population by the mirrored (backward) SGS that
schedules the largest key first — in both directions a small key means
"early", so genes stay comparable across the two populations.  run() then
decomposes a reference schedule around a time window (with the (0, 1) bounds
it actually passes, the window always covers the whole project), evolves the
window sub-problem with a GA whose crossover locates the father's busiest
resource-utilisation window (TUR) and mixes the parents' genes around it, and
finally merges the sub-schedules back into global genes and re-decodes both
populations with the backward SGS.

HGA — hybrid genetic algorithm with forward-backward improvement.  The
initial population is sampled with regret-biased weights on the CPM latest
finish times (urgent activities are picked more often); every individual and
every child is improved by FBI (forward decode, backward decode, forward
re-decode of the backward order — keeping the better schedule and re-sorting
the gene into schedule order).  The crossover is a *peak* crossover: the
father's high-utilisation "peak" clusters are copied as blocks (each dragging
its still-unplaced predecessors along) while the mother's order fills the
gaps; children are mutated with precedence-preserving adjacent swaps.  After
a global GA phase the search narrows to a neighbourhood of the best
individual (mostly clones of the elite order with regret-biased drift) and
keeps evolving there.

Contract: (project, params, rng) -> {'makespan': int, 'starts': list[int]}.
Every candidate schedule comes out of a serial SGS decode (forward, or the
mirrored equivalent of the C++ backward SGS), so returned schedules are
always precedence- and resource-feasible with starts[n-1] == 0; all
randomness is drawn from the provided rng so equal seeds reproduce equal
results.
"""

from bisect import bisect_right
from collections import deque
from heapq import heapify, heappop, heappush
from itertools import accumulate

from rcpsp.engine.ga_framework import swap_mutation
from rcpsp.engine.sgs import topological_order
from rcpsp import progress


# ── shared serial SGS decoder ────────────────────────────────────────────────

def _sgs(preds, succ, durations, demands, caps, n, r, T, keys, max_mode, active):
    """Serial schedule generation scheme for one network.

    Repeatedly schedules the precedence-eligible activity with the smallest
    (``max_mode``: largest) key at its earliest precedence- and
    resource-feasible start.  This drives every decode of both ports:
    DBGA's ldecode/left_SGS (min-key, forward) and rdecode/right_SGS
    (max-key, through the mirrored network), and HGA's order-based decodes
    (keys = positions in a topological activity list).  ``active`` restricts
    scheduling to a sub-network (DBGA's decomposition).  A serial SGS always
    finishes every activity inside [0, Σdurations), so the T-sized grid
    suffices and no index can escape it.
    """
    starts = [0] * n
    indeg = [len(p) for p in preds]
    sign = -1 if max_mode else 1
    act_none = active is None
    heap = [(sign * keys[i], i) for i in range(n)
            if indeg[i] == 0 and (act_none or active[i])]
    heapify(heap)
    res = [[c] * T for c in caps]
    while heap:
        _, act = heappop(heap)
        bound = 0
        for p in preds[act]:
            f = starts[p - 1] + durations[p - 1]
            if f > bound:
                bound = f
        dur = durations[act]
        dem = demands[act]
        if dur:
            delay = 0
            # Incremental window verification: once a resource passed the
            # check at position p, the whole window [p, p+dur) is known-good
            # for it (res does not change inside one decode), so a later
            # retry only rescans the units newly entered — the found first
            # conflict, and therefore the C++ `goto Flag` jump target, is
            # exactly the same as a full rescan.
            vt = [-1 << 30] * r
            while True:
                t = bound + delay
                wend = t + dur
                ok = True
                for k in range(r):
                    d = dem[k]
                    if d:
                        rk = res[k]
                        cs = vt[k] + dur
                        if cs < t:
                            cs = t
                        u = cs
                        while u < wend:
                            if rk[u] < d:
                                delay = u - bound + 1
                                ok = False
                                break
                            u += 1
                        if not ok:
                            break
                        vt[k] = t
                if ok:
                    break
            starts[act] = t
            for k in range(r):
                d = dem[k]
                if d:
                    rk = res[k]
                    for u in range(t, t + dur):
                        rk[u] -= d
        else:
            starts[act] = bound
        for s2 in succ[act]:
            v = indeg[s2] - 1
            indeg[s2] = v
            if v == 0 and (act_none or active[s2]):
                heappush(heap, (sign * keys[s2], s2))
    mk = 0
    for i in range(n):
        if act_none or active[i]:
            e = starts[i] + durations[i]
            if e > mk:
                mk = e
    return mk, starts


class _Net:
    """A scheduling network (predecessor/successor lists) plus its mirror.

    The mirror reverses every precedence edge, so a forward SGS on the
    mirror IS the C++ backward SGS: earliest-in-mirror = latest-in-original
    and the conflict-jump rules coincide, while mapping
    s_i = mk' - s'_i - d_i back always yields a feasible schedule with
    starts[n-1] == 0 and makespan == mk' exactly.  The C++ instead anchored
    its backward passes at Σdurations-10 / makespan+50 and could index its
    resource array negatively on tight instances (uninitialised reads).
    """

    __slots__ = ('n', 'r', 'preds', 'succ', 'mpreds', 'msucc',
                 'durations', 'demands', 'caps', 'T', 'active')

    def __init__(self, project, preds, durations, active=None):
        self.n = project['n']
        self.r = project['r']
        self.preds = preds
        self.durations = durations
        self.demands = project['demands']
        self.caps = project['capacities']
        self.T = sum(durations)
        self.active = active
        n = self.n
        succ = [[] for _ in range(n)]
        for i in range(n):
            for p in preds[i]:
                succ[p - 1].append(i)
        self.succ = succ
        mpreds = [[s + 1 for s in succ[i]] for i in range(n)]
        msucc = [[] for _ in range(n)]
        for i in range(n):
            for p in mpreds[i]:
                msucc[p - 1].append(i)
        self.mpreds = mpreds
        self.msucc = msucc

    def forward(self, keys):
        """C++ ldecode / sub_ldecode / left_SGS: forward serial SGS with the
        smallest key first."""
        return _sgs(self.preds, self.succ, self.durations, self.demands,
                    self.caps, self.n, self.r, self.T, keys, False, self.active)

    def order(self, genome):
        """C++ decode_forward1/2/3: decode an explicit activity list (must be
        topological, as everywhere in HGA)."""
        keys = [0] * self.n
        for pos, a in enumerate(genome):
            keys[a] = pos
        return self.forward(keys)

    def backward(self, keys, max_mode):
        """C++ rdecode / right_SGS (max_mode=True) and HGA decode_backward
        (max_mode=False with keys = reversed activity-list positions)."""
        mk, s2 = _sgs(self.mpreds, self.msucc, self.durations, self.demands,
                      self.caps, self.n, self.r, self.T, keys, max_mode,
                      self.active)
        dur = self.durations
        return mk, [mk - s2[i] - dur[i] for i in range(self.n)]


# ── DBGA ─────────────────────────────────────────────────────────────────────

def dbga(project, params, rng):
    """DBGA — double bidirectional genetic algorithm (DBGA.cpp).

    Strategy: two populations of per-activity priority keys — the left one
    decoded forward (smallest key first) and the right one decoded backward
    (largest key first, via the mirrored network).  A reference schedule is
    decomposed into a window sub-problem Psub (with the (0, 1) window the
    C++ actually passes, Psub is the whole project), both populations are
    decoded on it, and GA_iteration alternately breeds children from the
    left parents, decodes them backward into the right population, and from
    the right parents, decodes them forward into the left one.  The
    crossover copies the father's genes inside the mother's busiest
    resource-utilisation window while pushing the mother's outside-genes
    ±30 away from it, plus a random key diversification; the better of two
    children replaces individual k unless k is the population's best.  A
    final merge turns the sub-schedules into finish-time genes and
    backward-decodes both populations over the whole project.

    Params: pop_size (default 40), iteration_num (default 25).
    """
    pop_size = max(1, int(params.get('pop_size', 40)))
    iteration_num = max(0, int(params.get('iteration_num', 25)))

    full = _Net(project, project['predecessors'], project['durations'])
    n = full.n
    r = full.r
    durations = full.durations
    demands = full.demands
    caps = full.caps
    preds = full.preds

    # init_population: random priority genes, the right genome starting as a
    # copy of the left one (DBGA.cpp init_population).
    lcode = [[rng.randrange(1000) for _ in range(n)] for _ in range(pop_size)]
    rcode = [list(g) for g in lcode]
    lmk, lst, rmk, rst = [], [], [], []
    for k in range(pop_size):
        m, s = full.forward(lcode[k])          # ldecode
        lmk.append(m)
        lst.append(s)
        # C++ gates rdecode on 32<=n<=122, leaving the right population
        # undecoded (uninitialised reads) for smaller instances; gate dropped.
        m, s = full.backward(rcode[k], True)   # rdecode
        rmk.append(m)
        rst.append(s)

    best_mk = None
    best_st = None

    def consider(mk, st):
        nonlocal best_mk, best_st
        if best_mk is None or mk < best_mk:
            best_mk = mk
            best_st = st

    # The C++ only tracks results from the_second_step's loop (and reports
    # the sub makespan, discarding the merged global decodes); every
    # full-project decode is tracked here instead.
    for k in range(pop_size):
        consider(lmk[k], lst[k])
        consider(rmk[k], rst[k])

    # ---- the_first_step(init, constration, 0, 1): window decomposition -----
    ref = rng.randrange(pop_size)
    pt1 = 0
    # C++ anchors pt2 at the raw backward anchor Σdur-10, which merely covers
    # the whole schedule; the horizon Σdur has the same covering effect.
    pt2 = full.T
    # Sb: forward re-schedule keyed by the reference's right-decoded starts
    # (the C++ min-priority loop never updates its running minimum — the
    # sub_ldecode copy does — so a true minimum-key decode is used).
    sb_mk, sb = full.forward(rst[ref])

    lft = 0
    est = sb_mk   # C++ reads the overwritten raw anchor here; the rescheduled
    for i in range(n):   # makespan is used — both leave the window whole
        if sb[i] < pt1 and sb[i] + durations[i] > lft:
            lft = sb[i] + durations[i]
        if sb[i] + durations[i] > pt2 and sb[i] < est:
            est = sb[i]
    B1, core, B2 = [], [], []
    for i in range(1, n - 1):
        if sb[i] + durations[i] > pt1 and sb[i] < pt2:
            if sb[i] >= lft and sb[i] + durations[i] <= est:
                core.append(i)
            if sb[i] < lft:
                B1.append(i)
            if sb[i] + durations[i] > est:
                B2.append(i)
    sub_set = {0, n - 1}
    sub_set.update(B1)
    sub_set.update(core)
    sub_set.update(B2)
    sub_acts = sorted(sub_set)
    core_set = set(core)

    # sub_duration: activities straddling a window boundary keep only their
    # in-window part (the_first_step).  With pt1=0/pt2=Σdur nothing trims,
    # so B1=B2=∅ and Psub is the whole project, exactly as the C++ runs.
    sub_dur = durations[:]
    for i in sub_acts:
        if i != n - 1:
            if sb[i] < pt1 and sb[i] + durations[i] > pt1:
                sub_dur[i] = sb[i] + durations[i] - pt1
            elif sb[i] < pt2 and sb[i] + durations[i] > pt2:
                sub_dur[i] = sb[i] + durations[i] - pt2

    # Psub's network: BFS from the virtual end backwards; connect_node adds
    # direct edges to sub-network predecessors and recurses through non-sub
    # intermediaries (the transitive closure restricted to Psub).
    spreds = [[] for _ in range(n)]
    arranged = set(sub_set)
    arranged.discard(0)
    que = deque([0])

    def connect(start, endp):
        e = endp - 1
        if e in sub_set:
            if endp not in spreds[start]:
                spreds[start].append(endp)
            if e in arranged:
                arranged.discard(e)
                que.append(e)
        else:
            for p in preds[e]:
                connect(start, p)

    while que:
        act = que.popleft()
        for p in preds[act]:
            connect(act, p)

    sub = _Net(project, spreds, sub_dur,
               active=[i in sub_set for i in range(n)])
    sub_is_full = len(sub_set) == n

    if sub_is_full:
        # the_second_step re-decodes over Psub; with the full window Psub IS
        # the project, so the step-1 decodes are reused verbatim.
        slmk, slst, srmk, srst = lmk, lst, rmk, rst
    else:
        slmk, slst, srmk, srst = [], [], [], []
        for k in range(pop_size):
            m, s = sub.forward(lcode[k])
            slmk.append(m)
            slst.append(s)
            m, s = sub.backward(rcode[k], True)
            srmk.append(m)
            srst.append(s)

    # ---- the_second_step: GA_iteration over Psub --------------------------
    ndiv = len(core) // 10   # Diversification strength: core size / 10

    def tour(pmk):
        """Two-way tournament on the source population's makespans."""
        c1 = rng.randrange(pop_size)
        c2 = rng.randrange(pop_size)
        if pop_size > 1:
            while c2 == c1:
                c2 = rng.randrange(pop_size)
        return c1 if pmk[c1] < pmk[c2] else c2    # C++ ties -> choice2

    def tur_window(idx, length, sts, mks, cache):
        """C++ TUR window: the father's highest-utilisation window of the
        given length.  RUR is the average resource utilisation (the C++
        hard-codes a /4 divisor — scale-equivalent for this argmax; its
        sliding-window initialisation used the whole-schedule sum, corrected
        here to a real sliding argmax, and the window is clipped to the
        makespan instead of reading past the profile arrays)."""
        mk = mks[idx]
        pre = cache.get(idx)
        if pre is None:
            st = sts[idx]
            deltas = [[0] * (mk + 1) for _ in range(r)]
            for i in sub_acts:
                di = sub_dur[i]
                if di:
                    si = st[i]
                    dm = demands[i]
                    for k in range(r):
                        d = dm[k]
                        if d:
                            deltas[k][si] += d
                            deltas[k][si + di] -= d
            usages = [list(accumulate(deltas[k])) for k in range(r)]
            inv = [1.0 / caps[k] for k in range(r)]
            rur = [0.0] * mk
            for t in range(mk):
                s = 0.0
                for k in range(r):
                    s += usages[k][t] * inv[k]
                rur[t] = s / r
            pre = [0.0]
            pre.extend(accumulate(rur))
            cache[idx] = pre
        L = length if length < mk else mk
        if L <= 0:
            return 0, 0
        cand = mk - L                 # window starts span 0..mk-L-1 (C++ scan)
        if cand <= 0:
            return 0, L
        diffs = [pre[s + L] - pre[s] for s in range(cand)]
        st0 = diffs.index(max(diffs))
        return st0, st0 + L

    def ga_update(src_code, src_mk, src_st, dst_code, dst_mk, dst_st, backward):
        """One direction of GA_iteration: breed children from the SOURCE
        population, decode them in the TARGET population's direction (the
        bidirectional cross-pollination) and write the better child into
        target individual k.  Genes and decodes are kept in sync — the C++
        left its shared member decodes stale after each replacement."""
        cache = {}
        for k in range(pop_size):
            children = []
            for _ in range(2):                    # C++ child_num = 2
                # C++ `rand()%1` is always 0 (the father=k branch is dead);
                # both symmetric branches are kept as a real coin flip.
                if rng.random() < 0.5:
                    father = k
                    mother = tour(src_mk)
                else:
                    mother = k
                    father = tour(src_mk)
                fmk = src_mk[father]
                len_ = int(0.25 * fmk)
                length = len_ + rng.randrange(len_) if len_ > 0 else 0
                wst, wen = tur_window(father, length, src_st, src_mk, cache)
                mst = src_st[mother]
                mcode = src_code[mother]
                fcode = src_code[father]
                child = list(mcode)   # non-sub genes from the mother (the C++
                                      # leaves them uninitialised — never read)
                for i in sub_acts:
                    s_i = mst[i]
                    if s_i >= wen:
                        child[i] = mcode[i] + 30    # pushed after the window
                    elif s_i + sub_dur[i] <= wst:
                        child[i] = mcode[i] - 30    # pushed before the window
                    else:
                        child[i] = fcode[i]         # father's gene inside it
                for _ in range(ndiv):               # Diversification
                    a = sub_acts[rng.randrange(len(sub_acts))]
                    digit = rng.randrange(n)
                    # C++ `rand()%1` (always subtract) -> a real coin flip
                    if rng.random() < 0.5:
                        child[a] += digit
                    else:
                        child[a] -= digit
                children.append(child)
            decs = [sub.backward(c, True) if backward else sub.forward(c)
                    for c in children]
            bc = 1 if decs[1][0] < decs[0][0] else 0   # C++: child 1 only if
                                                       # strictly better
            # Replacement: replace k unless k is the population's current
            # best and the child is no better (GA_iteration).
            min_act = 0
            min_span = dst_mk[0]
            for i in range(1, pop_size):
                if dst_mk[i] < min_span:
                    min_span = dst_mk[i]
                    min_act = i
            if min_act != k or decs[bc][0] < min_span:
                dst_code[k] = children[bc]
                dst_mk[k] = decs[bc][0]
                dst_st[k] = decs[bc][1]

    for generation in range(iteration_num):
        progress.advance(generation + 1, iteration_num)
        # GA_iteration: update the right population first (children of left
        # parents, backward-decoded), then the left one.
        ga_update(lcode, slmk, slst, rcode, srmk, srst, True)
        ga_update(rcode, srmk, srst, lcode, slmk, slst, False)
        if sub_is_full:
            for k in range(pop_size):
                consider(slmk[k], slst[k])
                consider(srmk[k], srst[k])

    # ---- the_third_step: merge Psub back and re-decode globally -----------
    # Core genes keep their sub-decoded finish times (+pt1), everything else
    # keeps Sb's; both populations are backward-decoded over the whole
    # project (C++ rdecode).  These decodes are tracked as results (the C++
    # computed them but never recorded them).
    for sts in (slst, srst):
        for k in range(pop_size):
            g = [0] * n
            for i in range(n):
                if i in core_set:
                    g[i] = sts[k][i] + durations[i] + pt1
                else:
                    g[i] = sb[i] + durations[i]
            mk, st = full.backward(g, True)
            consider(mk, st)

    return {'makespan': best_mk, 'starts': best_st}


# ── HGA helpers ──────────────────────────────────────────────────────────────

def _biased_order(rng, preds, succ, n, lft, elite=None, follow_p=0.0):
    """Regret-biased activity-list sampling on LFT (HGA init_population and
    the_two_phase's neighbour construction).

    Among the precedence-eligible activities the pick weight is
    w = maxLFT - LFT + 1 (urgent, small-LFT activities are favoured); with
    an elite list, the next unplaced elite activity is followed with
    probability follow_p per activity instead.
    """
    indeg = [len(p) for p in preds]
    elig = [i for i in range(n) if indeg[i] == 0]
    placed = [False] * n
    order = []
    eidx = 0
    count = 0
    while count < n:
        a = -1
        if elite is not None and rng.random() < follow_p:
            while eidx < n and placed[elite[eidx]]:
                eidx += 1
            if eidx < n:
                cand = elite[eidx]
                if indeg[cand] == 0:   # always true for a topological elite
                    a = cand
        if a < 0:
            if len(elig) == 1:
                a = elig[0]
            else:
                mx = 0
                for i in elig:
                    if lft[i] > mx:
                        mx = lft[i]
                w = [mx - lft[i] + 1 for i in elig]
                total = sum(w)
                pro = rng.randrange(total) if total > 0 else 0
                cum = list(accumulate(w))
                idx = bisect_right(cum, pro)
                if idx >= len(elig):
                    idx = len(elig) - 1
                a = elig[idx]
        order.append(a)
        placed[a] = True
        count += 1
        elig.remove(a)
        newly = []
        for s in succ[a]:
            v = indeg[s] - 1
            indeg[s] = v
            if v == 0:
                newly.append(s)
        if newly:
            newly.sort()   # C++ re-scans activities in index order
            elig.extend(newly)
    return order


def _peaks(st, mk, thr, n, r, durations, demands, caps):
    """peak_caculate1/2: segments of a schedule where the average resource
    utilisation exceeds thr ∈ [0.75, 0.91).  Each segment collects the real
    activities running inside it, an activity joining its first segment
    only (the C++ judge check)."""
    segs = []
    if mk <= 0:
        return segs
    # Per-resource usage profiles over [0, mk) via delta events + prefix
    # sums (replaces the C++ [1000][1000][10] member array).
    deltas = [[0] * (mk + 1) for _ in range(r)]
    for i in range(1, n - 1):        # real activities (the C++ scan range)
        di = durations[i]
        if di:
            si = st[i]
            dm = demands[i]
            for k in range(r):
                d = dm[k]
                if d:
                    deltas[k][si] += d
                    deltas[k][si + di] -= d
    usages = [list(accumulate(deltas[k])) for k in range(r)]
    inv = [1.0 / caps[k] for k in range(r)]
    # busy ⟺ 1 - average remaining fraction > thr (the C++ comparison)
    busy = [False] * mk
    for t in range(mk):
        s = 0.0
        for k in range(r):
            s += (caps[k] - usages[k][t]) * inv[k]
        busy[t] = (1.0 - s / r) > thr
    claimed = set()
    t = 0
    while t < mk:
        if busy[t]:
            a = t
            while t < mk and busy[t]:
                t += 1
            b = t
            seg = [i for i in range(1, n - 1)
                   if i not in claimed and st[i] < b and st[i] + durations[i] > a]
            if seg:
                claimed.update(seg)
                segs.append(seg)
        else:
            t += 1
    return segs


def _topo_repair(order, preds, succ, n):
    """Stable topological repair: Kahn's algorithm that always emits, among
    the precedence-ready activities, the one earliest in ``order``.  An
    already-topological order passes through unchanged."""
    pos = [0] * n
    for i, a in enumerate(order):
        pos[a] = i
    indeg = [len(p) for p in preds]
    heap = [(pos[a], a) for a in range(n) if indeg[a] == 0]
    heapify(heap)
    out = []
    while heap:
        _, a = heappop(heap)
        out.append(a)
        for s in succ[a]:
            v = indeg[s] - 1
            indeg[s] = v
            if v == 0:
                heappush(heap, (pos[s], s))
    return out


def _peak_child(fill, owner, segs, preds, succ, n):
    """Peak crossover child (HGA evolution / evolution_first).

    The owner's peak segments are copied as blocks at (roughly) their owner
    positions, each preceded by its still-unplaced direct predecessors,
    while ``fill``'s order fills the remaining positions; the tail is swept
    from ``fill``.  With no segments the owner is cloned outright.  The C++
    construction can emit a non-topological list (decoded through the
    shared, stale start[] array — infeasible schedules); a stable
    topological repair fixes that without touching valid lists, and the
    mother fill is guarded against running past its end (C++ OOB read).
    """
    if not segs:
        return list(owner)
    inpeak = set()
    for seg in segs:
        inpeak.update(seg)
    fpos = {a: i for i, a in enumerate(owner)}
    child = []
    placed = set()
    for seg in segs:
        min_index = min(fpos[a] for a in seg)
        mi = 0
        while len(child) < min_index and mi < n:
            a = fill[mi]
            mi += 1
            if a not in placed and a not in inpeak:
                child.append(a)
                placed.add(a)
        # the segment's unplaced direct predecessors, in first-appearance order
        v = []
        seen = set()
        for a in seg:
            for p in preds[a]:
                p0 = p - 1
                if p0 not in seen:
                    seen.add(p0)
                    v.append(p0)
        for p in v:
            if p not in placed and p not in inpeak:
                child.append(p)
                placed.add(p)
        for a in seg:
            if a not in placed:   # segments are disjoint; defensive guard
                child.append(a)
                placed.add(a)
    for a in fill:
        if a not in placed:
            child.append(a)
            placed.add(a)
    return _topo_repair(child, preds, succ, n)


# ── HGA ──────────────────────────────────────────────────────────────────────

def hga(project, params, rng):
    """HGA — hybrid genetic algorithm with FBI and peak crossover (HGA.cpp).

    Strategy: the population holds activity lists sampled with
    regret-biased LFT weights; each individual (and each child) goes through
    forward-backward improvement — forward decode, backward decode, forward
    re-decode of the backward order — keeping the better schedule and
    re-sorting its gene into schedule order.  Breeding pairs the ranked
    mothers with random fathers and applies the peak crossover (the father's
    high-utilisation clusters copied as blocks, the mother's order filling
    the gaps) plus precedence-preserving adjacent-swap mutation, followed by
    a μ+λ selection.  After iteration_time_1(+1) global rounds the search
    narrows to a neighbourhood of the best individual — neighbours mostly
    follow the elite order with regret-biased drift — and evolves there for
    iteration_time_2 more rounds.

    Params: pop_size (default 40), neighbor_size (default 30),
    iteration_time_1 (default 3), iteration_time_2 (default 3),
    mutation_pro (default 0.05).
    """
    pop_size = max(1, int(params.get('pop_size', 40)))
    neighbor_size = int(params.get('neighbor_size', 30))
    neighbor_size = max(1, min(neighbor_size, pop_size))
    it1 = max(0, int(params.get('iteration_time_1', 3)))
    it2 = max(0, int(params.get('iteration_time_2', 3)))
    mpro = float(params.get('mutation_pro', 0.05))

    net = _Net(project, project['predecessors'], project['durations'])
    n = net.n
    r = net.r
    durations = net.durations
    demands = net.demands
    caps = net.caps
    preds = net.preds
    succ = net.succ

    # caculate_LFT: CPM earliest starts, then latest finish times.
    topo = topological_order(project)
    es = [0] * n
    for i in topo:
        e = 0
        for p in preds[i]:
            v = es[p - 1] + durations[p - 1]
            if v > e:
                e = v
        es[i] = e
    lcp = max(es[i] + durations[i] for i in range(n))
    lft = [lcp] * n
    for i in reversed(topo):
        m = lft[i]
        for s in succ[i]:
            v = lft[s] - durations[s]
            if v < m:
                m = v
        lft[i] = m

    best_mk = None
    best_st = None

    def consider(mk, st):
        nonlocal best_mk, best_st
        if best_mk is None or mk < best_mk:
            best_mk = mk
            best_st = st

    def fbi(genome):
        """FBI_change1..4: forward decode, backward decode, forward decode
        of the backward order; keep the better schedule and re-sort the gene
        into schedule order (ties: virtual start first — the C++ bubble
        rules).  The backward pass runs on the mirrored network, which
        reproduces the C++ start order while staying feasible (the C++
        anchored at makespan+50 and could index its resource grid
        negatively)."""
        mk1, st1 = net.order(genome)
        keys = [0] * n
        for pos in range(n - 1, -1, -1):    # reversed genome positions
            keys[genome[pos]] = n - 1 - pos
        mk2, bstart = net.backward(keys, False)
        order2 = sorted(genome, key=lambda a: (bstart[a], a != n - 1))
        mk3, st3 = net.order(order2)
        if mk3 < mk1:
            mk, st = mk3, st3
        else:
            mk, st = mk1, st1
        gene = sorted(genome, key=lambda a: (st[a], a != n - 1))
        return (mk, st, gene)

    # init_population + FBI_change1 (plus ranking).
    indivs = [fbi(_biased_order(rng, preds, succ, n, lft))
              for _ in range(pop_size)]
    indivs.sort(key=lambda t: t[0])
    consider(indivs[0][0], indivs[0][1])

    def breed(pool, pool_size, pairs, thr):
        """evolution / evolution_first: peak crossover over the ranked pool.
        Mothers walk the pool in rank order, fathers are random pool
        members, and both parents are consumed once.  The C++ ferried
        children through shared rank_all slot arrays with stale indices;
        this returns them plainly and the caller μ+λ-selects."""
        top = pool[:min(pool_size, len(pool))]
        if not top or pairs <= 0:
            return []
        segs = [_peaks(st, mk, thr, n, r, durations, demands, caps)
                for (mk, st, g) in top]
        used = set()
        children = []
        digit = 0
        spins = 0
        while len(children) < 2 * pairs:
            mp = digit % len(top)
            digit += 1
            if mp in used:
                spins += 1
                if spins > 2 * len(top):
                    break
                continue
            spins = 0
            fp = rng.randrange(len(top))
            tries = 0
            while (fp == mp or fp in used) and tries <= 2 * len(top):
                fp = rng.randrange(len(top))
                tries += 1
            if fp == mp or fp in used:
                break        # pool exhausted (single-member pools)
            used.add(mp)
            used.add(fp)
            mother = top[mp]
            father = top[fp]
            # son: father's peaks, mother's fill; daughter: the mirror image
            children.append(_peak_child(mother[2], father[2], segs[fp],
                                        preds, succ, n))
            children.append(_peak_child(father[2], mother[2], segs[mp],
                                        preds, succ, n))
        return children

    # ---- phase 1: global GA (evolution_first + iteration_time_1 rounds) ---
    total_rounds = max(1, (1 + it1) + it2)
    for generation in range(1 + it1):
        progress.advance(generation, total_rounds)
        thr = 0.75 + rng.randrange(16) / 100.0    # peak_judge ∈ [0.75, 0.91)
        children = breed(indivs, pop_size, pop_size // 2, thr)
        for c in children:
            swap_mutation(c, preds, mpro, rng)
        kids = [fbi(c) for c in children]
        merged = indivs + kids
        merged.sort(key=lambda t: t[0])
        indivs = merged[:pop_size]
        consider(indivs[0][0], indivs[0][1])

    # ---- phase 2 (the_two_phase): elite neighbourhood search ---------------
    elite = indivs[0][2]
    # C++ pro_num = 1 - 20/num (negative for n<20 → always random, kept).
    # The C++ flips this coin once per neighbour (whole clones or whole
    # restarts); the per-activity flip the code intends is used here.
    follow_p = 1.0 - 20.0 / n
    pop2 = [fbi(_biased_order(rng, preds, succ, n, lft, elite, follow_p))
            for _ in range(neighbor_size)]
    pop2.sort(key=lambda t: t[0])
    consider(pop2[0][0], pop2[0][1])
    pairs = max(0, (pop_size - neighbor_size) // 2)
    # The C++ never updates its result after the_two_phase; phase 2 is
    # tracked here too.
    for generation in range(it2):
        progress.advance(1 + it1 + generation, total_rounds)
        thr = 0.75 + rng.randrange(16) / 100.0
        children = breed(pop2, neighbor_size, pairs, thr)
        for c in children:
            swap_mutation(c, preds, mpro, rng)
        kids = [fbi(c) for c in children]
        merged = pop2 + kids
        merged.sort(key=lambda t: t[0])
        pop2 = merged[:pop_size]
        if pop2:
            consider(pop2[0][0], pop2[0][1])

    return {'makespan': best_mk, 'starts': best_st}
