import json
import http.cookiejar
import logging
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.error
import urllib.parse
import urllib.request
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from rcpsp import auth, logsetup
from rcpsp.catalog import validate_request
from rcpsp.engine.algorithms import ALGORITHMS, ga_list as python_ga_list
from rcpsp.domain import format_text, generate, parse_any, parse_text, validate_result


class DomainTests(unittest.TestCase):
    def setUp(self):
        self.p = parse_text(generate(12, 2, 42))

    def test_original_round_trip(self):
        p = parse_text((ROOT/'examples/original.txt').read_text(encoding='utf-8-sig'))
        self.assertEqual((p['n'], p['r']), (88, 4))
        self.assertEqual(parse_text(format_text(p)), p)

    def test_cycle_is_rejected(self):
        self.p['predecessors'][2] = [4]
        self.p['predecessors'][3] = [3]
        with self.assertRaisesRegex(ValueError, '循环'):
            parse_text(format_text(self.p))

    def test_capacity_overflow_is_rejected(self):
        self.p['demands'][2][0] = 11
        with self.assertRaisesRegex(ValueError, '资源需求'):
            parse_text(format_text(self.p))

    def test_malformed_input(self):
        for text in ['', 'one two', '-1', '11 2', generate()+' 999', generate().rsplit('\n', 3)[0]]:
            with self.subTest(text=text[:20]), self.assertRaises(ValueError):
                parse_text(text)

    def test_invalid_parameters(self):
        for params in [{'pop_size':5}, {'iteration_num':0}, {'mutation_pro':float('nan')}, {'unknown':3}]:
            with self.subTest(params=params), self.assertRaises(ValueError):
                validate_request(dict(algorithm='ga_list', parameters=params))

    def test_python_ga_schedules_feasible_and_reproducible(self):
        params = dict(pop_size=8, iteration_num=5, mutation_pro=.2)
        import random
        for seed in range(4):
            p = parse_text(generate(14, 3, seed))
            rng = random.Random(seed)
            raw = python_ga_list(p, params, rng)
            result = validate_result(p, raw)
            self.assertTrue(result['feasible'])
            self.assertGreaterEqual(result['makespan'], p['lower_bound'])
            # Reproducibility
            rng2 = random.Random(seed)
            raw2 = python_ga_list(p, params, rng2)
            self.assertEqual(raw, raw2)

    def test_phase2_algorithms_feasible_and_reproducible(self):
        import random
        from rcpsp.engine.algorithms import ga_rk, ga_adapt, ga_list_fbi
        cases = (
            (ga_rk, dict(pop_size=8, iteration_num=4, mutation_pro=.1)),
            (ga_adapt, dict(pop_size=8, iteration_num=4, mutation_pro=.1)),
            (ga_list_fbi, dict(pop_size=8, iteration_num=4, mutation_pro=.1)),
        )
        for fn, params in cases:
            for seed in range(3):
                with self.subTest(algorithm=fn.__name__, seed=seed):
                    p = parse_text(generate(12, 3, seed))
                    raw = fn(p, params, random.Random(seed))
                    result = validate_result(p, raw)
                    self.assertTrue(result['feasible'])
                    self.assertGreaterEqual(result['makespan'], p['lower_bound'])
                    self.assertEqual(raw, fn(p, params, random.Random(seed)))

    def test_phase2_original_instance(self):
        import random
        from rcpsp.engine.algorithms import ga_adapt, ga_list_fbi, ga_rk
        p = parse_text((ROOT/'examples/original.txt').read_text(encoding='utf-8-sig'))
        for fn in (ga_rk, ga_adapt, ga_list_fbi):
            with self.subTest(algorithm=fn.__name__):
                raw = fn(p, dict(pop_size=6, iteration_num=3, mutation_pro=.1), random.Random(1))
                result = validate_result(p, raw)
                self.assertTrue(result['feasible'])

    def test_psplib_j30_parsed(self):
        """PSPLIB .sm：节点编号不变、边反向（活动 N 为起点、活动 1 为终点）。"""
        p = parse_any((ROOT/'examples/psplib/j301_1.sm').read_text(encoding='utf-8'))
        self.assertEqual((p['n'], p['r']), (32, 4))
        self.assertEqual(p['capacities'], [12, 13, 4, 12])
        self.assertEqual(p['format'], 'psplib')
        self.assertEqual(p['durations'][0], 0)
        self.assertEqual(p['durations'][-1], 0)
        self.assertEqual(p['predecessors'][-1], [])
        self.assertEqual(sorted(p['predecessors'][0]), [2, 3, 4])
        self.assertEqual(p['lower_bound'], 38)

    def test_psplib_j120_exceeds_old_limit(self):
        """j120 含虚拟节点共 122 个活动，旧的 120 上限必须放开。"""
        import random
        from rcpsp.domain import MAX_ACTIVITIES
        self.assertGreaterEqual(MAX_ACTIVITIES, 122)
        p = parse_any((ROOT/'examples/psplib/j1201_1.sm').read_text(encoding='utf-8'))
        self.assertEqual(p['n'], 122)
        result = validate_result(p, python_ga_list(p, dict(pop_size=6, iteration_num=3, mutation_pro=.1), random.Random(1)))
        self.assertTrue(result['feasible'])
        self.assertGreaterEqual(result['makespan'], p['lower_bound'])

    def test_psplib_known_best_lookup(self):
        from rcpsp.domain import psplib_known_best
        self.assertEqual(psplib_known_best('j301_1.sm'), 43)
        self.assertEqual(psplib_known_best('j1201_1.sm'), 105)
        self.assertIsNone(psplib_known_best('原工程 data.txt'))

    def test_invalid_result_rejected(self):
        with self.assertRaises(ValueError):
            validate_result(self.p, dict(starts=[0]*self.p['n'], makespan=0))
        import random
        rng = random.Random(42)
        raw = python_ga_list(self.p, dict(pop_size=4, iteration_num=1, mutation_pro=.05), rng)
        raw['makespan'] += 1
        with self.assertRaisesRegex(ValueError, '不一致'):
            validate_result(self.p, raw)

    def test_slack_and_critical_path(self):
        import random
        raw = python_ga_list(self.p, dict(pop_size=6, iteration_num=3, mutation_pro=.1), random.Random(1))
        result = validate_result(self.p, raw)
        self.assertTrue(all(t['slack'] >= 0 for t in result['tasks']))
        self.assertTrue(result['tasks'][0]['critical'])   # 虚拟终点决定工期，必在关键链上
        critical = {t['id'] for t in result['tasks'] if t['critical']}
        # 关键链连通：除终点外，每个关键活动至少有一个关键后继
        for t in result['tasks']:
            if t['critical'] and t['id'] != 1:
                successors = {j + 1 for j, preds in enumerate(self.p['predecessors']) if t['id'] in preds}
                self.assertTrue(critical & successors, f'关键活动 {t["id"]} 没有关键后继')

    def test_phase3_algorithms_feasible_and_reproducible(self):
        """第三阶段算法（DBGA/HGA/AIA/GANS/ASCE/GA-FBI/COAs/Ours）逐个跑通并可复现。"""
        import random
        phase3 = ('dbga', 'hga', 'aia', 'gans', 'asce', 'ga_fbi', 'coas', 'ours')
        missing = [name for name in phase3 if name not in ALGORITHMS]
        self.assertEqual(missing, [], f'第三阶段算法未注册：{missing}')
        # 一次性给全所有算法可能读取的参数键；各实现按需取值，多余键忽略。
        params = dict(pop_size=6, iteration_num=3, neighbor_size=4, iteration_time_1=2,
                      iteration_time_2=2, mutation_pro=.1, mutation_pr=.1, mutation_num=1,
                      child_num=2, search_time=0)
        for name in phase3:
            for seed in range(2):
                with self.subTest(algorithm=name, seed=seed):
                    p = parse_text(generate(12, 3, seed))
                    raw = ALGORITHMS[name](p, params, random.Random(seed))
                    result = validate_result(p, raw)
                    self.assertTrue(result['feasible'])
                    self.assertGreaterEqual(result['makespan'], p['lower_bound'])
                    self.assertEqual(raw, ALGORITHMS[name](p, params, random.Random(seed)))


