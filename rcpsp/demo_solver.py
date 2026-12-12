"""Explicitly separate demonstration GA; never substitutes for a C++ algorithm."""
import json
import random
import sys

from rcpsp import progress


def solve(p, params, seed):
    rng = random.Random(seed)
    n = p['n']
    def repair(priority):
        done, result = set(), []
        while len(result) < n:
            i = next(i for i in priority if i not in done and all(j-1 in done for j in p['predecessors'][i]))
            done.add(i)
            result.append(i)
        return result

    def decode(order):
        starts = [0]*n
        horizon = sum(p['durations'])
        resources = [[cap]*horizon for cap in p['capacities']]
        for i in order:
            duration = p['durations'][i]
            t = max((starts[j-1] + p['durations'][j-1] for j in p['predecessors'][i]), default=0)
            while any(resources[k][u] < p['demands'][i][k]
                      for k in range(p['r']) for u in range(t, t+duration)):
                t += 1
            starts[i] = t
            for k in range(p['r']):
                for u in range(t, t+duration):
                    resources[k][u] -= p['demands'][i][k]
        return max(s+d for s, d in zip(starts, p['durations'])), starts

    size, iterations = params['pop_size'], params['iteration_num']
    pop = [repair(rng.sample(range(n), n)) for _ in range(size)]
    for generation in range(iterations+1):
        progress.advance(generation, iterations + 1)
        ranked = sorted((decode(order)[0], order) for order in pop)
        score, order = ranked[0]
        if generation == iterations:
            return dict(makespan=score, starts=decode(order)[1])
        next_pop = [row[1][:] for row in ranked[:2]]
        while len(next_pop) < size:
            a, b = rng.sample(ranked[:max(2, size//2)], 2)
            cut = rng.randint(1, n-1)
            child = a[1][:cut] + [i for i in b[1] if i not in a[1][:cut]]
            if rng.random() < params['mutation_pro']:
                x, y = rng.sample(range(n), 2)
                child[x], child[y] = child[y], child[x]
            next_pop.append(repair(child))
        pop = next_pop


if __name__ == '__main__':
    request = json.load(sys.stdin)
    print(json.dumps(solve(request['project'], request['parameters'], request['seed'])))
