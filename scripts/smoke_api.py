"""接口冒烟自检：启动服务后运行，覆盖只读接口、求解、实验、旧别名与实例库重扫。

用法：
    python scripts/smoke_api.py --user admin --password '你的密码'
    python scripts/smoke_api.py --base http://127.0.0.1:8766
    RCPSP_USER / RCPSP_PASSWORD 也可以提供账号
    python scripts/smoke_api.py --read-only        # 跳过会写库的检查

服务启用了单用户登录，脚本会先登录再检查。任何 5xx、导入错误或状态不符
都会列出来并以退出码 1 结束，适合放进发布前检查。
"""
from __future__ import annotations

import argparse
import http.cookiejar
import json
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

FAILS: list[str] = []
OPENER = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()))


def login(base, user, password) -> int:
    data = urllib.parse.urlencode(dict(username=user, password=password)).encode()
    request = urllib.request.Request(base + '/login', data=data,
                                     headers={'Content-Type': 'application/x-www-form-urlencoded'})
    try:
        with OPENER.open(request, timeout=30) as response:
            response.read()
            return response.status
    except urllib.error.HTTPError as exc:
        return exc.code


def call(base, method, path, body=None, raw=False):
    request = urllib.request.Request(
        base + path, method=method,
        data=None if body is None else json.dumps(body).encode(),
        headers={'Content-Type': 'application/json'})
    try:
        with OPENER.open(request, timeout=120) as response:
            return response.status, (response.read() if raw else json.load(response))
    except urllib.error.HTTPError as exc:
        return exc.code, exc.read()[:200].decode('utf-8', 'replace')
    except Exception as exc:  # noqa: BLE001
        return -1, f'{type(exc).__name__}: {exc}'


def expect(base, method, path, body=None, codes=(200,), raw=False):
    status, data = call(base, method, path, body, raw)
    ok = status in codes
    print(f"{'OK ' if ok else 'ERR'} {method:4} {path} -> {status}")
    if not ok:
        FAILS.append(f'{method} {path} -> {status}: {str(data)[:200]}')
    return status, data


def wait_job(base, path, terminal=('completed', 'failed', 'cancelled'), limit=120):
    view = {}
    for _ in range(limit):
        _, view = call(base, 'GET', path)
        if view.get('status') in terminal:
            break
        time.sleep(0.3)
    return view


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description='RCPSP Web 接口冒烟自检')
    parser.add_argument('--base', default='http://127.0.0.1:8765')
    parser.add_argument('--user', default=os.environ.get('RCPSP_USER', ''))
    parser.add_argument('--password', default=os.environ.get('RCPSP_PASSWORD', ''))
    parser.add_argument('--read-only', action='store_true', help='跳过写库的检查')
    args = parser.parse_args(argv)
    base = args.base.rstrip('/')

    expect(base, 'GET', '/api/health')
    if not args.user or not args.password:
        print('需要登录账号：--user / --password，或设置 RCPSP_USER / RCPSP_PASSWORD')
        return 1
    code = login(base, args.user, args.password)
    print(f"{'OK ' if code == 200 else 'ERR'} POST /login -> {code}")
    if code != 200:
        FAILS.append(f'login failed -> {code}')
        print('\n===== 结果 =====\n登录失败，后续检查已跳过')
        return 1

    # 只读
    expect(base, 'GET', '/api/algorithms')
    expect(base, 'GET', '/api/example')
    expect(base, 'GET', '/api/psplib-example')
    expect(base, 'GET', '/api/instances')
    _, sets = expect(base, 'GET', '/api/instances?set=j30&q=j301_')
    instance = sets['items'][0]['name'] if sets.get('items') else 'j301_1.sm'
    expect(base, 'GET', f'/api/instance?set=j30&name={instance}')
    expect(base, 'GET', '/api/instance?set=j30&name=../../rcpsp/server.py', codes=(400,))
    expect(base, 'GET', '/api/runs?limit=5')
    expect(base, 'GET', '/api/benchmarks')
    expect(base, 'GET', '/api/history?limit=5')
    expect(base, 'GET', '/', raw=True)
    for asset in ('/app.js', '/testcenter.js', '/style.css'):
        expect(base, 'GET', asset, raw=True)

    _, sample = call(base, 'GET', '/api/psplib-example')
    text = sample['text']
    expect(base, 'POST', '/api/validate', dict(text=text, name='j301_1.sm'))
    expect(base, 'POST', '/api/check', dict(text=text, starts=[0] * 32))
    expect(base, 'POST', '/api/check', dict(text=text, starts=[0] * 5), codes=(400,))
    expect(base, 'POST', '/api/generate', dict(activities=12, resources=2, seed=7))

    if args.read_only:
        print('\n(只读模式，跳过写库检查)')
    else:
        _, job = expect(base, 'POST', '/api/jobs', dict(text=text, name='j301_1.sm', algorithm='serial',
                                                        parameters={}, seed=1), codes=(202,))
        view = wait_job(base, '/api/jobs/' + job['id'])
        print('   solve:', view.get('status'), (view.get('result') or {}).get('makespan'))
        if view.get('status') != 'completed':
            FAILS.append(f"solve failed: {view.get('error')}")
        if job.get('run_id'):
            expect(base, 'POST', f"/api/runs/{job['run_id']}/delete", {})

        _, run = expect(base, 'POST', '/api/runs', dict(
            name='冒烟实验', set='j30', names=[instance], algorithms=['serial'], seeds=[1],
            timeout=20, workers=2), codes=(202,))
        detail = wait_job(base, '/api/runs/' + run['id'])
        print('   run:', detail.get('status'), f"{detail.get('done')}/{detail.get('total')}")
        if detail.get('status') != 'completed':
            FAILS.append(f"run failed: {detail.get('error')}")
        expect(base, 'GET', f"/api/runs/{run['id']}/csv", raw=True)
        expect(base, 'POST', f"/api/runs/{run['id']}/delete", {})

        _, legacy = expect(base, 'POST', '/api/benchmarks', dict(
            set='j30', names=[instance], algorithms=['serial'], parameters={}, seed=1, timeout=20), codes=(202,))
        bench = wait_job(base, '/api/benchmarks/' + legacy['id'])
        print('   legacy bench:', bench.get('status'))
        if bench.get('status') != 'completed':
            FAILS.append(f"legacy benchmark failed: {bench.get('error')}")
        expect(base, 'GET', f"/api/benchmarks/{legacy['id']}/csv", raw=True)
        expect(base, 'POST', f"/api/benchmarks/{legacy['id']}/delete", {})

        status, rescan = expect(base, 'POST', '/api/instances/rescan', {})
        if status == 200:
            print('   rescan:', rescan.get('indexed'))

    print('\n===== 结果 =====')
    if FAILS:
        print(f'发现 {len(FAILS)} 个问题:')
        for item in FAILS:
            print(' -', item)
        return 1
    print('全部通过')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())