try:
    from rcpsp.db import repo
except Exception:      # 没装 SQLAlchemy 时整组跳过，不影响其余测试
    repo = None


class ImportTests(unittest.TestCase):
    """包内每个模块都必须能独立导入（防止重构后残留 from db / engine_py 之类的旧路径）。"""

    def test_every_module_imports(self):
        import importlib
        import pkgutil
        import rcpsp
        for info in pkgutil.walk_packages(rcpsp.__path__, rcpsp.__name__ + '.'):
            with self.subTest(module=info.name):
                importlib.import_module(info.name)


@unittest.skipIf(repo is None, 'SQLAlchemy 未安装（运行 windows/安装依赖.cmd）')
class DbTests(unittest.TestCase):
    """持久化层：实验/任务状态机、调度还原、实例登记与自然排序、进程属主隔离。"""

    @classmethod
    def setUpClass(cls):
        cls.db = repo.init(str(ROOT / 'rcpsp' / 'db' / 'test_rcpsp.db'))

    @classmethod
    def tearDownClass(cls):
        repo.dispose()
        for suffix in ('', '-wal', '-shm'):
            try:
                (ROOT / 'rcpsp' / 'db' / f'test_rcpsp.db{suffix}').unlink(missing_ok=True)
            except PermissionError:
                pass

    def test_run_task_state_machine(self):
        run = repo.create_run(kind='benchmark', name='单元实验', dataset='j30', algorithms=['serial'], seeds=[1])
        task_id = repo.add_tasks(run['id'], [dict(instance='j301_1.sm', algorithm='serial',
                                                 algorithm_name='串行调度', seed=1, parameters={},
                                                 activities=32)])[0]
        claimed = repo.claim_task()
        self.assertEqual(claimed['id'], task_id, '本进程创建的任务应能被领取')
        self.assertEqual(claimed['status'], 'running')
        repo.finish_task(task_id, status='completed', starts=[0] * 32, makespan=10, elapsed=0.2, gap=-1.0)
        self.assertEqual(repo.refresh_run(run['id'])['status'], 'completed')
        stored = repo.get_task(task_id)
        self.assertEqual(len(stored['starts']), 32)
        self.assertEqual(stored['makespan'], 10)
        self.assertIsNone(stored['solver_status'])
        self.assertTrue(repo.delete_run(run['id']))
        self.assertIsNone(repo.get_run(run['id']))

    def test_curve_is_downsampled(self):
        from rcpsp.db.models import downsample
        data = list(range(1000))
        out = downsample(data, 60)
        self.assertLessEqual(len(out), 62)
        self.assertEqual((out[0], out[-1]), (0, 999))
        self.assertEqual(downsample([1, 2, 3], 60), [1, 2, 3])

    def test_progress_reporting(self):
        import tempfile
        from rcpsp import progress
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / 'progress.json')
            previous = progress._PATH
            progress._PATH = path
            try:
                progress.advance(3, 10)
                data = json.loads(Path(path).read_text(encoding='utf-8'))
                self.assertEqual((data['phase'], data['current'], data['total'], data['unit']),
                                 ('evolve', 3, 10, 'gen'))
                progress.report('search', 1.5, 5, unit='sec', force=True)
                data = json.loads(Path(path).read_text(encoding='utf-8'))
                self.assertEqual((data['phase'], data['unit'], data['total']), ('search', 'sec', 5))
            finally:
                progress._PATH = previous

    def test_runner_progress_map(self):
        from rcpsp.runner import Runner
        runner = Runner(1)
        self.assertIsNone(runner.progress_for('missing'))
        runner.set_progress('task-1', {'phase': 'evolve', 'current': 5, 'total': 10, 'unit': 'gen'})
        self.assertEqual(runner.progress_for('task-1')['current'], 5)
        runner.clear_progress('task-1')
        self.assertIsNone(runner.progress_for('task-1'))

    def test_naive_datetime_is_utc_epoch(self):
        from datetime import datetime, timezone
        from rcpsp.db.models import epoch
        naive = datetime(2026, 1, 1, 12, 0, 0)
        aware = datetime(2026, 1, 1, 12, 0, 0, tzinfo=timezone.utc)
        self.assertEqual(epoch(naive), aware.timestamp())
        self.assertEqual(epoch(aware), aware.timestamp())
        self.assertIsNone(epoch(None))

    def test_list_counts_without_loading_tasks(self):
        """列表接口的 done/total 走聚合查询，必须与逐条任务统计一致。"""
        run = repo.create_run(kind='benchmark', name='计数实验', dataset='j30', algorithms=['serial'], seeds=[1, 2])
        ids = repo.add_tasks(run['id'], [dict(instance='j301_1.sm', algorithm='serial', seed=s) for s in (1, 2)])
        repo.finish_task(ids[0], status='completed', starts=[0] * 32, makespan=10)
        repo.cancel_task(ids[1])
        listed = next(r for r in repo.list_runs(50) if r['id'] == run['id'])
        self.assertEqual((listed['done'], listed['total']), (2, 2))
        counted = repo.get_run(run['id'], with_tasks=False)
        self.assertEqual((counted['done'], counted['total']), (2, 2))
        self.assertEqual(repo.solve_tasks([run['id']])[run['id']]['run_id'], run['id'])
        solve = repo.create_run(kind='solve', name='单次求解', text='x', algorithms=['serial'], seeds=[1])
        repo.add_tasks(solve['id'], [dict(instance='', algorithm='serial', seed=1)])
        self.assertEqual(repo.recent_solve_tasks(5)[0]['run_id'], solve['id'])
        repo.delete_run(run['id'])
        repo.delete_run(solve['id'])

    def test_cancel_is_not_overwritten(self):
        run = repo.create_run(kind='benchmark', name='取消测试', dataset='j30', algorithms=['serial'], seeds=[1])
        task_id = repo.add_tasks(run['id'], [dict(instance='j301_1.sm', algorithm='serial', seed=1)])[0]
        repo.claim_task()
        repo.cancel_task(task_id)
        repo.finish_task(task_id, status='completed', starts=[0] * 32, makespan=9)
        self.assertEqual(repo.get_task(task_id)['status'], 'cancelled', 'worker 不能覆盖已取消的任务')
        repo.delete_run(run['id'])

    def test_url_normalization_and_env_override(self):
        import os
        self.assertEqual(repo.normalize('db/x.db'), 'sqlite:///db/x.db')
        url = 'mysql+pymysql://rcpsp:secret@127.0.0.1:3308/rcpsp?charset=utf8mb4'
        self.assertEqual(repo.normalize(url), url)
        os.environ['RCPSP_DB_URL'] = url
        try:
            self.assertEqual(repo.default_url(), url)
        finally:
            del os.environ['RCPSP_DB_URL']
        masked = repo.mask_url(url)
        self.assertNotIn('secret', masked, '连接串输出必须隐藏密码')
        self.assertIn('***', masked)

    def test_config_url_building(self):
        from sqlalchemy.engine import make_url
        built = repo.url_from_config(dict(host='db.local', port=3308, user='rcpsp',
                                          password='p@ss word', database='rcpsp'))
        parsed = make_url(built)
        self.assertEqual((parsed.host, parsed.port, parsed.password, parsed.database),
                         ('db.local', 3308, 'p@ss word', 'rcpsp'))
        raw = 'mysql+pymysql://u:p@h:3306/db'
        self.assertEqual(repo.url_from_config(dict(url=raw)), raw)
        with self.assertRaises(RuntimeError):
            repo.url_from_config(dict(host='x'))
        with self.assertRaises(RuntimeError):
            repo.url_from_config(dict(user='u', database='d', password='CHANGE_ME'))

    def test_config_file_and_missing_config(self):
        import os
        import tempfile
        from unittest import mock
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'config.json'
            path.write_text(json.dumps(dict(host='h', port=3307, user='u', password='p', database='d')),
                            encoding='utf-8')
            self.assertEqual(repo.load_config(path)['host'], 'h')
            self.assertTrue(repo.url_from_config(repo.load_config(path)).startswith('mysql+pymysql://u:p@h:3307/d'))
            self.assertEqual(repo.load_config(Path(tmp) / 'missing.json'), {})
            with mock.patch.dict(os.environ, {'RCPSP_CONFIG': str(Path(tmp) / 'missing.json')}):
                os.environ.pop('RCPSP_DB_URL', None)
                with self.assertRaises(RuntimeError):
                    repo.default_url()

    def test_instance_registry_natural_order(self):
        repo.upsert_instances([dict(name=name, set='j30', activities=32, resources=4, known_best=None)
                               for name in ('j3010_1.sm', 'j302_1.sm', 'j301_2.sm', 'j301_1.sm')])
        names = [r['name'] for r in repo.list_instances('j30')]
        self.assertEqual(names, ['j301_1.sm', 'j301_2.sm', 'j302_1.sm', 'j3010_1.sm'],
                         '自然排序：j301_2 应排在 j3010_1 之前')
        self.assertEqual([r['name'] for r in repo.list_instances('j30', 'j301_')],
                         ['j301_1.sm', 'j301_2.sm'], '过滤是编号子串匹配（j301_ 不会命中 j3010_1）')


