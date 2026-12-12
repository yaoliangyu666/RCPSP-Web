"""Web parameter names map to solver implementations."""
import os
from pathlib import Path
from rcpsp.domain import integer
from rcpsp.engine.algorithms import ALGORITHMS

ROOT = Path(__file__).resolve().parents[1]
SOLVER = 'rcpsp.solver'

def field(key, label, default, low, high, step=1, short=None):
    return dict(key=key, label=label, default=default, min=low, max=high, step=step,
                short=short or label)

POP = field('pop_size', '种群规模', 40, 4, 50, 2, short='种群')
ITER = field('iteration_num', '迭代次数 / 调度生成次数', 25, 1, 10000, short='迭代')
MUT = field('mutation_pro', '突变概率', .05, 0, 1, .01, short='变异')
SPECS = [
    ('ours',     'Ours · 峰值进化算法',         0,  [POP, ITER, field('mutation_pr','突变概率',.05,0,1,.01,short='变异'), field('mutation_num','突变次数',3,1,10,short='变异次'), field('child_num','孩子个数',2,2,2,short='子代'), field('search_time','精确搜索时间（秒）',0,0,60,.1,short='搜索')]),
    ('serial',   '串行调度 · 单次',              1,  []),
    ('parallel', '并行调度 · 单次',              2,  []),
    ('ortools',  'OR-Tools · CP-SAT',            3,  [field('time','搜索时间（秒）',5,.1,60,.1,short='搜索')]),
    ('ga_list',  'GA-List',                      4,  [POP, ITER, MUT]),
    ('ga_rk',    'GA-Rk',                        5,  [POP, ITER, MUT]),
    ('ga_adapt', 'GA-Adapt',                     6,  [POP, ITER, MUT]),
    ('ga_list_fbi', 'GA-List-FBI',              7,  [POP, ITER, MUT]),
    ('dbga',     'DBGA',                         8,  [POP, ITER]),
    ('hga',      'HGA',                          9,  [POP, field('neighbor_size','第二阶段种群',30,4,50,2,short='邻域'), field('iteration_time_1','第一阶段迭代',3,1,1000,short='阶段1'), field('iteration_time_2','第二阶段迭代',3,1,1000,short='阶段2'), MUT]),
    ('aia',      'AIA',                         10,  [POP, ITER]),
    ('gans',     'GANS',                        11,  [ITER]),
    ('asce',     'ASCE',                        12,  [POP, ITER]),
    ('ga_fbi',   'GA-FBI',                      13,  [ITER]),
    ('coas',     'COAs',                        14,  [field('pop_size','种群规模',20,4,50,2,short='种群'), ITER]),
    ('demo_ga',  '演示 GA（独立 Python 实现）',  None, [POP, ITER, MUT]),
]

def catalog():
    items = []
    for key, name, index, params in SPECS:
        available = key in ALGORITHMS
        items.append(dict(
            id=key, name=name, index=index, parameters=params,
            available=available, engine='python'
        ))
    return items

def validate_request(body):
    if not isinstance(body, dict):
        raise ValueError('请求必须是 JSON 对象')
    spec = next((s for s in catalog() if s['id'] == body.get('algorithm')), None)
    if spec is None:
        raise ValueError('请选择有效的算法')
    if not spec['available']:
        raise ValueError('该算法尚未完成 Python 重写，暂不可用。后续版本将陆续支持。')
    supplied = body.get('parameters', {})
    if not isinstance(supplied, dict) or set(supplied) - {p['key'] for p in spec['parameters']}:
        raise ValueError('参数中包含不支持的字段')
    params = {}
    for p in spec['parameters']:
        value = supplied.get(p['key'], p['default'])
        if type(value) not in (int, float) or not p['min'] <= value <= p['max']:
            raise ValueError(f"{p['label']}应在 {p['min']}–{p['max']} 之间")
        if p['step'] >= 1:
            if int(value) != value or (value-p['min']) % p['step']:
                raise ValueError(f"{p['label']}必须按步长 {p['step']} 设置")
            value = int(value)
        params[p['key']] = value
    seed = integer(body.get('seed', 42), '随机种子', 0, 2**31-1)
    return spec, params, seed