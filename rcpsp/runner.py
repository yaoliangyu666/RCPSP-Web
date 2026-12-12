"""DB-backed task runner: claims queued tasks and executes them in solver subprocesses.

工作台单次求解与测试中心批量跑批走同一条链路：HTTP 线程只负责建 run/task 记录，
worker 线程从数据库领取任务、起子进程求解、复核结果并写回，因此重启后状态不丢、
并发数可调，也不会因为某个算法崩溃而拖垮服务。
"""
from __future__ import annotations

import json
import logging
import os
import subprocess
import sys
import tempfile
import threading
import time
import uuid

from rcpsp.catalog import ROOT, SOLVER, catalog
from rcpsp.db import repo
from rcpsp.domain import parse_any, validate_result
from rcpsp import instances as dataset

SPECS = {s['id']: s for s in catalog()}
LOG = logging.getLogger('rcpsp.runner')


def project_for(run: dict, task: dict):
    """Rebuild the project for a task: inline text for the workbench, PSPLIB file for batches."""
    text = run.get('text') or repo.run_text(run['id'])[0]
    if not text and run.get('dataset') in dataset.SET_DIRS:
        text = dataset.read(run['dataset'], task['instance'])
    if not text:
        raise ValueError('实验记录里没有可复现的项目数据')
    project = parse_any(text)
    if project.get('format') == 'psplib':
        project['instance'] = task['instance']
        from rcpsp.domain import psplib_known_best
        project['known_best'] = psplib_known_best(task['instance'])
    return project


def solve_once(project: dict, params: dict, seed: int, algorithm: str, timeout: int,
               register=None, task_id: str = '', progress_hook=None):
    """Run solver.py in a subprocess. Returns (result, error).

    While the child runs, its progress file is polled and forwarded to
    ``progress_hook(task_id, data)`` so the UI can show generations / time budget.
    """
    payload = dict(project=project, parameters=params, seed=seed, algorithm=algorithm,
                   index=(SPECS.get(algorithm) or {}).get('index'))
    process = None
    started = time.time()
    progress_file = os.path.join(tempfile.gettempdir(),
                                 f'rcpsp-progress-{task_id or uuid.uuid4().hex}.json')
    stop = threading.Event()
    watcher = None
    try:
        flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
        env = dict(os.environ)
        env['RCPSP_PROGRESS_FILE'] = progress_file
        process = subprocess.Popen([sys.executable, '-m', SOLVER], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                   stderr=subprocess.PIPE, cwd=ROOT, env=env, creationflags=flags)
        if register:
            register(task_id, process)
        if progress_hook:
            def watch():
                while not stop.wait(0.3):
                    try:
                        with open(progress_file, encoding='utf-8') as handle:
                            data = json.load(handle)
                    except (OSError, ValueError):
                        continue
                    progress_hook(task_id, data)
            watcher = threading.Thread(target=watch, name=f'rcpsp-progress-{task_id[:8]}', daemon=True)
            watcher.start()
        out, err = process.communicate(json.dumps(payload).encode('utf-8'), timeout=timeout)
        if process.returncode:
            detail = err.decode('utf-8', errors='replace')[-600:]
            raise ValueError(f'算法进程退出（代码 {process.returncode}）。{detail}')
        candidates = [line for line in out.decode('utf-8').splitlines() if line.startswith('{')]
        if not candidates:
            raise ValueError('算法没有返回结果')
        if len(out) > 2_000_000:
            raise ValueError('算法输出过大')
        raw = json.loads(candidates[-1])
        if 'error' in raw:
            raise ValueError(raw['error'])
        result = validate_result(project, raw)
        result['status'] = raw.get('status') if raw.get('status') in ('optimal', 'feasible') else 'heuristic'
        if type(raw.get('solver_bound')) is int:
            result['solver_bound'] = raw['solver_bound']
        if isinstance(raw.get('iterations'), list):
            result['curve'] = [int(v) for v in raw['iterations']][:400]
        return result, None
    except subprocess.TimeoutExpired:
        if process:
            process.kill()
            process.communicate()
        return None, f'超过 {timeout} 秒已终止'
    except Exception as exc:
        return None, str(exc)
    finally:
        stop.set()
        if watcher:
            watcher.join(timeout=1)
        try:
            os.unlink(progress_file)
        except OSError:
            pass
        if register:
            register(task_id, None)