class OrToolsTests(unittest.TestCase):
    """OR-Tools 是可选依赖：装了就必须真能求解，没装就必须自动禁用。

    回归背景：CP-SAT 区间要求 end == start + size，早期实现写成 start + dur - 1，
    模型恒不可行，任何实例都只会报「OR-Tools 未找到可行解」。
    """

    @classmethod
    def setUpClass(cls):
        cls.registered = 'ortools' in ALGORITHMS
        try:
            import ortools  # noqa: F401
            cls.installed = True
        except ImportError:
            cls.installed = False

    def test_availability_follows_package(self):
        """注册表按可导入性开关，网页才不会显示能点却报错的选项。"""
        self.assertEqual(self.installed, self.registered)

    def test_small_instances_feasible(self):
        if not self.registered:
            self.skipTest('ortools 未安装（双击 windows/安装依赖.cmd）')
        import random
        from rcpsp.engine.algorithms import ortools_solve
        for seed in range(2):
            with self.subTest(seed=seed):
                p = parse_text(generate(12, 2, seed))
                raw = ortools_solve(p, dict(time=3), random.Random(seed))
                result = validate_result(p, raw)
                self.assertTrue(result['feasible'])
                self.assertGreaterEqual(result['makespan'], p['lower_bound'])
                self.assertIn(raw['status'], ('optimal', 'feasible'))
                self.assertLessEqual(raw['solver_bound'], result['makespan'])

    def test_original_instance_optimal(self):
        if not self.registered:
            self.skipTest('ortools 未安装（双击 windows/安装依赖.cmd）')
        import random
        from rcpsp.engine.algorithms import ortools_solve
        p = parse_text((ROOT/'examples/original.txt').read_text(encoding='utf-8-sig'))
        raw = ortools_solve(p, dict(time=2), random.Random(1))
        result = validate_result(p, raw)
        self.assertTrue(result['feasible'])
        self.assertLessEqual(result['makespan'], 200)


