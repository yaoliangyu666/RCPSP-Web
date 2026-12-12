"""Input contract and independent feasibility checks for the legacy solvers."""
import math
import random
import re
from pathlib import Path

# 纯 Python 引擎不再受原 C++ 定长数组（[1000][500] 等）限制，上限按 PSPLIB 最大规格放宽：
# j120 含虚拟节点共 102 个活动，时间轴最长约一千多，这里留足余量。
MAX_ACTIVITIES = 500
MAX_HORIZON = 20000

_PSPLIB_DIR = Path(__file__).resolve().parents[1] / 'examples' / 'psplib'
_PSPLIB_NAME = re.compile(r'^j(30|60|90|120)(\d{1,2})_(\d{1,2})\.sm$', re.I)
_BOUNDS_CACHE = {}


def integer(value, label, low, high):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f"{label}必须是 {low}–{high} 的整数")
    return value


def _finalize(n, r, capacities, durations, predecessors, demands):
    """Shared validation + lower bound for both the custom TXT format and PSPLIB .sm."""
    if not 1 <= sum(durations) <= MAX_HORIZON:
        raise ValueError(f"持续时间总和必须为 1–{MAX_HORIZON}")
    for i in range(n):
        if i + 1 in predecessors[i] or len(set(predecessors[i])) != len(predecessors[i]):
            raise ValueError(f"活动 {i+1} 的前驱重复或包含自身")
        if any(d > c for d, c in zip(demands[i], capacities)):
            raise ValueError(f"活动 {i+1} 的资源需求超过资源容量")
    successors = [[] for _ in range(n)]
    degrees = list(map(len, predecessors))
    for i, preds in enumerate(predecessors):
        for p in preds:
            if not 1 <= p <= n:
                raise ValueError(f"活动 {i+1} 的前驱编号 {p} 超出 1–{n} 范围")
            successors[p - 1].append(i)
    ready = [i for i in range(n) if degrees[i] == 0]
    order = []
    while ready:
        i = ready.pop()
        order.append(i)
        for j in successors[i]:
            degrees[j] -= 1
            if degrees[j] == 0:
                ready.append(j)
    if len(order) != n:
        raise ValueError("前驱关系中存在循环，无法进行项目调度")
    # Original code stores the objective in activity 1's start time.
    if [i for i in range(n) if not predecessors[i]] != [n-1] or [i for i in range(n) if not successors[i]] != [0]:
        raise ValueError("原算法约定：活动 1 为唯一虚拟终点，活动 N 为唯一虚拟起点")
    if durations[0] or durations[-1] or any(demands[0]) or any(demands[-1]):
        raise ValueError("虚拟起点和终点的持续时间、资源需求必须为 0")
    earliest = [0] * n
    for i in order:
        earliest[i] = max((earliest[p-1] + durations[p-1] for p in predecessors[i]), default=0)
    lower = max(earliest[i] + durations[i] for i in range(n))
    for k, cap in enumerate(capacities):
        lower = max(lower, math.ceil(sum(durations[i] * demands[i][k] for i in range(n)) / cap))
    return dict(n=n, r=r, capacities=capacities, durations=durations,
                predecessors=predecessors, demands=demands, lower_bound=lower)


def parse_text(text):
    if not isinstance(text, str) or len(text) > 200_000:
        raise ValueError("数据文本为空或超过 200 KB")
    tokens = text.lstrip('\ufeff').split()
    if not tokens or any(not re.fullmatch(r'-?\d{1,9}', t) for t in tokens):
        raise ValueError("数据文件只能包含整数和空白，请使用原系统的 TXT 格式")
    values = iter(map(int, tokens))
    try:
        r = integer(next(values), "资源种类", 1, 10)
        capacities = [integer(next(values), "资源容量", 1, 10000) for _ in range(r)]
        n = integer(next(values), "活动数量（含虚拟节点）", 4, MAX_ACTIVITIES)
        durations = [integer(next(values), "持续时间", 0, MAX_HORIZON) for _ in range(n)]
        predecessors = []
        for _ in range(n):
            k = integer(next(values), "前驱数量", 0, n - 1)
            predecessors.append([integer(next(values), "前驱编号", 1, n) for _ in range(k)])
        demands = [[integer(next(values), "资源需求", 0, 10000) for _ in range(r)] for _ in range(n)]
    except StopIteration:
        raise ValueError("数据不完整：请检查持续时间、前驱数量和资源需求行") from None
    if next(values, None) is not None:
        raise ValueError("数据末尾有多余数字，请检查活动数与资源种类")
    return _finalize(n, r, capacities, durations, predecessors, demands)


