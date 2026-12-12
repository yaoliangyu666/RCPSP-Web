"""Serial and Parallel Schedule Generation Schemes (SGS).

These are the core decoders used by all algorithms.
Activity indices in code are 0-based internally; the project dict uses 1-indexed predecessors.
"""


def serial_sgs_decode(order, project):
    """Decode a priority list using Serial SGS.

    Args:
        order: list[int] — activity indices (0-based) in scheduling order.
        project: dict with keys n, r, capacities, durations, predecessors, demands.

    Returns:
        (makespan: int, starts: list[int]) — starts is 0-based per activity.
    """
    n = project['n']
    r = project['r']
    capacities = project['capacities']
    durations = project['durations']
    predecessors = project['predecessors']

    total_duration = sum(durations)
    # resource[t][k] = remaining capacity of resource k at time t
    resource = [[capacities[k] for k in range(r)] for _ in range(total_duration)]
    starts = [0] * n
    makespan = 0

    for act in order:
        # earliest start = max finish of all predecessors
        max_start = 0
        for p in predecessors[act]:
            max_start = max(max_start, starts[p - 1] + durations[p - 1])

        delay = 0
        dur = durations[act]
        demands = project['demands'][act]

        # Find earliest feasible start
        while True:
            feasible = True
            t = max_start + delay
            for k in range(r):
                if demands[k] == 0:
                    continue
                for u in range(t, t + dur):
                    if resource[u][k] < demands[k]:
                        feasible = False
                        delay = u - max_start + 1
                        break
                if not feasible:
                    break
            if feasible:
                break

        max_start += delay
        starts[act] = max_start
        makespan = max(makespan, max_start + dur)

        # Consume resources
        for k in range(r):
            if demands[k]:
                for u in range(max_start, max_start + dur):
                    resource[u][k] -= demands[k]

    return makespan, starts


def parallel_sgs_decode(priority, project):
    """Decode using Parallel SGS.

    Args:
        priority: list[int] — activity indices (0-based) in priority order.
        project: dict.

    Returns:
        (makespan: int, starts: list[int])
    """
    n = project['n']
    r = project['r']
    capacities = project['capacities']
    durations = project['durations']

    total_duration = sum(durations)
    resource = [[capacities[k] for k in range(r)] for _ in range(total_duration + 1)]
    starts = [0] * n

    # Build successor lookup and in-degree
    successors = [[] for _ in range(n)]
    remaining_predecessors = [len(project['predecessors'][i]) for i in range(n)]
    for i in range(n):
        for p in project['predecessors'][i]:
            successors[p - 1].append(i)

    completed = set()
    active = []        # activities currently in progress (indices)
    time = 0
    scheduled_count = 0

    while scheduled_count < n:
        # Find the earliest finish time among active activities
        if not active:
            t_next = 0
        else:
            t_next = min(starts[a] + durations[a] for a in active)

        # Move finished activities out of active
        finished = []
        for a in active:
            if starts[a] + durations[a] <= t_next:
                finished.append(a)
        for a in finished:
            active.remove(a)
            completed.add(a)
            # Release resources
            for k in range(r):
                if project['demands'][a][k]:
                    for u in range(starts[a], starts[a] + durations[a]):
                        resource[u][k] += project['demands'][a][k]
            # Update successors
            for succ in successors[a]:
                remaining_predecessors[succ] -= 1

        time = t_next

        # Build decision set: activities with no remaining predecessors
        # AND sufficient resources at time t
        decision_set = []
        for i in range(n):
            if i in completed or i in active:
                continue
            if remaining_predecessors[i] == 0:
                # Check resources
                ok = True
                demands = project['demands'][i]
                for k in range(r):
                    if demands[k] > resource[time][k]:
                        ok = False
                        break
                if ok:
                    decision_set.append(i)

        # Schedule from decision set in priority order
        while decision_set:
            # Pick the activity in decision set with highest priority (earliest in priority list)
            chosen = None
            chosen_prio_idx = n + 1
            for act in decision_set:
                try:
                    idx = priority.index(act)
                except ValueError:
                    idx = n
                if idx < chosen_prio_idx:
                    chosen_prio_idx = idx
                    chosen = act

            # Schedule chosen
            starts[chosen] = time
            active.append(chosen)
            scheduled_count += 1

            # Consume resources
            demands = project['demands'][chosen]
            dur = durations[chosen]
            for k in range(r):
                if demands[k]:
                    for u in range(time, time + dur):
                        resource[u][k] -= demands[k]

            decision_set.remove(chosen)

            # Remove from decision_set any activities that no longer have enough resources
            to_remove = []
            for act in decision_set:
                demands = project['demands'][act]
                for k in range(r):
                    if demands[k] > resource[time][k]:
                        to_remove.append(act)
                        break
            for act in to_remove:
                decision_set.remove(act)

    makespan = max(starts[i] + durations[i] for i in range(n))
    return makespan, starts