class Runner:
    def __init__(self, workers: int = 4):
        self.workers = max(1, int(workers))
        self.stop = threading.Event()
        self.threads: list = []
        self.processes: dict = {}
        self.progress: dict = {}
        self.lock = threading.Lock()

    def register(self, task_id: str, process):
        with self.lock:
            if process is None:
                self.processes.pop(task_id, None)
            else:
                self.processes[task_id] = process

    def kill(self, task_id: str):
        with self.lock:
            process = self.processes.get(task_id)
        if process:
            try:
                process.kill()
            except OSError:
                pass

    def set_progress(self, task_id: str, data: dict):
        if not task_id or not isinstance(data, dict):
            return
        with self.lock:
            self.progress[task_id] = {'phase': data.get('phase') or 'solve',
                                      'current': data.get('current'),
                                      'total': data.get('total'),
                                      'unit': data.get('unit') or 'gen',
                                      'updated': time.time()}

    def clear_progress(self, task_id: str):
        with self.lock:
            self.progress.pop(task_id, None)

    def progress_for(self, task_id: str):
        with self.lock:
            data = self.progress.get(task_id)
            return dict(data) if data else None

    def start(self):
        for index in range(self.workers):
            thread = threading.Thread(target=self._loop, name=f'rcpsp-worker-{index}', daemon=True)
            thread.start()
            self.threads.append(thread)

    def shutdown(self):
        self.stop.set()
        with self.lock:
            for process in self.processes.values():
                try:
                    process.kill()
                except OSError:
                    pass
            self.progress.clear()

    def _loop(self):
        while not self.stop.is_set():
            try:
                task = repo.claim_task()
            except Exception:
                time.sleep(1.0)
                continue
            if task is None:
                time.sleep(0.2)
                continue
            self.execute(task)

    def execute(self, task: dict):
        self.set_progress(task['id'], {'phase': 'prepare'})
        started = time.time()
        LOG.info('task %s start algorithm=%s run=%s', task['id'][:8], task['algorithm'], task['run_id'][:8])
        try:
            self._execute(task)
        finally:
            self.clear_progress(task['id'])
            LOG.info('task %s finished in %.2fs', task['id'][:8], time.time() - started)

    def _execute(self, task: dict):
        run = repo.get_run(task['run_id'], with_tasks=False)
        started = time.time()
        if run is None:
            repo.finish_task(task['id'], status='failed', error='实验记录不存在')
            return
        spec = SPECS.get(task['algorithm'])
        if spec is None:
            repo.finish_task(task['id'], status='failed', error=f"算法不可用：{task['algorithm']}")
            repo.refresh_run(run['id'])
            return
        if run['status'] == 'queued':
            repo.refresh_run(run['id'])
        try:
            project = project_for(run, task)
        except Exception as exc:
            repo.finish_task(task['id'], status='failed', error=str(exc), elapsed=round(time.time() - started, 2))
            repo.refresh_run(run['id'])
            return
        result, error = solve_once(project, task['parameters'] or {}, task['seed'], task['algorithm'],
                                   run['timeout'], register=self.register, task_id=task['id'],
                                   progress_hook=self.set_progress)
        elapsed = round(time.time() - started, 2)
        if error:
            current = repo.get_task(task['id']) or {}
            status = 'cancelled' if current.get('status') == 'cancelled' else 'failed'
            repo.finish_task(task['id'], status=status, error=error, elapsed=elapsed)
        else:
            ref = project.get('known_best') or project['lower_bound']
            repo.finish_task(task['id'], status='completed', starts=result['starts'],
                             makespan=result['makespan'], solver_status=result['status'],
                             solver_bound=result.get('solver_bound'), curve=result.get('curve'),
                             gap=round((result['makespan'] / ref - 1) * 100, 2) if ref else None,
                             elapsed=elapsed, activities=project['n'], resources=project['r'],
                             lower_bound=project['lower_bound'], known_best=project.get('known_best'))
        repo.refresh_run(run['id'])