class LogSetupTests(unittest.TestCase):
    def test_default_log_location(self):
        self.assertEqual(logsetup.DEFAULT_LOG, ROOT / 'logs' / 'rcpsp-web.log')

    def test_log_file_level_and_format(self):
        logger = logging.getLogger('rcpsp')
        saved = logger.handlers[:]
        saved_level = logger.level
        for handler in saved:
            logger.removeHandler(handler)
        try:
            with tempfile.TemporaryDirectory() as tmp:
                try:
                    path = Path(tmp) / 'nested' / 'rcpsp.log'
                    with mock.patch.dict(os.environ, {'RCPSP_LOG_FILE': str(path), 'RCPSP_LOG_LEVEL': 'DEBUG'}):
                        logsetup.setup_logging()
                        logging.getLogger('rcpsp.test').info('hello-log')
                        logging.getLogger('rcpsp.test').debug('hello-debug')
                        for handler in logger.handlers:
                            handler.flush()
                    text = path.read_text(encoding='utf-8')
                    self.assertIn('hello-log', text)
                    self.assertIn('hello-debug', text)
                    self.assertIn('INFO', text)
                    self.assertIn('DEBUG', text)
                    self.assertIn('rcpsp.test', text)
                finally:
                    for handler in logger.handlers:
                        handler.close()
                    logger.handlers.clear()
        finally:
            for handler in logger.handlers:
                handler.close()
            logger.handlers.clear()
            logger.setLevel(saved_level)
            for handler in saved:
                logger.addHandler(handler)