def generate_random_priority(project, rng):
    """Generate a random feasible priority list (topological order)."""
    n = project['n']
    predecessors = project['predecessors']

    in_degree = [len(predecessors[i]) for i in range(n)]
    ready = [i for i in range(n) if in_degree[i] == 0]
    order = []

    while ready:
        idx = rng.randint(0, len(ready) - 1)
        act = ready.pop(idx)
        order.append(act)
        for i in range(n):
            for p in predecessors[i]:
                if p - 1 == act:
                    in_degree[i] -= 1
                    if in_degree[i] == 0:
                        ready.append(i)

    return order


def successors_of(project):
    """Successor lists (0-based) derived from the 1-indexed predecessor lists."""
    n = project['n']
    succ = [[] for _ in range(n)]
    for i in range(n):
        for p in project['predecessors'][i]:
            succ[p - 1].append(i)
    return succ


def topological_order(project):
    """Any topological order of activities (Kahn's algorithm), 0-based.

    By the data convention this always starts with the virtual start (n-1)
    and ends with the virtual end (0).
    """
    n = project['n']
    preds = project['predecessors']
    succ = successors_of(project)
    indeg = [len(p) for p in preds]
    ready = [i for i in range(n) if indeg[i] == 0]
    order = []
    while ready:
        i = ready.pop()
        order.append(i)
        for s in succ[i]:
            indeg[s] -= 1
            if indeg[s] == 0:
                ready.append(s)
    if len(order) != n:
        raise ValueError('前驱关系中存在循环，无法进行项目调度')
    return order


def serial_sgs_keys(keys, project):
    """Serial SGS driven by priority keys: repeatedly schedule the eligible
    activity with the highest key value (ties → first in eligibility order).

    Used by random-key style GAs. `keys[i]` is activity i's priority.

    Returns (makespan, starts).
    """
    n = project['n']
    r = project['r']
    durations = project['durations']
    preds = project['predecessors']
    succ = successors_of(project)
    total = sum(durations)
    resource = [[project['capacities'][k] for k in range(r)] for _ in range(total)]
    starts = [0] * n
    indeg = [len(p) for p in preds]
    eligible = [i for i in range(n) if indeg[i] == 0]
    for _ in range(n):
        best = max(eligible, key=lambda i: keys[i])
        eligible.remove(best)
        bound = 0
        for p in preds[best]:
            if starts[p - 1] + durations[p - 1] > bound:
                bound = starts[p - 1] + durations[p - 1]
        dur = durations[best]
        demands = project['demands'][best]
        delay = 0
        while True:
            feasible = True
            t = bound + delay
            for k in range(r):
                if demands[k]:
                    for u in range(t, t + dur):
                        if resource[u][k] < demands[k]:
                            feasible = False
                            delay = u - bound + 1
                            break
                if not feasible:
                    break
            if feasible:
                break
        start = bound + delay
        starts[best] = start
        for k in range(r):
            if demands[k]:
                for u in range(start, start + dur):
                    resource[u][k] -= demands[k]
        for s in succ[best]:
            indeg[s] -= 1
            if indeg[s] == 0:
                eligible.append(s)
    makespan = max(starts[i] + durations[i] for i in range(n))
    return makespan, starts