def create_solve_run(text: str, name: str, algorithm: str, params: dict, seed: int, timeout: int = 120):
    """工作台单次求解：建一个只含一个 task 的 run。"""
    project = parse_any(text)
    run = repo.create_run(kind='solve', name=(SPECS.get(algorithm) or {}).get('name', algorithm),
                          dataset='', text=text, instance=project.get('instance', ''), algorithms=[algorithm],
                          seeds=[seed], parameters={algorithm: params}, timeout=timeout, workers=1)
    task_id = repo.add_tasks(run['id'], [dict(instance=project.get('instance', ''), algorithm=algorithm,
                                              algorithm_name=(SPECS.get(algorithm) or {}).get('name', algorithm),
                                              seed=seed, parameters=params, activities=project['n'],
                                              resources=project['r'], lower_bound=project['lower_bound'],
                                              known_best=project.get('known_best') if project.get('format') == 'psplib' else None)])[0]
    return run['id'], task_id


def create_batch_run(name, dataset_id, names, algorithms, parameters, seeds, timeout, workers, max_cells):
    """测试中心批量实验：实例 × 算法 × 种子 展开成任务队列。"""
    if dataset_id not in dataset.SET_DIRS:
        raise ValueError('请指定 j30/j60/j90/j120 之一')
    if not names or len(names) > 200:
        raise ValueError('请选择 1–200 个实例')
    if any(not isinstance(n, str) or not n.endswith('.sm') for n in names):
        raise ValueError('实例名必须是 .sm 文件')
    usable = {k: v for k, v in SPECS.items() if k}
    if not algorithms or any(a not in usable for a in algorithms):
        raise ValueError('所选算法不可用')
    seeds = list(dict.fromkeys(int(s) for s in (seeds or [42]))) or [42]
    names = list(dict.fromkeys(names))
    if len(names) * len(algorithms) * len(seeds) > max_cells:
        raise ValueError(f'实例 × 算法 × 种子不能超过 {max_cells} 个组合')
    merged = {}
    for algo in algorithms:
        defaults = {p['key']: p['default'] for p in usable[algo]['parameters']}
        supplied = parameters.get(algo) if isinstance(parameters.get(algo), dict) else {}
        defaults.update({k: v for k, v in supplied.items() if k in defaults and type(v) in (int, float)})
        merged[algo] = defaults
    meta = {row['name']: row for row in dataset.index(dataset_id)}
    missing = [name for name in names if name not in meta]
    if missing:
        preview = '、'.join(missing[:5]) + (f' 等 {len(missing)} 个' if len(missing) > 5 else '')
        raise ValueError(f'数据集中没有这些实例：{preview}')
    run = repo.create_run(kind='benchmark', name=name, dataset=dataset_id, algorithms=algorithms,
                          seeds=seeds, parameters=merged, timeout=timeout, workers=workers)
    specs = []
    for inst_name in names:
        info = meta.get(inst_name, {})
        for algo in algorithms:
            for seed in seeds:
                specs.append(dict(instance=inst_name, algorithm=algo, algorithm_name=usable[algo]['name'],
                                  seed=seed, parameters=merged[algo], activities=info.get('activities'),
                                  resources=info.get('resources'), known_best=info.get('known_best')))
    repo.add_tasks(run['id'], specs)
    return run['id']
