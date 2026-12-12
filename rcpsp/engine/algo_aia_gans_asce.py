"""Phase-3 legacy solvers AIA / GANS / ASCE, translated from C++ to pure Python.

Source of record: engine/legacy/AIA.{h,cpp}, GANS.{h,cpp}, ASCE.{h,cpp}.

Search strategies kept from the originals:

- aia  (AIA.cpp): artificial immune algorithm — fitness-proportional cloning
  (smaller makespan -> more clones), single-position insertion hypermutation
  ("one_change"), adjacent-swap hypermutation plus a forward-backward
  improvement pass ("two_change"), replacement of the worst individuals by
  the best clones.
- gans (GANS.cpp): GA whose genes are start-time vectors plus three extra
  genes (X = block index, Y = improvement size, Z = direction).  Crossover
  rebuilds a time-window block of activities around X inside EST/LFT bounds
  — forward from EST (Z=1) or backward from LFT on a +50-shifted timeline
  (Z=0) — then re-decodes the whole project forward; mutation only re-rolls
  X / flips Z; the next generation keeps Nt elites plus roulette survivors.
- asce (ASCE.cpp): GA over activity-list genes with LFT-urgency-biased
  sampling, elite-mother two-point order crossover into the middle 80%,
  random regeneration of the worst 10%, linearly decaying insertion
  mutation, and an FBI (forward-backward improvement) pass each generation.

Deliberate deviations from the C++ (each marked "偏离" at its site): fixed
[1000][500]/[1000][10] member arrays (silent overflows, dirty state shared
across individuals and rounds) -> per-individual records and dynamically
sized timelines; start-time-sorted activity lists produced by a Kahn
topological sort (a plain sort is not guaranteed topological and would make
the following forward decode read stale starts); the backward greedy can
slide windows to negative time (out-of-bounds reads in C++, silent index
wrapping in Python) -> clamped at 0; plus per-algorithm bug fixes listed in
the function bodies.

All randomness is drawn from the caller's rng (same seed -> same result) and
every returned schedule comes from a full serial-SGS decode, so the result
always satisfies domain.validate_result.
"""

from rcpsp.engine.sgs import (
    successors_of, generate_random_priority, topological_order,
)
from rcpsp.engine.ga_framework import two_point_ox, swap_mutation
from rcpsp import progress

import heapq

_BIG = 10 ** 9


# ── shared decoding helpers ──────────────────────────────────────────────────


def _consume(res, t, dur, dem, r):
    """Subtract `dem` from the per-resource timelines over [t, t+dur)."""
    for k in range(r):
        d = dem[k]
        if d:
            rk = res[k]
            rk[t:t + dur] = [v - d for v in rk[t:t + dur]]


def _earliest_start(res, bound, dur, dem, r):
    """Earliest t >= bound whose window [t, t+dur) fits the timelines.

    Mirrors the legacy forward delay loop: on a conflicting time unit the
    start jumps past it and the scan restarts (both variants converge to the
    earliest feasible start, which is what sgs.serial_sgs_decode computes).
    """
    if dur == 0:
        return bound
    t = bound
    while True:
        jump = -1
        for k in range(r):
            d = dem[k]
            if d:
                rk = res[k]
                if min(rk[t:t + dur]) < d:
                    for u in range(t, t + dur):
                        if rk[u] < d:
                            if u > jump:
                                jump = u
                            break
        if jump < 0:
            return t
        t = jump + 1


def _latest_start(res, latest, dur, dem, r):
    """Legacy backward greedy (decode_backward / GANS backward placement).

    Start from `latest` and slide the window left until it fits; each
    conflicting unit parks the window's right edge on that unit.
    """
    if dur == 0:
        return latest
    t = latest
    while True:
        if t < 0:
            # 偏离: C++ 会把窗口滑到负下标（越界读；Python 负索引会静默回绕），钳位为 0
            return 0
        conflict = -1
        for k in range(r):
            d = dem[k]
            if d:
                rk = res[k]
                if min(rk[t:t + dur]) < d:
                    for u in range(t, t + dur):
                        if rk[u] < d:
                            conflict = u
                            break
                    if conflict >= 0:
                        break
        if conflict < 0:
            return t
        t = conflict - dur