def looks_like_psplib(text):
    return isinstance(text, str) and bool(
        re.search(r'jobs\s*\(incl\.\s*supersource/sink', text.lstrip('\ufeff')[:6000], re.I))


def parse_psplib(text):
    """Parse a PSPLIB `.sm` instance (j30/j60/j90/j120) into the internal project dict.

    PSPLIB numbers activities 1..N with 1 = supersource and N = supersink, and the
    precedence table lists *successors*. The internal convention keeps the same node
    numbering but reverses every edge (activity N = virtual start, activity 1 = virtual
    end), so PSPLIB's successor lists become our predecessor lists verbatim.
    """
    if not looks_like_psplib(text):
        raise ValueError("不是可识别的 PSPLIB .sm 文件（缺少 jobs/horizon 头）")
    n = r = None
    succ = dur = dem = caps = None
    section = None
    for raw in text.lstrip('\ufeff').splitlines():
        line = raw.strip()
        if not line:
            continue
        if line.startswith('*'):
            section = None
            continue
        up = line.upper()
        m = re.search(r'jobs\s*\(incl\.\s*supersource/sink\s*\)\s*:\s*(\d+)', line, re.I)
        if m:
            n = int(m.group(1))
            continue
        m = re.search(r'-\s*renewable\s*:\s*(\d+)', line, re.I)
        if m and r is None:
            r = int(m.group(1))
            continue
        if up.startswith('PRECEDENCE RELATIONS'):
            section, succ = 'pred', [None] * (n or 0)
            continue
        if up.startswith('REQUESTS'):
            section = 'dur'
            dur, dem = [None] * (n or 0), [None] * (n or 0)
            continue
        if 'AVAILABILITIES' in up:
            section = 'caps'
            continue
        if not line[0].isdigit():
            continue
        t = line.split()
        if section == 'pred':
            idx, nsucc = int(t[0]), int(t[2])
            succ[idx - 1] = [int(x) for x in t[3:3 + nsucc]]
        elif section == 'dur':
            idx = int(t[0])
            dur[idx - 1] = int(t[2])
            dem[idx - 1] = [int(x) for x in t[3:3 + r]]
            extra = [int(x) for x in t[3 + r:]]
            if any(extra):
                raise ValueError(f"活动 {idx} 含非零的非可再生资源需求，本工具只建模可再生资源")
        elif section == 'caps':
            caps = [int(x) for x in t]
            section = None
    for label, value in (('活动数', n), ('可再生资源数', r), ('前驱表', succ),
                         ('工期/需求表', dur), ('资源容量', caps)):
        if value is None:
            raise ValueError(f"PSPLIB 文件缺少{label}段落")
    if any(v is None for v in succ) or any(v is None for v in dur) or any(v is None for v in dem):
        raise ValueError("PSPLIB 活动表不完整：活动编号不连续")
    if len(caps) < r:
        raise ValueError("PSPLIB 资源容量数量少于可再生资源数")
    durations = [0] * n
    demands = [None] * n
    predecessors = [[] for _ in range(n)]
    for k in range(n):
        durations[k] = dur[k]
        demands[k] = dem[k]
    # 节点编号保持不变，只把边反向：本工具里活动 N 是起点、活动 1 是终点，
    # 因此 PSPLIB 的 successors 表正好就是本工具的 predecessors 表。
    for k in range(n):
        predecessors[k] = list(succ[k])
    project = _finalize(n, r, caps[:r], durations, predecessors, demands)
    project['format'] = 'psplib'
    return project


def parse_any(text):
    """Accept both the custom TXT format and PSPLIB .sm files."""
    if looks_like_psplib(text):
        return parse_psplib(text)
    return parse_text(text)