class AuthTests(unittest.TestCase):
    """密码哈希、会话与限流的单元测试（不经过 HTTP）。"""

    def test_password_hash_roundtrip(self):
        encoded = auth.hash_password('correct horse battery')
        self.assertTrue(encoded.startswith('scrypt$'))
        self.assertNotIn('correct horse', encoded)
        self.assertTrue(auth.verify_password('correct horse battery', encoded))
        self.assertFalse(auth.verify_password('wrong password', encoded))
        self.assertFalse(auth.verify_password('x', 'not-a-hash'))

    def test_session_lifecycle(self):
        manager = auth.AuthManager(dict(username='me', password=auth.hash_password('long-password-123')))
        token = manager.create_session()
        self.assertEqual(manager.session_user(token), 'me')
        manager.destroy(token)
        self.assertIsNone(manager.session_user(token))
        self.assertIsNone(manager.session_user(''))

    def test_login_rate_limit_per_ip(self):
        manager = auth.AuthManager(dict(username='me', password=auth.hash_password('long-password-123')))
        for _ in range(auth.MAX_FAILS_PER_IP):
            self.assertFalse(manager.authenticate('me', 'bad-password', '203.0.113.5'))
        with self.assertRaises(auth.RateLimited):
            manager.authenticate('me', 'long-password-123', '203.0.113.5')
        self.assertTrue(manager.authenticate('me', 'long-password-123', '198.51.100.9'))

    def test_auth_file_roundtrip(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'auth.json'
            auth.save_settings('owner', 'a-very-long-password', path)
            settings = auth.load_settings(path)
            self.assertEqual(settings['username'], 'owner')
            self.assertTrue(auth.verify_password('a-very-long-password', settings['password']))
            if os.name != 'nt':
                self.assertEqual(path.stat().st_mode & 0o777, 0o600)
            self.assertIsNone(auth.load_settings(Path(tmp) / 'missing.json'))

    def test_server_refuses_without_auth_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, RCPSP_AUTH_FILE=str(Path(tmp) / 'missing.json'),
                       RCPSP_LOG_FILE=str(Path(tmp) / 'x.log'))
            proc = subprocess.run([sys.executable, '-m', 'rcpsp.server', '--port', '0',
                                   '--db', str(Path(tmp) / 'x.db')],
                                  cwd=ROOT, env=env, capture_output=True, timeout=30)
        self.assertNotEqual(proc.returncode, 0, '没有登录配置时必须拒绝启动')