def _serial_decode(order, project):
    """Serial SGS decode — produces the same schedule as sgs.serial_sgs_decode,
    with one flat timeline per resource and slice scans for speed."""
    n = project['n']
    r = project['r']
    durs = project['durations']
    dems = project['demands']
    preds = project['predecessors']
    caps = project['capacities']
    total = sum(durs)
    # 偏离: C++ 用定长 [1000][10] 时间-资源数组（总工期接近 990 时越界），按实例动态分配
    res = [[caps[k]] * total for k in range(r)]
    starts = [0] * n
    mk = 0
    for act in order:
        bound = 0
        for p in preds[act]:
            f = starts[p - 1] + durs[p - 1]
            if f > bound:
                bound = f
        dur = durs[act]
        dem = dems[act]
        if dur == 0:
            starts[act] = bound
            continue
        t = _earliest_start(res, bound, dur, dem, r)
        starts[act] = t
        if t + dur > mk:
            mk = t + dur
        _consume(res, t, dur, dem, r)
    return mk, starts


def _order_by_keys(keys, project, succs):
    """Topological order that always visits the ready activity with the
    smallest key first (ties -> smaller activity index, like the legacy
    generate_AL scan over its ascending ready list).

    Replaces the C++ "bubble sort by start time": a plain sort is not
    guaranteed topological, and the following forward decode would then
    read stale start values.  偏离（修隐患）: Kahn（最小键优先）保证得到合法拓扑序。
    """
    n = project['n']
    preds = project['predecessors']
    indeg = [len(p) for p in preds]
    heap = [(keys[i], i) for i in range(n) if indeg[i] == 0]
    heapq.heapify(heap)
    order = []
    while heap:
        _, act = heapq.heappop(heap)
        order.append(act)
        for s in succs[act]:
            indeg[s] -= 1
            if indeg[s] == 0:
                heapq.heappush(heap, (keys[s], s))
    return order


def _backward_forward(order, mk, starts, project, succs):
    """FBI back half — legacy decode_backward + decode_forward2/3.

    Schedule the order backwards from the horizon (makespan + 100), rebuild
    an order from the backward start times, decode it forward, keep the
    improvement and re-sort the gene by the new start times.
    """
    n = project['n']
    r = project['r']
    durs = project['durations']
    dems = project['demands']
    caps = project['capacities']
    horizon = mk + 100  # C++ 的时间轴 = 正向工期 + 100
    # 偏离: C++ 定长资源数组在 mk>900 时越界；按 horizon 动态分配
    bres = [[caps[k]] * horizon for k in range(r)]
    bstart = [0] * n
    for act in reversed(order):
        latest = horizon
        for s in succs[act]:
            v = bstart[s] - durs[act]
            if v < latest:
                latest = v
        t = _latest_start(bres, latest, durs[act], dems[act], r)
        bstart[act] = t
        _consume(bres, t, durs[act], dems[act], r)
    order2 = _order_by_keys(bstart, project, succs)
    mk3, st3 = _serial_decode(order2, project)
    if mk3 < mk:
        # decode_forward2 会按新开始时间重排基因；two_change 漏了这步（基因与解码脱节），这里统一补上
        return _order_by_keys(st3, project, succs), mk3, st3
    return order, mk, starts


def _insertion_move(order, pos, preds, succs, rng):
    """Legacy insertion mutation (AIA one_change / ASCE mutation): move
    order[pos] to a random position strictly between its latest predecessor
    and earliest successor.  Returns True when the order changed."""
    n = len(order)
    act = order[pos]
    pos_of = [0] * n
    for i, a in enumerate(order):
        pos_of[a] = i
    left = 0
    for p in preds[act]:
        if pos_of[p - 1] > left:
            left = pos_of[p - 1]
    right = n - 1
    for s in succs[act]:
        if pos_of[s] < right:
            right = pos_of[s]
    if right - left <= 2:
        return False  # 前驱/后继夹死，无可插入位置（C++ 直接 continue）
    target = rng.randint(left + 1, right - 1)
    while target == pos:
        target = rng.randint(left + 1, right - 1)
    order.insert(target, order.pop(pos))
    return True


def _roulette_index(weights, rng):
    """Roulette pick of an index by weight (legacy choose_* functions)."""
    s = sum(weights)
    x = rng.random() * s
    acc = 0.0
    for j, w in enumerate(weights):
        acc += w
        if acc > x:
            return j
    return len(weights) - 1  # 偏离: C++ 兜底返回越界排名（如 4*pop-1），改为最后一个