def psplib_known_best(name):
    """Published best makespan for e.g. 'j3010_3.sm', read from examples/psplib/j*opt|hrs.sm."""
    m = _PSPLIB_NAME.match((name or '').strip())
    if not m:
        return None
    size, par, inst = int(m.group(1)), int(m.group(2)), int(m.group(3))
    table = _BOUNDS_CACHE.get(size)
    if table is None:
        table = {}
        path = _PSPLIB_DIR / (f'j{size}opt.sm' if size == 30 else f'j{size}hrs.sm')
        try:
            for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
                nums = []
                for token in line.split():
                    if token.lstrip('-').isdigit():
                        nums.append(int(token))
                    else:
                        break
                if len(nums) >= 3 and 1 <= nums[0] <= 60 and 1 <= nums[1] <= 10:
                    table[(nums[0], nums[1])] = nums[2]
        except OSError:
            table = {}
        _BOUNDS_CACHE[size] = table
    return table.get((par, inst))


def format_text(p):
    lines = [str(p['r']), ' '.join(map(str, p['capacities']))]
    lines.append(str(p['n']))
    lines += list(map(str, p['durations']))
    lines += [' '.join(map(str, [len(row)] + row)) for row in p['predecessors']]
    lines += [' '.join(map(str, row)) for row in p['demands']]
    return '\n'.join(lines) + '\n'


def generate(n=20, r=3, seed=42):
    integer(n, '活动数', 6, 100)
    integer(r, '资源数', 1, 5)
    integer(seed, '随机种子', 0, 2**31-1)
    rng = random.Random(seed)
    durations = [0] + [rng.randint(2, 9) for _ in range(n-2)] + [0]
    predecessors = [[] for _ in range(n)]
    for i in range(1, n-1):
        earlier = list(range(i+2, n+1))
        predecessors[i] = sorted(rng.sample(earlier, min(len(earlier), rng.randint(1, 2))))
    used = {p for row in predecessors for p in row}
    predecessors[0] = [i for i in range(2, n) if i not in used]
    p = dict(n=n, r=r, capacities=[10]*r, durations=durations, predecessors=predecessors,
             demands=[[0]*r] + [[rng.randint(0, 5) for _ in range(r)] for _ in range(n-2)] + [[0]*r])
    return format_text(p)


def validate_result(p, raw):
    starts = raw.get('starts')
    if not isinstance(starts, list) or len(starts) != p['n']:
        raise ValueError('算法未返回完整的活动开始时间')
    for s in starts:
        integer(s, '算法返回的开始时间', 0, MAX_HORIZON)
    ends = [s+d for s, d in zip(starts, p['durations'])]
    makespan = max(ends)
    if makespan > MAX_HORIZON or starts[-1] != 0:
        raise ValueError('算法返回的时间范围不合法')
    usage = [[0]*makespan for _ in range(p['r'])]
    for i, s in enumerate(starts):
        if any(s < ends[pred-1] for pred in p['predecessors'][i]):
            raise ValueError(f'原算法返回的活动 {i+1} 不满足前驱约束，结果未发布')
        for k, demand in enumerate(p['demands'][i]):
            for t in range(s, ends[i]):
                usage[k][t] += demand
                if usage[k][t] > p['capacities'][k]:
                    raise ValueError(f'算法返回的资源 R{k+1} 超限，结果未发布')
    if raw.get('makespan') != makespan:
        raise ValueError('算法报告的工期与实际调度不一致，结果未发布')
    # 调度内总时差：LS 由前驱网络反推（不推迟总工期的最晚开始），松弛 = LS - 实际开始。
    # 松弛为 0 的活动构成当前排程的关键链，甘特图上高亮。
    successors = [[] for _ in range(p['n'])]
    for i, preds in enumerate(p['predecessors']):
        for pred in preds:
            successors[pred - 1].append(i)
    order = []
    degree = [len(row) for row in p['predecessors']]
    ready = [i for i in range(p['n']) if degree[i] == 0]
    while ready:
        i = ready.pop()
        order.append(i)
        for j in successors[i]:
            degree[j] -= 1
            if degree[j] == 0:
                ready.append(j)
    latest = [makespan - p['durations'][i] if not successors[i] else makespan for i in range(p['n'])]
    for i in reversed(order):
        if successors[i]:
            latest[i] = min(latest[j] for j in successors[i]) - p['durations'][i]
    slack = [latest[i] - starts[i] for i in range(p['n'])]
    return dict(starts=starts, ends=ends, makespan=makespan, usage=usage,
                lower_bound=p['lower_bound'], feasible=True,
                tasks=[dict(id=i+1, start=starts[i], end=ends[i], duration=p['durations'][i],
                            predecessors=p['predecessors'][i], demands=p['demands'][i],
                            slack=slack[i], critical=slack[i] == 0) for i in range(p['n'])])