class ApiTests(unittest.TestCase):
    AUTH_USER = 'tester'
    AUTH_PASSWORD = 'test-password-123'

    @classmethod
    def setUpClass(cls):
        sock = socket.socket(); sock.bind(('127.0.0.1', 0)); port = sock.getsockname()[1]; sock.close()
        cls.base = f'http://127.0.0.1:{port}'
        # 用独立 db 文件，避免测试记录混进用户真实的 db/rcpsp.db
        cls.db = str(ROOT / 'rcpsp' / 'db' / 'test_api.db')
        cls.auth_file = ROOT / 'rcpsp' / 'db' / 'test_auth.json'
        cls.log_file = Path(tempfile.gettempdir()) / f'rcpsp-test-{os.getpid()}-{port}.log'
        auth.save_settings(cls.AUTH_USER, cls.AUTH_PASSWORD, cls.auth_file)
        env = dict(os.environ, RCPSP_AUTH_FILE=str(cls.auth_file), RCPSP_LOG_FILE=str(cls.log_file))
        cls.server = subprocess.Popen([sys.executable, '-m', 'rcpsp.server', '--port', str(port), '--db', cls.db],
                                      cwd=ROOT, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        cls.jar = http.cookiejar.CookieJar()
        cls.opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(cls.jar))
        for _ in range(100):
            try:
                with urllib.request.urlopen(cls.base + '/api/health', timeout=5) as response:
                    response.read()
                break
            except OSError:
                time.sleep(.05)
        else:
            raise RuntimeError('HTTP server failed to start')
        cls.login()

    @classmethod
    def login(cls):
        data = urllib.parse.urlencode(dict(username=cls.AUTH_USER, password=cls.AUTH_PASSWORD)).encode()
        request = urllib.request.Request(cls.base + '/login', data=data,
                                         headers={'Content-Type': 'application/x-www-form-urlencoded'})
        with cls.opener.open(request, timeout=10) as response:
            response.read()

    @classmethod
    def tearDownClass(cls):
        cls.server.terminate(); cls.server.wait(timeout=5)
        for suffix in ('', '-wal', '-shm'):
            for _ in range(10):          # Windows 上 WAL 句柄释放有延迟，重试几次
                try:
                    Path(cls.db + suffix).unlink(missing_ok=True)
                    break
                except PermissionError:
                    time.sleep(0.1)
        cls.auth_file.unlink(missing_ok=True)
        for _ in range(10):
            try:
                cls.log_file.unlink(missing_ok=True)
                break
            except PermissionError:
                time.sleep(0.1)

    @classmethod
    def request(cls, path, body=None):
        req = urllib.request.Request(cls.base+path, data=None if body is None else json.dumps(body).encode(),
                                     headers={'Content-Type': 'application/json'})
        with cls.opener.open(req, timeout=5) as response:
            return json.load(response)

    def wait_job(self, job_id):
        for _ in range(300):
            job = self.request('/api/jobs/'+job_id)
            if job['status'] not in ['running', 'queued']:
                return job
            time.sleep(.05)
        self.fail('Task did not complete')

    def create(self, algorithm='serial', iterations=3):
        params = {} if algorithm == 'serial' else dict(pop_size=6, iteration_num=iterations, mutation_pro=.05)
        return self.request('/api/jobs', dict(text=generate(12, 2, 42), algorithm=algorithm, parameters=params, seed=42))['id']

    def test_request_id_header(self):
        """每个响应都带 X-Request-ID，方便把浏览器请求和日志对应起来。"""
        with self.opener.open(self.base + '/api/health', timeout=5) as response:
            request_id = response.headers.get('X-Request-ID')
            self.assertTrue(request_id)
            self.assertEqual(len(request_id), 8)

    def test_auth_flow(self):
        """未登录被拦截、错误密码拒绝、正确密码进站、退出后会话失效。"""
        with urllib.request.urlopen(self.base + '/login', timeout=5) as response:
            self.assertEqual(response.status, 200)
            self.assertIn('no-store', response.headers.get('Cache-Control', ''))
            self.assertIn("default-src 'none'", response.headers.get('Content-Security-Policy', ''))
        with self.assertRaises(urllib.error.HTTPError) as caught:
            urllib.request.urlopen(self.base + '/api/history', timeout=5)
        self.assertEqual(caught.exception.code, 401)
        with urllib.request.urlopen(self.base + '/', timeout=5) as response:
            self.assertIn('/login', response.geturl())

        bad = urllib.request.Request(self.base + '/login',
                                     data=urllib.parse.urlencode(
                                         dict(username=self.AUTH_USER, password='wrong-password')).encode(),
                                     headers={'Content-Type': 'application/x-www-form-urlencoded'})
        with self.assertRaises(urllib.error.HTTPError) as caught:
            urllib.request.urlopen(bad, timeout=5)
        self.assertEqual(caught.exception.code, 401)

        jar = http.cookiejar.CookieJar()
        opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
        good = urllib.request.Request(self.base + '/login',
                                      data=urllib.parse.urlencode(
                                          dict(username=self.AUTH_USER, password=self.AUTH_PASSWORD)).encode(),
                                      headers={'Content-Type': 'application/x-www-form-urlencoded'})
        with opener.open(good, timeout=5) as response:
            self.assertEqual(response.status, 200)
        self.assertIn(auth.SESSION_COOKIE, {cookie.name for cookie in jar})
        with opener.open(self.base + '/api/history', timeout=5) as response:
            self.assertEqual(response.status, 200)

        logout = urllib.request.Request(self.base + '/logout', data=b'', method='POST',
                                        headers={'Content-Type': 'application/x-www-form-urlencoded'})
        with opener.open(logout, timeout=5) as response:
            response.read()
        with self.assertRaises(urllib.error.HTTPError) as caught:
            opener.open(self.base + '/api/history', timeout=5)
        self.assertEqual(caught.exception.code, 401)

    def test_batch_rejects_unknown_instance(self):
        from urllib.error import HTTPError
        with self.assertRaises(HTTPError) as ctx:
            self.request('/api/runs', dict(name='坏实例', set='j30', names=['nope.sm'],
                                           algorithms=['serial'], seeds=[1], timeout=5, workers=1))
        self.assertEqual(ctx.exception.code, 400)
        self.assertIn('没有这些实例', json.loads(ctx.exception.read().decode('utf-8'))['error'])

    def test_concurrent_jobs(self):
        first = self.create(); second = self.create()
        a = self.wait_job(first); b = self.wait_job(second)
        self.assertEqual(a['status'], 'completed', a)
        self.assertEqual(b['status'], 'completed', b)
        self.assertEqual(a['result']['starts'], b['result']['starts'])
        self.assertTrue(a['result']['feasible'])

    def test_cancel(self):
        from rcpsp.engine.algorithms import ALGORITHMS
        if 'ga_list' not in ALGORITHMS:
            self.skipTest('GA-List not available')
        job_id = self.create('ga_list', iterations=10000)
        response = self.request('/api/jobs/'+job_id+'/cancel', {})
        self.assertEqual(response['status'], 'cancelled')
        self.assertEqual(self.wait_job(job_id)['status'], 'cancelled')

    def test_bad_input_rejected(self):
        with self.assertRaises(urllib.error.HTTPError) as caught:
            self.request('/api/jobs', dict(text='1', algorithm='serial'))
        self.assertEqual(caught.exception.code, 400)

    def test_unknown_algorithm_rejected(self):
        """Bogus algorithm ids must be rejected with 400, never silently substituted."""
        with self.assertRaises(urllib.error.HTTPError) as caught:
            self.request('/api/jobs', dict(text=generate(8, 2, 42), algorithm='no_such_algorithm',
                                           parameters={}, seed=42))
        self.assertEqual(caught.exception.code, 400)

    def test_unavailable_algorithm_rejected(self):
        """Catalog 标记为不可用的算法（例如未装 ortools 包）必须 400，而不是跑别的算法顶替。"""
        unavailable = [c['id'] for c in self.request('/api/algorithms')['algorithms'] if not c['available']]
        for algo in unavailable:
            with self.subTest(algorithm=algo):
                with self.assertRaises(urllib.error.HTTPError) as caught:
                    self.request('/api/jobs', dict(text=generate(8, 2, 42), algorithm=algo,
                                                   parameters={}, seed=42))
                self.assertEqual(caught.exception.code, 400)

    def test_ortools_via_api(self):
        """HTTP 端到端跑一次 CP-SAT：进程隔离 + 结果复核 + 参数映射都要正常。"""
        if 'ortools' not in ALGORITHMS:
            self.skipTest('ortools 未安装（双击 windows/安装依赖.cmd）')
        job_id = self.request('/api/jobs', dict(text=generate(12, 2, 42), algorithm='ortools',
                                                parameters=dict(time=1), seed=42))['id']
        job = self.wait_job(job_id)
        self.assertEqual(job['status'], 'completed', job)
        self.assertTrue(job['result']['feasible'])
        self.assertIn(job['result']['status'], ('optimal', 'feasible'))
        self.assertGreaterEqual(job['result']['makespan'], job['result']['lower_bound'])

    def test_ga_list_via_api(self):
        """Test that GA-List runs successfully through the HTTP API."""
        job = self.wait_job(self.create('ga_list', iterations=5))
        self.assertEqual(job['status'], 'completed', job)
        self.assertEqual(job['result']['engine'], 'python')
        self.assertTrue(job['result']['feasible'])

    def test_psplib_via_api(self):
        """/api/validate 自动识别 PSPLIB 并附带论文已知最优；任务也能直接跑该实例。"""
        text = (ROOT/'examples/psplib/j301_1.sm').read_text(encoding='utf-8')
        project = self.request('/api/validate', dict(text=text, name='j301_1.sm'))['project']
        self.assertEqual(project['format'], 'psplib')
        self.assertEqual(project['instance'], 'j301_1.sm')
        self.assertEqual(project['known_best'], 43)
        job = self.wait_job(self.request('/api/jobs', dict(text=text, name='j301_1.sm',
                                                          algorithm='serial', parameters={}, seed=7))['id'])
        self.assertEqual(job['status'], 'completed', job)
        self.assertTrue(job['result']['feasible'])

    def test_psplib_dataset_browser_api(self):
        """/api/instances 索引标准测试集，/api/instance 只允许读该集合内的 .sm 文件。"""
        sets = self.request('/api/instances')['sets']
        if not sets:
            self.skipTest('本机没有 PSPLIB 数据集目录（可设 RCPSP_PSPLIB）')
        self.assertIn('j30', {s['id'] for s in sets})
        items = self.request('/api/instances?set=j30')['items']
        self.assertEqual(items[0]['name'], 'j301_1.sm')
        self.assertEqual(items[0]['activities'], 32)
        self.assertEqual(items[0]['known_best'], 43)
        self.assertEqual(parse_any(self.request('/api/instance?set=j30&name=j301_1.sm')['text'])['n'], 32)
        for bad in ('../../server.py', 'j301_1.txt', ''):
            with self.subTest(name=bad), self.assertRaises(urllib.error.HTTPError) as caught:
                self.request('/api/instance?set=j30&name=' + bad)
            self.assertEqual(caught.exception.code, 400)

    def test_benchmark_api(self):
        """批量基准：N 实例 × M 算法 → 逐行结果 + 汇总 + CSV。"""
        if not self.request('/api/instances')['sets']:
            self.skipTest('本机没有 PSPLIB 数据集目录（可设 RCPSP_PSPLIB）')
        names = [i['name'] for i in self.request('/api/instances?set=j30')['items'][:3]]
        bench_id = self.request('/api/benchmarks', dict(set='j30', names=names, algorithms=['serial', 'parallel'],
                                                        seed=7, timeout=20))['id']
        deadline = time.time() + 90
        while time.time() < deadline:
            data = self.request('/api/benchmarks/' + bench_id)
            if data['status'] in ('completed', 'failed', 'cancelled'):
                break
            time.sleep(.3)
        self.assertEqual(data['status'], 'completed', data)
        self.assertEqual(len(data['rows']), 6)
        self.assertEqual({s['algorithm'] for s in data['summary']}, {'serial', 'parallel'})
        for row in data['rows']:
            with self.subTest(instance=row['instance'], algorithm=row['algorithm']):
                self.assertIsNone(row.get('error'), row)
                self.assertIn(row['status'], ('heuristic', 'optimal', 'feasible'))
                self.assertGreaterEqual(row['makespan'], row['lower_bound'])
                self.assertIsNotNone(row['gap'])
        with self.opener.open(f'{self.base}/api/benchmarks/{bench_id}/csv', timeout=10) as response:
            self.assertIn('text/csv', response.headers.get('Content-Type'))
            csv = response.read().decode('utf-8-sig')
        self.assertEqual(len([line for line in csv.splitlines() if line.strip()]), 7)
        with self.assertRaises(urllib.error.HTTPError) as caught:
            self.request('/api/benchmarks', dict(set='j99', names=names, algorithms=['serial']))
        self.assertEqual(caught.exception.code, 400)

    def test_check_endpoint_accepts_and_rejects(self):
        """/api/check 供甘特图拖拽微调做即时校验。"""
        import random
        text = generate(12, 2, 42)
        project = self.request('/api/validate', dict(text=text))['project']
        rejected = self.request('/api/check', dict(text=text, starts=[0] * project['n']))
        self.assertFalse(rejected['ok'])
        raw = python_ga_list(project, dict(pop_size=6, iteration_num=3, mutation_pro=.1), random.Random(3))
        accepted = self.request('/api/check', dict(text=text, starts=raw['starts']))
        self.assertTrue(accepted['ok'], accepted)
        self.assertEqual(accepted['makespan'], raw['makespan'])
        shifted = raw['starts'][:]
        shifted[1] += 1000
        self.assertFalse(self.request('/api/check', dict(text=text, starts=shifted))['ok'])

    def test_instances_rescan_api(self):
        """重新扫描实例库：曾因函数内 `from db.migrate` 未随包重构更新而 500。

        完整 PSPLIB 数据集不在仓库里（只有 examples/psplib 的样例），
        所以 CI 上扫描结果为空是正常的：接口不 500 即可，有数据集时再核对数量。
        """
        data = self.request('/api/instances/rescan', {})
        self.assertIn('stats', data)
        if not data['indexed']:
            self.skipTest('本机没有 PSPLIB 数据集目录（可设 RCPSP_PSPLIB）')
        found = {s['id'] for s in self.request('/api/instances')['sets']}
        self.assertEqual(set(data['indexed']), found, '入库的数据集应与磁盘上可扫描到的一致')
        if 'j30' in found:
            self.assertEqual(data['indexed']['j30'], 480, '完整 j30 数据集应为 480 个实例')

    def test_static_etag_revalidation(self):
        """静态资源带 ETag，改完前端刷新即可生效（不再需要手动强刷）。"""
        req = urllib.request.Request(self.base + '/testcenter.js')
        with self.opener.open(req, timeout=10) as response:
            etag = response.headers.get('ETag')
            self.assertTrue(etag)
            self.assertEqual(response.status, 200)
        again = urllib.request.Request(self.base + '/testcenter.js', headers={'If-None-Match': etag})
        with self.assertRaises(urllib.error.HTTPError) as caught:   # urllib 把 304 当异常抛出
            self.opener.open(again, timeout=10)
        self.assertEqual(caught.exception.code, 304)

    def test_history_persistence(self):
        job = self.wait_job(self.create('serial'))
        history = self.request('/api/history')['history']
        self.assertTrue(history, '完成的任务应写入历史')
        self.assertNotIn('text', history[0])
        entry = self.request('/api/history/' + history[0]['id'])
        self.assertEqual(entry['result']['makespan'], job['result']['makespan'])
        self.assertIn('text', entry)
        with self.assertRaises(urllib.error.HTTPError) as caught:
            self.request('/api/history/nope')
        self.assertEqual(caught.exception.code, 404)


if __name__ == '__main__':
    unittest.main()