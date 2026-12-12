# -*- coding: utf-8 -*-
"""Ours · 峰值进化算法（Population）——engine/legacy/Population.cpp 的纯 Python 移植。

搜索策略（与 C++ 保持一致）：
1. 无资源前向遍历得 EST 与关键路径 CP，以 CP 为截止期逆推 LFT/LST，按“后悔有偏
   LFT”（a=1）采样生成初始左种群，串行 SGS 正向解码后把每个基因改写成与该调度
   对应的右对齐次序（decode_forward 第二阶段）。
2. 左右双种群交替进化（每轮迭代）：左种群先识别“峰值”——平均资源占用率超过随机
   阈值 0.75~0.90 的连续时段，记录时段内活动集合与峰值大小；每个父代生成 child_num
   个孩子：50% 峰值交叉（在峰值段边界按峰值大小择优切换父代基因段）、50% 随机交叉
   （每步掷币跟随某一父代次序）；孩子经三类突变（按 mutation_pr 的邻位交换、
   mutation_num 轮“随机对交换 + 区间随机移动”）后逆向（右对齐）解码，优于目标个体
   才替换右种群（update_right）；右种群再对称地正向解码更新左种群（update_left）。
3. 迭代 iteration_num 轮，取双种群历史最优调度。
4. search_time>0 时进入 CP-SAT 精确搜索阶段：以当前最优为截止期收紧 [EST,LST]
   变量域，峰值活动优先入模，限时求解并回代。

对 C++ 已知隐患的修正均为有意偏离（行内注释逐条标明，搜索策略本身不变）：定长数组
（N=122、时间维 1000、资源维 10、个体维 800、峰值 [100][120]）改为动态结构；
max_duration 未初始化累加、波次循环复用脏 v1、pair-swap 突变 flag2 恒 false（死代码）、
CP-SAT 结果错位映射与硬编码 4 个资源约束、精确搜索复用过期峰值数组等均已修复。
所有随机数只取自传入的 rng（C++ 用全局 rand()，分布保持等价，逐值不可对齐）。
"""

from rcpsp.engine.sgs import successors_of, topological_order
from rcpsp import progress

_INF = float('inf')


def _serial_decode(order, n, r, caps, durs, preds0l, demands, js_active, horizon):
    """串行 SGS：按 order 依次把活动安排到“不早于前驱完工的最早资源可行”时刻。

    与 rcpsp.engine.sgs.serial_sgs_decode 的结果完全一致（最早可行位置唯一）：冲突
    跳步取窗口内该资源的最后一个冲突（比 C++ 的“首个冲突 +1”步长更大），任何跳
    步都不会越过可行位置，故最终落点与 C++ 逐次重扫完全相同；仅为性能改用按资源
    的平坦列表 + 切片快速判定。preds0l 为 0 基前驱表；返回 starts 列表。
    """
    rem = [[c] * horizon for c in caps]
    starts = [0] * n
    for act in order:
        bound = 0
        for q in preds0l[act]:
            v = starts[q] + durs[q]
            if v > bound:
                bound = v
        d = durs[act]
        s = bound
        if d:
            dem = demands[act]
            pairs = [(rem[j], dem[j]) for j in js_active[act]]
            while True:
                ok = True
                for row, dj in pairs:
                    seg = row[s:s + d]
                    if min(seg) < dj:
                        i = d - 1
                        while seg[i] >= dj:
                            i -= 1
                        s += i + 1          # 跳过该资源在本窗口内的全部冲突
                        ok = False
                        break
                if ok:
                    break
            for row, dj in pairs:
                e = s + d
                row[s:e] = [v - dj for v in row[s:e]]
        starts[act] = s
    return starts


