"""Shared Genetic Algorithm framework used by all GA-based RCPSP solvers.

Provides:
- Two-point Order Crossover (OX)
- Precedence-preserving swap mutation
- Ranking and elitist selection
- Random-key encoding helpers
"""


def two_point_ox(mother, father, n, rng):
    """Two-point Order Crossover — produces 2 children.

    Returns (child1, child2) where each is a permutation of 0..n-1.
    """
    q1 = rng.randint(1, n - 2)
    q2 = rng.randint(q1 + 1, n - 1)

    # Child 1: mother's prefix + father's middle gap-fill + mother's suffix
    c1 = [0] * n
    for i in range(q1):
        c1[i] = mother[i]
    pos = q1
    for x in father:
        if x not in c1[:q1]:
            c1[pos] = x
            pos += 1
            if pos == q2:
                break
    for x in mother:
        if x not in c1[:q2]:
            c1[pos] = x
            pos += 1

    # Child 2: father's prefix + mother's middle gap-fill + father's suffix
    c2 = [0] * n
    for i in range(q1):
        c2[i] = father[i]
    pos = q1
    for x in mother:
        if x not in c2[:q1]:
            c2[pos] = x
            pos += 1
            if pos == q2:
                break
    for x in father:
        if x not in c2[:q2]:
            c2[pos] = x
            pos += 1

    return c1, c2


def swap_mutation(child, predecessors, mutation_prob, rng):
    """Precedence-preserving adjacent swap mutation.

    Only swaps adjacent activities if the earlier one is NOT a predecessor
    of the later one (i.e., the swap doesn't violate precedence).
    """
    n = len(child)
    for j in range(n - 1):
        a, b = child[j], child[j + 1]
        # Check if a is a predecessor of b — if so, can't swap
        if a + 1 in predecessors[b]:  # a is 0-based, predecessors[b] is 1-based
            continue
        if rng.random() < mutation_prob:
            child[j], child[j + 1] = child[j + 1], child[j]


def rank_population(codes, decode_fn):
    """Decode and rank a population.

    Args:
        codes: list of chromosomes.
        decode_fn: function(code) -> (makespan, starts)

    Returns:
        ranked_indices: list of indices into codes, sorted by makespan ascending.
        makespans: dict index -> makespan.
        decodes: dict index -> starts list.
    """
    results = [(i, decode_fn(c)) for i, c in enumerate(codes)]
    ranked = sorted(results, key=lambda x: x[1][0])
    ranked_indices = [r[0] for r in ranked]
    makespans = {r[0]: r[1][0] for r in ranked}
    decodes = {r[0]: r[1][1] for r in ranked}
    return ranked_indices, makespans, decodes


def elitist_selection(ranked_indices, pop_size):
    """Keep the best pop_size individuals (μ+λ selection)."""
    return ranked_indices[:pop_size]


def generate_random_rk(rng, n):
    """Generate a random-key encoding: list of n floats in [0,1)."""
    return [rng.random() for _ in range(n)]


def rk_decode(order_priority, project, decode_fn):
    """Decode a random-key chromosome by sorting activities by RK value,
    then applying a decode function.
    """
    n = project['n']
    # Sort activities by their random-key value descending
    sorted_acts = sorted(range(n), key=lambda i: order_priority[i], reverse=True)
    return decode_fn(sorted_acts, project)