# ── AIA — artificial immune algorithm (AIA.cpp) ──────────────────────────────


def aia(project, params, rng):
    """AIA: proportional cloning + hypermutation + FBI.

    `iteration_num` keeps the C++ budget semantics: it counts generated
    schedules (one_change adds 1 per mutated clone, two_change 3 per
    FBI-improved clone) and is checked at round boundaries, exactly like
    AIA::run's `current_iteration`.
    """
    pop_size = max(1, params.get('pop_size', 40))
    iteration_num = params.get('iteration_num', 25)
    n = project['n']
    preds = project['predecessors']
    succs = successors_of(project)

    # init_population（随机拓扑序基因）+ first_FBI（正向→反向→再正向改进）
    inds = []
    for _ in range(pop_size):
        order = generate_random_priority(project, rng)
        mk, st = _serial_decode(order, project)
        order, mk, st = _backward_forward(order, mk, st, project, succs)
        inds.append([order, mk, st])
    inds.sort(key=lambda x: x[1])
    best_mk = inds[0][1]
    best_starts = inds[0][2][:]

    # two_change 的邻位交换概率；C++ 为 1-0.1*(iteration_num/100)（整数除法）
    # 偏离: iteration_num ≥ 1000 时该式为负、交换被静默关闭，钳位到下限 0.1
    swap_prob = max(0.1, 1.0 - 0.1 * (iteration_num // 100))

    budget = 0
    while budget < iteration_num:
        progress.advance(min(budget, iteration_num), iteration_num)
        # add_population：按（最差工期 - 自身工期）成比例克隆 —— 免疫克隆选择，越优越多克隆
        worst = inds[-1][1]
        gap = sum(worst - ind[1] for ind in inds)
        clones = []
        for ind in inds:
            if gap > 0:
                num = int((worst - ind[1]) * pop_size / gap)
            else:
                num = 1
            for _ in range(num):
                clones.append([ind[0][:], ind[1], ind[2][:]])
        total = len(clones)

        # one_change：单点插入超变异 + 解码；优于父代则记为已改进（visit）
        improved = [False] * total
        for idx, clone in enumerate(clones):
            if _insertion_move(clone[0], rng.randint(1, n - 2), preds, succs, rng):
                parent_mk = clone[1]
                clone[1], clone[2] = _serial_decode(clone[0], project)
                # 偏离: C++ 边解码边覆盖 population_decode[k][0]，使
                # “max_span < population_decode[k][0]” 永远为假、visit 从不置位；
                # 按注释意图改为与父代（克隆来源）工期比较
                improved[idx] = clone[1] < parent_mk
                budget += 1
            # 移不动的克隆：C++ 直接 continue（不解码、不计数），留给 two_change

        # two_change：对未改进克隆做邻位交换变异 + FBI
        for idx, clone in enumerate(clones):
            if improved[idx]:
                continue
            swap_mutation(clone[0], preds, swap_prob, rng)
            clone[1], clone[2] = _serial_decode(clone[0], project)
            clone[0], clone[1], clone[2] = _backward_forward(
                clone[0], clone[1], clone[2], project, succs)
            budget += 3

        # replace：最差 min(total, pop/10) 个个体 <- 最优的同数个克隆
        # 偏离: C++ 第一分支用 rank_all[k+5] 取克隆（小种群时读到上一轮的脏排名项），
        # 统一改为第二分支的语义（最优 m 个克隆换掉最差 m 个个体）
        m = min(total, pop_size // 10)
        if m > 0:
            clones_sorted = sorted(clones, key=lambda c: c[1])
            for i in range(m):
                c = clones_sorted[i]
                inds[pop_size - 1 - i] = [c[0][:], c[1], c[2][:]]
        inds.sort(key=lambda x: x[1])
        if inds[0][1] < best_mk:
            best_mk = inds[0][1]
            best_starts = inds[0][2][:]

    return {'makespan': best_mk, 'starts': best_starts}


# ── GANS — GA with network-scheduling block crossover (GANS.cpp) ─────────────

_GANS_POP = 40       # C++ 中 pop_size 为 const 40：契约规定 GANS 无 pop_size 参数，照抄该固定值
_GANS_NP = 20        # 每代交叉对数（每对产生 2 个子代）
_GANS_NT = 8         # 精英保留个数
_GANS_I = 10         # 每个子代的重试次数
_GANS_PMUT1 = 0.02   # 重掷 X（块索引）基因的概率
_GANS_PMUT2 = 0.05   # 翻转 Z（方向）基因的概率


def _gans_child(base, block_index, direction, project, rng, succs):
    """GANS crossover core: rebuild one block of activities on `base`'s
    schedule inside EST/LFT windows, then globally re-decode forward.

    Returns (child, schedules_generated); the count mirrors the C++ return
    value 2*(I-it)+ls and feeds the iteration budget.
    """
    n = project['n']
    r = project['r']
    durs = project['durations']
    dems = project['demands']
    caps = project['capacities']
    preds = project['predecessors']
    direction = 1 if direction else 0

    # caculate_set：以 block_index 的开始时间为中心圈时间窗块，容差 b 递增直到凑满配额
    quota = max(1, (n - 2) // 5)
    # 偏离: C++ 只在“追加之后”检查配额等值，(n-2)//5 <= 1（n<12）时永远凑不到而死循环；
    # 改为首元素即计入配额
    starts = base['starts']
    b = 0
    while True:
        cand = [i for i in range(1, n - 1) if i != block_index]
        rng.shuffle(cand)
        block = [block_index]
        if len(block) >= quota:
            break
        for c in cand:
            if (starts[block_index] - durs[c] - b <= starts[c]
                    and starts[c] <= starts[block_index] + durs[block_index] + b):
                # 偏离: C++ 误推入 random_set[0]（同一活动会重复入块），改为推入被检验的候选
                block.append(c)
                if len(block) == quota:
                    break
        if len(block) == quota:
            break
        b += 1
    block_set = set(block)

    # 反向分支把非块活动整体右移 50 再计算时间窗（“全局右移再左移”）
    shift = 0 if direction else 50
    base_st = [starts[i] + shift for i in range(n)]

    # caculate_Bound：随机拓扑序过滤出块内处理顺序；前向推 EST，反向推 LFT
    full = generate_random_priority(project, rng)
    border = [a for a in full if a in block_set]
    work = base_st[:]
    for a in border:
        e = 0
        for p in preds[a]:
            v = work[p - 1] + durs[p - 1]
            if v > e:
                e = v
        work[a] = e
    end = [base_st[i] + durs[i] for i in range(n)]
    for a in reversed(border):
        v = _BIG
        for s in succs[a]:
            w = end[s] - durs[s]
            if w < v:
                v = w
        end[a] = v
    est = {a: work[a] for a in border}
    lft = {a: end[a] for a in border}

    # 块资源轮廓：全容量减去非块活动在（可能 +50 平移过的）固定开始时间上的占用
    horizon = 2 * (sum(durs)) + 120
    # 偏离: C++ [1000][10] 定长数组装不下 +50 平移后的时间轴与搜索余量；动态放宽
    prof = [[caps[k]] * horizon for k in range(r)]
    for i in range(n):
        if i not in block_set:
            _consume(prof, base_st[i], durs[i], dems[i], r)

    it = _GANS_I
    ls = 0
    while it > 0:
        res = [row[:] for row in prof]
        # generate_sub_list：随机全拓扑序过滤出块内顺序
        sub = [a for a in generate_random_priority(project, rng) if a in block_set]
        ok = True
        placed = {}
        if direction:
            for a in sub:  # 子调度向前：从 EST 起向右找最早可行位
                t = _earliest_start(res, est[a], durs[a], dems[a], r)
                if t > lft[a] - durs[a]:
                    ok = False
                    break
                placed[a] = t
                _consume(res, t, durs[a], dems[a], r)
        else:
            for a in reversed(sub):  # 子调度向后：从 LFT 起向左找最晚可行位
                t = _latest_start(res, lft[a] - durs[a], durs[a], dems[a], r)
                if t < est[a]:
                    ok = False
                    break
                placed[a] = t
                _consume(res, t, durs[a], dems[a], r)
        if ok:
            # generate_AL：按（块内新排 + 非块固定）开始时间生成拓扑序，全局正向重解码
            mix = base_st[:]
            for a, t in placed.items():
                mix[a] = t
            al = _order_by_keys(mix, project, succs)
            mk_new, st_new = _serial_decode(al, project)
            if mk_new < base['mk']:
                it -= 1
                return ({'starts': st_new, 'mk': mk_new, 'x': block_index,
                         'y': base['mk'] - mk_new, 'z': direction},
                        2 * (_GANS_I - it) + ls)
            it -= 1
        else:
            ls += 1
            if ls == 100:  # C++ 的窗口越界重试上限
                break
    return ({'starts': base['starts'][:], 'mk': base['mk'], 'x': block_index,
             'y': 0, 'z': direction},
            2 * (_GANS_I - it) + ls)


def gans(project, params, rng):
    """GANS: schedule-encoded GA with block crossover.

    `iteration_num` keeps the C++ budget semantics ("调度生成次数"): each
    child reports how many schedules it generated (2 per completed attempt
    plus 1 per window violation), and the budget is checked at generation
    boundaries like GANS::run's `while (iteration < iteration_num)`.
    """
    iteration_num = params.get('iteration_num', 25)
    n = project['n']
    succs = successors_of(project)

    # init_population：随机拓扑序 -> 串行解码 -> 个体 = (开始时间向量, 工期, X/Y/Z 基因)
    population = []
    for _ in range(_GANS_POP):
        order = generate_random_priority(project, rng)
        mk, st = _serial_decode(order, project)
        population.append({'starts': st, 'mk': mk, 'x': rng.randint(1, n - 2),
                           'y': 0, 'z': rng.randint(0, 1)})
    best_mk = min(p['mk'] for p in population)
    best_starts = next(p['starts'][:] for p in population if p['mk'] == best_mk)

    iteration = 0
    # 偏离: C++ init 后即 iteration += pop_size，令 iteration_num <= 40 时一次进化都不做
    # （result 保持 INT_MAX 脏值）；这里初始种群不计入预算，预算仍按 C++ 的
    # “生成调度数”语义在每代结束时检查（代内允许超出，与 C++ 的边界检查一致）
    while iteration < iteration_num:
        progress.advance(min(iteration, iteration_num), iteration_num)
        children = []
        for _ in range(_GANS_NP):
            # 父亲按 1/工期 轮盘选取（越优越可能被选）
            father = population[_roulette_index([1.0 / p['mk'] for p in population], rng)]
            # 母亲按 Y+1 轮盘选取（改进幅度大者优先）
            # 偏离: C++ 分母用 sum(Y)（首轮全 0 -> 除零/NaN），改为 sum(Y+1)
            mother = population[_roulette_index([p['y'] + 1 for p in population], rng)]
            # fa 块：调度取自父亲，块索引/方向基因取自母亲；mo 块对称
            child, cnt = _gans_child(father, mother['x'], mother['z'], project, rng, succs)
            children.append(child)
            iteration += cnt
            child, cnt = _gans_child(mother, father['x'], father['z'], project, rng, succs)
            children.append(child)
            iteration += cnt
        # mutation：只重掷子代的 X（块索引）或翻转 Z（方向）基因
        for c in children:
            if rng.random() < _GANS_PMUT1:
                c['x'] = rng.randint(1, n - 2)
                if rng.random() < _GANS_PMUT2:
                    c['z'] = 1 - c['z']
        # choose：Nt 个精英直接保留，其余名额从剩余池按 1/工期 轮盘（不放回）补齐
        combined = population + children
        ranked = sorted(range(len(combined)), key=lambda i: combined[i]['mk'])
        new_pop = [combined[i] for i in ranked[:_GANS_NT]]
        pool = [combined[i] for i in ranked[_GANS_NT:]]
        while len(new_pop) < _GANS_POP and pool:
            j = _roulette_index([1.0 / p['mk'] for p in pool], rng)
            new_pop.append(pool.pop(j))
        population = new_pop
        if combined[ranked[0]]['mk'] < best_mk:
            best_mk = combined[ranked[0]]['mk']
            best_starts = combined[ranked[0]]['starts'][:]
    return {'makespan': best_mk, 'starts': best_starts}


# ── ASCE — LFT-biased GA with decaying mutation (ASCE.cpp) ───────────────────


def _lft_biased_order(project, lft, succs, rng):
    """ASCE init_population: among ready activities pick by weight
    (maxLFT - LFT + 1) — the more urgent (smaller LFT), the likelier to be
    scheduled early."""
    n = project['n']
    preds = project['predecessors']
    indeg = [len(p) for p in preds]
    ready = [i for i in range(n) if indeg[i] == 0]
    order = []
    while ready:
        # 偏离: C++ 的 pj 成员数组跨调用累积脏值（从未清零）；改为每步局部计算 maxLFT-LFT
        maxl = max(lft[a] for a in ready)
        act = ready.pop(_roulette_index([maxl - lft[a] + 1 for a in ready], rng))
        order.append(act)
        for s in succs[act]:
            indeg[s] -= 1
            if indeg[s] == 0:
                ready.append(s)
    return order


def _asce_mutate(order, preds, succs, mprob, rng):
    """ASCE mutation: scan positions 1..n-2; at the first position whose draw
    falls below mprob, perform one insertion move and stop."""
    for pos in range(1, len(order) - 1):
        if rng.random() < mprob:
            if _insertion_move(order, pos, preds, succs, rng):
                break


def asce(project, params, rng):
    """ASCE: LFT-biased sampling + elite crossover + decaying mutation + FBI.

    `iteration_num` counts evolution generations (the C++ for-loop over
    current_iteration).
    """
    pop_size = max(1, params.get('pop_size', 40))
    iteration_num = params.get('iteration_num', 25)
    n = project['n']
    preds = project['predecessors']
    succs = successors_of(project)
    durs = project['durations']

    # caculate_LFT：无资源关键路径（最早开始）+ 反向 CPM 求 LFT（截止期 = 关键路径长）
    topo = topological_order(project)
    est = [0] * n
    for a in topo:
        e = 0
        for p in preds[a]:
            v = est[p - 1] + durs[p - 1]
            if v > e:
                e = v
        est[a] = e
    cp = est[0]  # 虚拟终点（活动 0，工期 0）的最早开始 = 关键路径长度
    lft = [0] * n
    # 偏离: C++ 用 BFS 式传播（较晚访问的后继不会再向前驱收紧，LFT 偏松），
    # 改为逆拓扑序上的标准反向 CPM，得到最紧 LFT
    for a in reversed(topo):
        v = cp
        for s in succs[a]:
            w = lft[s] - durs[s]
            if w < v:
                v = w
        lft[a] = v

    # init_population + FBI_first
    inds = []
    for _ in range(pop_size):
        order = _lft_biased_order(project, lft, succs, rng)
        # 偏离: C++ decode_forward1 的资源检查窗口误用资源需求 spend[j] 代替工期
        # duration（需求 != 工期时会产出违反资源约束的调度），已改为按工期检查
        mk, st = _serial_decode(order, project)
        order, mk, st = _backward_forward(order, mk, st, project, succs)
        inds.append([order, mk, st])
    inds.sort(key=lambda x: x[1])
    best_mk = inds[0][1]
    best_starts = inds[0][2][:]

    elite = pop_size // 10
    for gen in range(iteration_num):
        progress.advance(gen + 1, iteration_num)
        # evolution —— 中段个体与随机精英母亲两点交叉（child 写回父位）
        for i in range(elite, pop_size - elite):
            if rng.random() > 0.2:  # C++: number > 0.2 才交叉
                # mother = rank[(rand()%pop_size)/10]：多数情况下即前 10% 精英池
                mother = inds[(rng.randrange(pop_size)) // 10][0]
                # 复用 ga_framework.two_point_ox（child1 即 C++ 的 temp：
                # 母前缀 + 父填充 + 母后缀；交叉点取值范围略有差异，不影响拓扑性）
                child, _ = two_point_ox(mother, inds[i][0], n, rng)
                inds[i][0] = child
        # 最差 10% 重新随机生成
        for i in range(pop_size - elite, pop_size):
            inds[i][0] = generate_random_priority(project, rng)
        # 线性衰减的插入变异（0.1 -> 0）
        mprob = 0.1 * (iteration_num - gen) / iteration_num
        for i in range(elite, pop_size - elite):
            _asce_mutate(inds[i][0], preds, succs, mprob, rng)
        # FBI（decode_forward1 + backward + forward3）作用于非精英的 90%
        for i in range(elite, pop_size):
            mk, st = _serial_decode(inds[i][0], project)
            inds[i][0], inds[i][1], inds[i][2] = _backward_forward(
                inds[i][0], mk, st, project, succs)
        # decode_forward3 结尾对整个种群按工期重新排序
        inds.sort(key=lambda x: x[1])
        if inds[0][1] < best_mk:
            best_mk = inds[0][1]
            best_starts = inds[0][2][:]

    return {'makespan': best_mk, 'starts': best_starts}