def ours(project, params, rng):
    """Ours 峰值进化算法入口：返回 {'makespan': int, 'starts': [n 个 int]}。"""
    params = params or {}
    n = project['n']
    r = project['r']
    caps = project['capacities']
    durs = project['durations']
    preds1 = project['predecessors']
    demands = project['demands']
    pop_size = int(params.get('pop_size', 40))
    iteration_num = int(params.get('iteration_num', 25))
    mutation_pr = float(params.get('mutation_pr', 0.05))
    mutation_num = int(params.get('mutation_num', 3))
    child_num = int(params.get('child_num', 2))
    search_time = float(params.get('search_time', 0))
    if pop_size < 1:
        pop_size = 1
    if child_num < 1:
        child_num = 1
    if mutation_num < 0:
        mutation_num = 0
    if iteration_num < 0:
        iteration_num = 0

    succ = successors_of(project)                          # 0 基后继表
    preds0l = [[p - 1 for p in row] for row in preds1]     # 0 基前驱表（迭代用）
    preds0 = [set(row) for row in preds0l]                 # 0 基前驱集合（O(1) 查询）
    preds_count = [len(row) for row in preds1]
    js_active = [[j for j in range(r) if demands[i][j]] for i in range(n)]
    # 修正：C++ 的 max_duration 是未初始化成员直接累加（脏值锚点），这里取精确工期总和
    horizon = sum(durs)
    if horizon < 1:
        horizon = 1
    # 逆向解码 = 镜像时间上的正向串行 SGS（前驱约束整体取反，即后继表充当前驱表），
    # 与 C++ 的左移逆向贪心等价（两者都取“不迟于锚点的最晚可行位置”）

    topo = topological_order(project)
    est = [0] * n
    for i in topo:
        e = 0
        for p in preds1[i]:
            v = est[p - 1] + durs[p - 1]
            if v > e:
                e = v
        est[i] = e
    critical = est[0]          # 虚拟终点(0 号)的最早开始 = 无资源关键路径长度

    lft = [0] * n
    lst = [0] * n

    def compute_lst(deadline):
        # 修正：C++ 的波次循环复用了前向遍历残留的 v1（共享脏状态），可能读到未初始化
        # 的 LST；这里按逆拓扑序干净计算 LFT[i]=min(截止期, 各后继 LST)，LST=LFT-工期
        for i in reversed(topo):
            v = deadline
            for s2 in succ[i]:
                if lst[s2] < v:
                    v = lst[s2]
            lft[i] = v
            lst[i] = v - durs[i]

    compute_lst(critical)      # 初始化用：截止期 = 关键路径（对应 C++ caculate_LFT）

    # ── 解码 ────────────────────────────────────────────────────────────────────
    def forward_decode(code):
        starts = _serial_decode(code, n, r, caps, durs, preds0l, demands, js_active, horizon)
        # 修正：C++ 记录最大“开始”时刻（域约定下等于汇点开始 = 最大结束），这里直接
        # 取 max(start+duration)，语义相同且更稳健
        mk = 0
        for i in range(n):
            v = starts[i] + durs[i]
            if v > mk:
                mk = v
        # 基因改写（C++ decode_forward 第二阶段）：从无未排后继者中反复取“完成时间
        # 最大（并列取大编号）”倒序填入——右对齐次序
        rem = [len(s) for s in succ]
        pool = [i for i in range(n) if rem[i] == 0]
        gene = [0] * n
        pos = n - 1
        while pos >= 0:
            pick = -1
            bv = -1
            for a in pool:
                v = starts[a] + durs[a]
                if v > bv:
                    bv = v
                    pick = a
                elif v == bv and a > pick:
                    pick = a
            gene[pos] = pick
            pos -= 1
            pool.remove(pick)
            for q in preds0l[pick]:
                rem[q] -= 1
                if rem[q] == 0:
                    pool.append(q)
        return gene, starts, mk

    def backward_decode(code):
        # 等价于 C++ decode_backward：镜像正向 SGS + 时间反演 w = T - s' - 工期，
        # 再整体平移使最早活动从 0 开始（C++ 用 start[n-1]；域约定下两者相等，
        # 唯一虚拟起点是一切实活动的传递前驱，取 min 更稳健）
        sp = _serial_decode(code[::-1], n, r, caps, durs, succ, demands, js_active, horizon)
        w = [horizon - sp[i] - durs[i] for i in range(n)]
        shift = min(w)
        starts = [x - shift for x in w]
        # 修正：C++ 直接取汇点开始时刻为工期，这里取 max(start+duration)（域约定下相同）
        mk = 0
        for i in range(n):
            v = starts[i] + durs[i]
            if v > mk:
                mk = v
        # 基因改写（C++ decode_backward 第二阶段）：从无未排前驱者中反复取“开始时间
        # 最小（并列取小编号）”——可正向调度的活动列
        rem = list(preds_count)
        pool = [i for i in range(n) if rem[i] == 0]
        gene = []
        while len(gene) < n:
            pick = -1
            bv = 1 << 30
            for a in pool:
                v = starts[a]
                if v < bv:
                    bv = v
                    pick = a
                elif v == bv and a < pick:
                    pick = a
            gene.append(pick)
            pool.remove(pick)
            for s2 in succ[pick]:
                rem[s2] -= 1
                if rem[s2] == 0:
                    pool.append(s2)
        return gene, starts, mk

    # ── 初始种群（后悔有偏 LFT 采样，a=1）──────────────────────────────────────
    def biased_order():
        rem = list(preds_count)
        pool = [i for i in range(n) if rem[i] == 0]
        gene = []
        while len(gene) < n:
            if len(pool) == 1:
                pick = pool[0]
            else:
                mx = 0
                for a in pool:
                    if lft[a] > mx:
                        mx = lft[a]
                weights = [mx - lft[a] + 1 for a in pool]
                total = sum(weights)
                pro = rng.randrange(total)
                acc = 0
                pick = pool[-1]
                for a, w in zip(pool, weights):
                    acc += w
                    if pro < acc:
                        pick = a
                        break
            gene.append(pick)
            pool.remove(pick)
            for s2 in succ[pick]:
                rem[s2] -= 1
                if rem[s2] == 0:
                    pool.append(s2)
        return gene

    # ── 峰值识别 ────────────────────────────────────────────────────────────────
    def finalize_peak(peaks, values, cur, cur_set, peak_value, assigned):
        # 与上一峰重叠且当前峰值更大则替换，否则追加；峰值数组改用动态列表
        # （修正 C++ peak_array[100][120] 的越界隐患）
        overlap = False
        if peaks:
            for a in peaks[-1]:
                if a in cur_set:
                    overlap = True
                    break
        if overlap and values[-1] < peak_value:
            assigned.difference_update(peaks[-1])
            peaks[-1] = list(cur)
            values[-1] = peak_value
        else:
            peaks.append(list(cur))
            values.append(peak_value)
        assigned.update(cur_set)

    def peak_caculate(codes, starts_list, mks):
        # 阈值 ∈ [0.75, 0.90)：单位时间“各资源占用率均值”超过阈值视为峰
        # （C++ 用剩余量换算 1-均值，代数等价）
        threshold = rng.randrange(15) / 100.0 + 0.75
        all_peaks = []
        all_values = []
        for k in range(len(codes)):
            mk = mks[k]
            peaks = []
            values = []
            if mk > 0:
                starts = starts_list[k]
                used = [[0] * mk for _ in range(r)]
                for i in range(n):
                    d = durs[i]
                    if d:
                        s = starts[i]
                        dem = demands[i]
                        e = s + d
                        for j in js_active[i]:
                            dj = dem[j]
                            row = used[j]
                            row[s:e] = [v + dj for v in row[s:e]]
                ratio = [0.0] * mk
                for t in range(mk):
                    tot = 0.0
                    for j in range(r):
                        tot += used[j][t] / caps[j]
                    ratio[t] = tot / r
                # C++ 只扫基因位置 1..n-2（真实活动）收集峰值活动，按基因序入列
                code = codes[k]
                active = [[] for _ in range(mk)]
                for p2 in range(1, n - 1):
                    a = code[p2]
                    d = durs[a]
                    if d:
                        s = starts[a]
                        for t in range(s, s + d):
                            active[t].append(a)
                assigned = set()
                cur = []
                cur_set = set()
                in_peak = False
                peak_value = 0.0
                for t in range(mk):
                    u = ratio[t]
                    if u > threshold:
                        if in_peak:
                            if u > peak_value:
                                peak_value = u
                        else:
                            in_peak = True
                            peak_value = u
                        for a in active[t]:
                            if a not in assigned and a not in cur_set:
                                cur.append(a)
                                cur_set.add(a)
                    elif u < threshold:
                        if in_peak:
                            in_peak = False
                            finalize_peak(peaks, values, cur, cur_set, peak_value, assigned)
                            cur = []
                            cur_set = set()
                        else:
                            continue          # C++ else 分支：跳过末尾收尾检查
                    else:
                        continue              # 占用率恰等于阈值（浮点边角）：原样跳过
                    if cur and t == mk - 1:
                        finalize_peak(peaks, values, cur, cur_set, peak_value, assigned)
                        cur = []
                        cur_set = set()
            all_peaks.append(peaks)
            all_values.append(values)
        return all_peaks, all_values

    # ── 交叉 ────────────────────────────────────────────────────────────────────
    def peak_cross(father, mother, src_codes, src_mks, peaks, peak_values):
        f_peaks = peaks[father]
        m_peaks = peaks[mother]
        if not f_peaks and not m_peaks:
            # 双亲均无峰：整体克隆较优者（C++ 并列时取母代）
            choose = father if src_mks[father] < src_mks[mother] else mother
            return list(src_codes[choose])
        gene_f = src_codes[father]
        gene_m = src_codes[mother]
        pos_f = [0] * n
        for idx, a in enumerate(gene_f):
            pos_f[a] = idx
        pos_m = [0] * n
        for idx, a in enumerate(gene_m):
            pos_m[a] = idx
        rem = list(preds_count)
        pool = [i for i in range(n) if rem[i] == 0]
        scheduled = [False] * n
        child = [0] * n
        start_index = 0
        peak_f_loc = 0
        peak_m_loc = 0
        choose = father
        peak_index = -1
        while start_index < n:
            if start_index > peak_index:
                # 越过当前峰值段边界：先推进双亲的峰索引（跳过已进入孩子的峰）
                while peak_f_loc < len(f_peaks) and any(scheduled[a] for a in f_peaks[peak_f_loc]):
                    peak_f_loc += 1
                while peak_m_loc < len(m_peaks) and any(scheduled[a] for a in m_peaks[peak_m_loc]):
                    peak_m_loc += 1
                if peak_f_loc < len(f_peaks) and peak_m_loc < len(m_peaks):
                    # 取峰值较大一方的基因段（C++ 并列取父代）
                    if peak_values[father][peak_f_loc] >= peak_values[mother][peak_m_loc]:
                        choose = father
                    else:
                        choose = mother
                elif peak_f_loc < len(f_peaks):
                    choose = father
                elif peak_m_loc < len(m_peaks):
                    choose = mother
                else:
                    choose = father if src_mks[father] <= src_mks[mother] else mother
                    peak_index = n - 1
                # 峰值段延伸到“峰内末位活动”在所选父代基因中的最大位置
                if choose == father and peak_f_loc < len(f_peaks):
                    seg = f_peaks[peak_f_loc]
                    if seg:
                        # 修正：C++ 对空峰取 [-1] 属未定义行为，这里安全跳过
                        peak_index = pos_f[seg[-1]]
                elif choose == mother and peak_m_loc < len(m_peaks):
                    seg = m_peaks[peak_m_loc]
                    if seg:
                        peak_index = pos_m[seg[-1]]
            if len(pool) == 1:
                pick = pool[0]
            elif pool:
                # 取“在所选父代基因次序中最早出现”的可行活动（与 C++ 逐位扫描等价）
                pos = pos_f if choose == father else pos_m
                bestp = n
                pick = pool[0]
                for a in pool:
                    p = pos[a]
                    if p < bestp:
                        bestp = p
                        pick = a
            else:
                # 防御（合法输入不可达；C++ 此处死循环）：克隆较优父代保证基因完整
                choose = father if src_mks[father] <= src_mks[mother] else mother
                return list(src_codes[choose])
            child[start_index] = pick
            start_index += 1
            scheduled[pick] = True
            pool.remove(pick)
            for s2 in succ[pick]:
                rem[s2] -= 1
                if rem[s2] == 0:
                    pool.append(s2)
        return child

    def random_cross(father, mother, src_codes, src_mks):
        gene_f = src_codes[father]
        gene_m = src_codes[mother]
        pos_f = [0] * n
        for idx, a in enumerate(gene_f):
            pos_f[a] = idx
        pos_m = [0] * n
        for idx, a in enumerate(gene_m):
            pos_m[a] = idx
        rem = list(preds_count)
        pool = [i for i in range(n) if rem[i] == 0]
        child = [0] * n
        for step in range(n):
            if len(pool) == 1:
                pick = pool[0]
            elif pool:
                # 每步掷币，取所选父代次序中最早的可行活动
                pos = pos_f if rng.getrandbits(1) else pos_m
                bestp = n
                pick = pool[0]
                for a in pool:
                    p = pos[a]
                    if p < bestp:
                        bestp = p
                        pick = a
            else:
                choose = father if src_mks[father] <= src_mks[mother] else mother
                return list(src_codes[choose])
            child[step] = pick
            pool.remove(pick)
            for s2 in succ[pick]:
                rem[s2] -= 1
                if rem[s2] == 0:
                    pool.append(s2)
        return child

    # ── 突变 ────────────────────────────────────────────────────────────────────
    def mutate_adjacent(child):
        # C++：位置 1..n-2，先按概率掷骰，再检查“前者不是后者的前驱”才交换
        for j in range(1, n - 1):
            if rng.random() < mutation_pr:
                if child[j] not in preds0[child[j + 1]]:
                    child[j], child[j + 1] = child[j + 1], child[j]

    def mutate_pair_swap(child):
        if n < 4:
            return
        i1 = rng.randrange(n - 2) + 1
        i2 = rng.randrange(n - 2) + 1
        while i1 == i2:
            i1 = rng.randrange(n - 2) + 1
            i2 = rng.randrange(n - 2) + 1
        if i1 > i2:
            i1, i2 = i2, i1
        posc = [0] * n
        for idx, a in enumerate(child):
            posc[a] = idx
        a1 = child[i1]
        a2 = child[i2]
        # 条件一：a2 的前驱全部位于 i1 之前；条件二：中间活动都不以 a1 为前驱。
        # 修正：C++ 把 flag2 初始化为 false，使该交换永不触发（死代码）；按注释
        # 意图改为真，让“随机对交换”突变真正生效
        ok = all(posc[p] < i1 for p in preds0[a2])
        if ok:
            for s2 in succ[a1]:
                if i1 < posc[s2] < i2:
                    ok = False
                    break
        if ok:
            child[i1], child[i2] = child[i2], child[i1]

    def mutate_move(child):
        if n < 4:
            return
        ri = rng.randrange(n - 2) + 1
        act = child[ri]
        low = 0
        for m in range(ri - 1, -1, -1):
            if child[m] in preds0[act]:
                low = m
                break
        high = n - 1
        for m in range(ri + 1, n):
            if act in preds0[child[m]]:
                high = m
                break
        span = high - low - 1
        if span >= 2:          # C++：high-low==2 时唯一合法位置就是原地，不移动
            mi = low + 1 + rng.randrange(span)
            while mi == ri:
                mi = low + 1 + rng.randrange(span)
            child.pop(ri)
            child.insert(mi, act)

    # ── 进化 ────────────────────────────────────────────────────────────────────
    def evolution(src_codes, src_starts, src_mks, peaks, peak_values,
                  backward, dst_codes, dst_starts, dst_mks):
        for k in range(pop_size):
            child_codes = []
            for _ci in range(child_num):
                # 父代一方固定为 k，另一方取两个随机个体中较优者，角色随机分配
                one = rng.randrange(pop_size)
                two = rng.randrange(pop_size)
                index_second = two if src_mks[one] > src_mks[two] else one
                if rng.getrandbits(1):
                    father, mother = k, index_second
                else:
                    father, mother = index_second, k
                if rng.getrandbits(1):
                    child_codes.append(peak_cross(father, mother, src_codes, src_mks,
                                                  peaks, peak_values))
                else:
                    child_codes.append(random_cross(father, mother, src_codes, src_mks))
            for child in child_codes:
                mutate_adjacent(child)
            for _round in range(mutation_num):
                for child in child_codes:
                    mutate_pair_swap(child)
                for child in child_codes:
                    mutate_move(child)
            if backward:
                results = [backward_decode(c) for c in child_codes]
            else:
                results = [forward_decode(c) for c in child_codes]
            best_ci = 0
            child_best = results[0][2]
            for ci in range(1, child_num):
                if results[ci][2] < child_best:
                    child_best = results[ci][2]
                    best_ci = ci
            # 仅当最优孩子优于目标个体才整组替换（右种群初始 INT_MAX 必被替换）；
            # 资源档案按需重算，不再维护 C++ 的共享三维数组（消除脏状态）
            if dst_mks[k] > child_best:
                dst_codes[k] = results[best_ci][0]
                dst_starts[k] = results[best_ci][1]
                dst_mks[k] = child_best

    # ── 合法性自检（输出前兜底，绝不返回非法调度）──────────────────────────────
    def legal(starts, mk):
        if starts is None or len(starts) != n:
            return False
        if starts[n - 1] != 0 or any(s < 0 for s in starts):
            return False
        ends = [starts[i] + durs[i] for i in range(n)]
        if mk != max(ends):
            return False
        for i in range(n):
            for p in preds1[i]:
                if starts[i] < ends[p - 1]:
                    return False
        span = mk if mk > 0 else 1
        for j in range(r):
            prof = [0] * span
            for i in range(n):
                d = durs[i]
                if d:
                    dj = demands[i][j]
                    if dj:
                        s = starts[i]
                        for t in range(s, s + d):
                            prof[t] += dj
            for v in prof:
                if v > caps[j]:
                    return False
        return True

    # ═════════ 主流程（对应 C++ Population::run）══════════
    init_pop = [forward_decode(biased_order()) for _ in range(pop_size)]
    lcodes = [t[0] for t in init_pop]
    lstarts = [t[1] for t in init_pop]
    lmks = [t[2] for t in init_pop]
    rcodes = [None] * pop_size
    rstarts = [None] * pop_size
    rmks = [_INF] * pop_size    # C++：population_rdecode[i][N] = INT_MAX

    # 修正：C++ 在 iteration_num==0 时返回 INT_MAX/空数组；这里从初始左种群播种
    # 最优值，保证任意参数下都返回合法调度（迭代≥1 时与 C++ 的结果一致）
    best_left = 0
    for i in range(1, pop_size):
        if lmks[i] < lmks[best_left]:
            best_left = i
    best_mk = lmks[best_left]
    best_starts = lstarts[best_left]
    direction = True
    best_right = 0

    for _it in range(iteration_num):
        progress.advance(_it + 1, iteration_num)
        # update_right：左种群峰值 → 交叉/突变 → 逆向解码 → 更新右种群
        lpeaks, lvals = peak_caculate(lcodes, lstarts, lmks)
        evolution(lcodes, lstarts, lmks, lpeaks, lvals, True, rcodes, rstarts, rmks)
        # update_left：右种群峰值 → 交叉/突变 → 正向解码 → 更新左种群
        rpeaks, rvals = peak_caculate(rcodes, rstarts, rmks)
        evolution(rcodes, rstarts, rmks, rpeaks, rvals, False, lcodes, lstarts, lmks)
        # update_index + 全局最优维护
        best_left = 0
        for i in range(1, pop_size):
            if lmks[i] < lmks[best_left]:
                best_left = i
        best_right = 0
        for i in range(1, pop_size):
            if rmks[i] < rmks[best_right]:
                best_right = i
        left_mk = lmks[best_left]
        right_mk = rmks[best_right]
        m = left_mk if left_mk <= right_mk else right_mk
        if best_mk > m:
            best_mk = m
            if left_mk <= right_mk:
                direction = True
                best_starts = lstarts[best_left]
            else:
                direction = False
                best_starts = rstarts[best_right]

    # ── CP-SAT 精确搜索阶段（search_time>0 时才导入 ortools）────────────────────
    if search_time > 0:
        try:
            from ortools.sat.python import cp_model
        except ImportError:
            raise RuntimeError('OR-Tools 未安装，无法执行精确搜索阶段')
        compute_lst(best_mk)    # C++ caculate_LST：截止期 = 当前最优工期
        if direction:
            wcodes, wstarts, wmks, widx = lcodes, lstarts, lmks, best_left
        else:
            wcodes, wstarts, wmks, widx = rcodes, rstarts, rmks, best_right
        # 修正：C++ 复用上一轮迭代遗留的 peak 数组（与已进化种群不一致的共享脏
        # 状态），这里对获胜侧最优个体重新识别峰值
        wpeaks, _wvals = peak_caculate([wcodes[widx]], [wstarts[widx]], [wmks[widx]])
        flat = []
        seen = set()
        for grp in wpeaks[0]:
            for a in grp:
                if a != 0 and a not in seen:
                    seen.add(a)
                    flat.append(a)
        # 变量创建次序与 C++ 一致：汇点、峰值活动优先、其余活动（影响求解次序）
        order = [0] + flat + [a for a in range(1, n) if a not in seen]
        if all(est[a] <= lst[a] for a in range(n)):
            model = cp_model.CpModel()
            svars = [None] * n
            svars[0] = model.NewIntVar(0, best_mk, 'start_0')   # C++：汇点域 [0,UB]
            for a in order[1:]:
                svars[a] = model.NewIntVar(est[a], lst[a], 'start_%d' % a)
            # 输出契约要求虚拟起点 0 时刻开始；C++ 缺此约束（其解可能整体右移）
            model.Add(svars[n - 1] == 0)
            ivars = [None] * n
            for a in order:
                ivars[a] = model.NewIntervalVar(svars[a], durs[a],
                                                svars[a] + durs[a], 'iv_%d' % a)
            for i in range(n):
                for p in preds1[i]:
                    model.Add(svars[i] >= svars[p - 1] + durs[p - 1])
            # 修正：C++ 硬编码 4 个 AddCumulative（r<4 读越界、r>4 漏资源约束），
            # 这里按实际资源数 r 建模
            for j in range(r):
                model.AddCumulative([ivars[a] for a in order],
                                    [demands[a][j] for a in order], caps[j])
            model.Minimize(svars[0] + durs[0])   # 目标 = 虚拟终点结束时刻 = 工期
            solver = cp_model.CpSolver()
            solver.parameters.max_time_in_seconds = search_time
            status = solver.Solve(model)
            if status in (cp_model.OPTIMAL, cp_model.FEASIBLE):
                # 修正：C++ 回代时错位映射 solution（丢弃下标 1 并整体前移），
                # 这里按变量正确取值；求不出解则保留 GA 结果（对应 C++ 返回 UB）
                starts = [solver.Value(svars[a]) for a in range(n)]
                mk = 0
                for i in range(n):
                    v = starts[i] + durs[i]
                    if v > mk:
                        mk = v
                if legal(starts, mk):
                    best_mk = mk
                    best_starts = starts

    if not legal(best_starts, best_mk):
        # 防御兜底（构造性解码保证合法，正常不可达）：退回普通串行调度
        best_starts = _serial_decode(topological_order(project), n, r, caps, durs,
                                     preds0l, demands, js_active, horizon)
        best_mk = 0
        for i in range(n):
            v = best_starts[i] + durs[i]
            if v > best_mk:
                best_mk = v
    return {'makespan': int(best_mk), 'starts': [int(x) for x in best_starts]}
