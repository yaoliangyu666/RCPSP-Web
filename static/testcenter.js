'use strict';
/* 测试中心：批量实验（实例 × 算法 × 种子）与 PSPLIB 实例库管理。
   复用 app.js 暴露的全局工具：$、api、handle、log、toast、download、mkTable、svgElement、svgText、state、colors。 */
const TC = (() => {
  const st = { runs: [], current: null, timer: null, sets: [], algos: ['ortools'], cache: {}, tab: 'runs' };
  const PANES = { runs: 'tcPaneRuns', detail: 'tcPaneDetail', instances: 'tcPaneInstances' };
  function showPane(name) {
    st.tab = name;
    for (const [key, id] of Object.entries(PANES)) $(id).hidden = key !== name;
    for (const button of document.querySelectorAll('[data-tctab]')) {
      const on = button.dataset.tctab === name;
      button.classList.toggle('selected', on);
      button.setAttribute('aria-selected', on ? 'true' : 'false');
    }
  }

  const usable = () => (state.algorithms || []).filter(a => a.available);
  const pct = (a, b) => (b ? Math.round((a / b) * 100) : 0);
  const when = ts => (ts ? new Date(ts * 1000).toLocaleString('zh-CN', { hour12: false }) : '—');
  const STATUS = { queued: '排队中', running: '运行中', completed: '已完成', failed: '失败', cancelled: '已取消' };
  const SOLVER = { optimal: '已证明最优', feasible: '可行解', heuristic: '启发式' };
  const pillClass = s => ({ optimal: 'ok', feasible: 'warn', heuristic: 'muted' }[s] || 'muted');

  function preview() {
    const count = Math.min(200, Math.max(1, Number($('tcCount').value) || 1));
    const named = $('tcNames').value.split(',').map(s => s.trim()).filter(Boolean).length;
    const seeds = $('tcSeeds').value.split(',').map(s => s.trim()).filter(Boolean).length || 1;
    const cells = (named || count) * st.algos.length * seeds;
    $('tcSubmit').disabled = !st.algos.length || cells < 1 || cells > 600;
    $('tcPreview').textContent = `${named ? named + ' 个指定实例' : '前 ' + count + ' 个实例'} × ${st.algos.length} 算法 × ${seeds} 种子 = ${cells} 个任务`;
  }

  function renderAlgos() {
    $('tcAlgos').replaceChildren(...usable().map(a => {
      const chip = document.createElement('button');
      chip.type = 'button';
      chip.className = 'chip' + (st.algos.includes(a.id) ? ' on' : '');
      chip.textContent = a.name.split(' · ')[0].replace(/（.*$/, '');
      chip.title = a.name;
      chip.onclick = () => {
        const i = st.algos.indexOf(a.id);
        if (i >= 0) st.algos.splice(i, 1); else st.algos.push(a.id);
        renderAlgos(); preview();
      };
      return chip;
    }));
    preview();
  }

  async function loadStats() {
    const [health, inst] = await Promise.all([api('/api/health'), api('/api/instances')]);
    $('tcStatRuns').textContent = health.db.runs;
    $('tcStatTasks').textContent = health.db.tasks;
    $('tcStatInstances').textContent = health.db.instances;
    $('tcStatWorkers').textContent = health.workers;
    $('tcDb').textContent = `MySQL · ${health.db.runs} 实验 / ${health.db.tasks} 任务`;
    const stats = inst.stats || [];
    $('tcInstStats').replaceChildren(...stats.map(s => {
      const tile = document.createElement('div'); tile.className = 'stat-tile';
      tile.innerHTML = '';
      const num = document.createElement('b'); num.textContent = s.count;
      const name = document.createElement('span'); name.textContent = s.dataset;
      const sub = document.createElement('i'); sub.textContent = `${s.missing_best ? s.missing_best + ' 条缺最优' : '已知最优齐全'}`;
      tile.append(num, name, sub);
      return tile;
    }));
  }

  async function loadSets() {
    const data = await api('/api/instances');
    st.sets = data.sets || [];
    const options = st.sets.map(s => Object.assign(document.createElement('option'), {
      value: s.id, textContent: `${s.id} · ${s.count}` }));
    const select = $('tcSet'); const keep = select.value;
    select.replaceChildren(...options.map(o => o.cloneNode(true)));
    if (keep) select.value = keep;
    const instSelect = $('tcInstSet'); const keepInst = instSelect.value;
    instSelect.replaceChildren(...options);
    instSelect.value = st.sets.some(s => s.id === keepInst) ? keepInst : select.value;
  }

  async function names() {
    const set = $('tcSet').value || (st.sets[0] && st.sets[0].id);
    const manual = $('tcNames').value.split(',').map(s => s.trim()).filter(Boolean);
    if (manual.length) return manual;
    if (!st.cache[set]) {
      const data = await api('/api/instances?set=' + encodeURIComponent(set));
      st.cache[set] = data.items;
    }
    const count = Math.min(200, Math.max(1, Number($('tcCount').value) || 1));
    return st.cache[set].slice(0, count).map(i => i.name);
  }

  async function submit() {
    const list = await names();
    if (!list.length) throw Error('没有可用实例');
    const seeds = $('tcSeeds').value.split(',').map(s => parseInt(s.trim(), 10)).filter(n => Number.isInteger(n) && n >= 0);
    const parameters = { ortools: { time: Math.max(1, Number($('tcOrTime').value) || 3) } };
    const data = await api('/api/runs', {
      name: $('tcName').value.trim() || `${$('tcSet').value} 批量实验`,
      set: $('tcSet').value || (st.sets[0] && st.sets[0].id),
      names: list, algorithms: st.algos, seeds: seeds.length ? seeds : [42], parameters,
      timeout: Math.max(1, Number($('tcTimeout').value) || 10),
      workers: Math.max(1, Math.min(16, Number($('tcWorkers').value) || 4)),
    });
    log(`测试中心已提交实验：${list.length} 实例 × ${st.algos.length} 算法 × ${seeds.length || 1} 种子。`);
    st.cache = {};
    await loadRuns(); await openRun(data.id); await loadStats();
  }

  async function loadRuns() {
    st.runs = (await api('/api/runs?limit=50')).runs;
    $('tcRunCount').textContent = `${st.runs.length} 个`;
    $('tcRuns').replaceChildren(...st.runs.map(run => {
      const card = document.createElement('button');
      card.type = 'button';
      card.className = 'run-card' + (st.current && st.current.id === run.id ? ' on' : '');
      const bar = document.createElement('span'); bar.className = 'run-stripe ' + run.status;
      const body = document.createElement('span'); body.className = 'run-body';
      const head = document.createElement('span'); head.className = 'run-head';
      const title = document.createElement('strong'); title.textContent = run.name || run.id.slice(0, 8);
      const pill = document.createElement('span'); pill.className = 'pill ' + run.status; pill.textContent = STATUS[run.status] || run.status;
      head.append(title, pill);
      const meta = document.createElement('small');
      meta.textContent = `${when(run.created)} · ${run.dataset || '内联'} · ${run.algorithms.length} 算法 × ${(run.seeds || []).length} 种子`;
      const live = run.live || {};
      const ratio = Math.min(1, ((run.done || 0) + (live.partial || 0)) / Math.max(1, run.total || 1));
      if (live.running) meta.textContent += ` · ${Math.round(ratio * 100)}% · ${live.running} 个运行中`;
      const progress = document.createElement('span'); progress.className = 'run-progress';
      const fill = document.createElement('i'); fill.style.width = (ratio * 100).toFixed(1) + '%';
      progress.append(fill);
      body.append(head, meta, progress);
      card.append(bar, body);
      card.onclick = handle(async () => { await openRun(run.id); });
      return card;
    }));
    if (!st.runs.length) {
      const empty = document.createElement('div'); empty.className = 'tc-empty small';
      empty.innerHTML = '<span>▤</span><p>还没有实验记录，提交一个试试。</p>';
      $('tcRuns').append(empty);
    }
  }

  async function openRun(id, opts = {}) {
    if (opts.poll && document.hidden) {
      clearTimeout(st.timer);
      st.timer = setTimeout(() => openRun(id, { focus: false, poll: true }).catch(e => toast(e.message)), 3000);
      return;
    }
    const focus = opts.focus !== false;
    const light = opts.poll === true;
    st.current = await api('/api/runs/' + id + (light ? '?curves=0' : ''));
    if (light && !['queued', 'running'].includes(st.current.status)) {
      st.current = await api('/api/runs/' + id);
    }
    if (focus) showPane('detail');
    if (st.tab === 'detail') renderDetail();
    clearTimeout(st.timer);
    const active = ['queued', 'running'].includes(st.current.status);
    st.polls = (st.polls || 0) + 1;
    if (!active) {
      renderDetail();
      await loadRuns();
    } else if (st.polls % 4 === 0) {
      await loadRuns();
    }
    if (active) {
      st.timer = setTimeout(() => openRun(id, { focus: false, poll: true }).catch(e => toast(e.message)), 1500);
    }
  }

  function kpis(run) {
    const done = run.tasks.filter(t => t.status === 'completed');
    const best = (run.summary || []).find(s => s.ok) || null;
    const gaps = done.map(t => t.gap).filter(g => g !== null && g !== undefined);
    const avgGap = gaps.length ? (gaps.reduce((a, b) => a + b, 0) / gaps.length) : null;
    const avgTime = done.length ? done.reduce((a, t) => a + (t.elapsed || 0), 0) / done.length : null;
    return [
      ['任务', `${done.length}/${run.total}`, '成功 / 总数'],
      ['覆盖实例', new Set(run.tasks.map(t => t.instance || '内联')).size, '去重后的实例数'],
      ['平均差距', avgGap === null ? '—' : avgGap.toFixed(2) + '%', best ? `最佳：${best.label}` : '相对已知最优'],
      ['平均耗时', avgTime === null ? '—' : avgTime.toFixed(2) + 's', run.total ? `并发 ${run.workers}` : '—'],
    ];
  }

  function fmtEta(seconds) {
    if (seconds === null || seconds === undefined) return '—';
    if (seconds < 60) return Math.max(1, Math.round(seconds)) + 's';
    const minutes = Math.floor(seconds / 60);
    return `${minutes}m${Math.round(seconds % 60)}s`;
  }

  function liveProgress(run) {
    const tasks = run.tasks || [];
    const total = Math.max(1, run.total || tasks.length || 1);
    let done = 0, partial = 0, running = 0, sum = 0, counted = 0;
    for (const t of tasks) {
      if (['completed', 'failed', 'cancelled'].includes(t.status)) done++;
      if (t.status === 'running') {
        running++;
        const p = t.progress;
        if (p && p.total > 0 && p.current !== null && p.current !== undefined) {
          partial += Math.min(1, p.current / p.total);
        }
      }
      if (t.status === 'completed' && t.elapsed > 0) { sum += t.elapsed; counted++; }
    }
    const ratio = Math.min(1, (done + partial) / total);
    const remaining = Math.max(0, total - done - partial);
    let eta = counted ? (sum / counted) * remaining : null;
    if (eta === null && running && run.started && ratio > 0.005) {
      const elapsed = Date.now() / 1000 - run.started;
      eta = Math.max(0, elapsed * (1 - ratio) / ratio);
    }
    return { ratio, done, total, running, eta };
  }

  function taskStateText(t) {
    const p = t.progress;
    const pctValue = p && p.total > 0 && p.current !== null && p.current !== undefined
      ? Math.round(Math.min(1, p.current / p.total) * 100) : null;
    if (t.status === 'running') return pctValue === null ? '运行中…' : `运行中 ${pctValue}%`;
    return SOLVER[t.solver_status] || { queued: '排队中', running: '运行中', failed: '失败' }[t.status] || t.solver_status;
  }

  function renderDetail() {
    const box = $('tcDetail'); const run = st.current; const actions = $('tcDetailActions');
    box.replaceChildren(); actions.replaceChildren();
    if (!run) {
      const empty = document.createElement('div'); empty.className = 'tc-empty';
      empty.innerHTML = '<span>▤</span><p>从上方选择一个实验查看汇总，或先提交一个新实验。</p>';
      box.append(empty); return;
    }
    const badge = $('tcDetailStatus');
    $('tcDetailTitle').textContent = run.name || run.id.slice(0, 8);
    $('tcDetailTitle').title = run.name || run.id;
    badge.textContent = STATUS[run.status] || run.status;
    badge.className = 'badge ' + (run.status === 'completed' ? '' : run.status === 'failed' ? 'error' : 'neutral');

    if (['queued', 'running'].includes(run.status)) {
      const stop = document.createElement('button');
      stop.className = 'button secondary mini'; stop.textContent = '■ 取消';
      stop.onclick = handle(async () => { await api(`/api/runs/${run.id}/cancel`, {}); await openRun(run.id); });
      actions.append(stop);
    }
    const csv = document.createElement('button');
    csv.className = 'button secondary mini'; csv.textContent = '↓ CSV';
    csv.onclick = async () => {
      const res = await fetch(`/api/runs/${run.id}/csv`);
      if (!res.ok) {
        if (res.status === 401) location.replace('/login');
        toast('下载失败，请重试');
        return;
      }
      download(`rcpsp-run-${run.dataset || 'inline'}.csv`, await res.text(), 'text/csv;charset=utf-8');
    };
    const del = document.createElement('button');
    del.className = 'button secondary mini danger'; del.textContent = '🗑 删除';
    del.onclick = handle(async () => {
      if (!await askConfirm({ title: '删除实验', message: '将删除该实验及其全部任务记录，操作不可撤销。', confirmText: '删除实验' })) return;
      await api(`/api/runs/${run.id}/delete`, {});
      st.current = null; renderDetail(); await loadRuns(); await loadStats();
    });
    actions.append(csv, del);

    const head = document.createElement('div'); head.className = 'tc-detail-head';
    const meta = document.createElement('span'); meta.className = 'tc-meta';
    meta.textContent = `${when(run.created)} · ${run.dataset || '内联项目'} · ${run.algorithms.length} 算法 × ${(run.seeds || []).length} 种子 · 单例上限 ${run.timeout}s`;
    head.append(meta);
    box.append(head);

    const kpiRow = document.createElement('div'); kpiRow.className = 'tc-kpis';
    kpiRow.append(...kpis(run).map(([label, value, hint]) => {
      const card = document.createElement('div'); card.className = 'tc-kpi';
      const l = document.createElement('span'); l.textContent = label;
      const v = document.createElement('strong'); v.textContent = value;
      const h = document.createElement('small'); h.textContent = hint;
      card.append(l, v, h);
      return card;
    }));
    box.append(kpiRow);

    const live = liveProgress(run);
    const progress = document.createElement('div'); progress.className = 'tc-progress big';
    const fill = document.createElement('div'); fill.className = 'bar';
    fill.style.width = (live.ratio * 100).toFixed(1) + '%';
    let progressText = `${live.done}/${live.total}（${Math.round(live.ratio * 100)}%）`;
    if (live.running) progressText += ` · ${live.running} 个任务运行中`;
    if (run.status === 'running' && live.eta !== null) progressText += ` · 约剩 ${fmtEta(live.eta)}`;
    const label = document.createElement('span'); label.textContent = progressText;
    progress.append(fill, label);
    box.append(progress);

    const tasks = run.tasks || [];
    const done = tasks.filter(t => t.status === 'completed');
    if (!done.length) {
      if (tasks.length) {
        const heading = document.createElement('h3'); heading.className = 'tc-h'; heading.textContent = '任务进度';
        box.append(heading, mkTable(['实例', '算法', '种子', '状态', '耗时'], tasks.slice(0, 200).map(t => [
          (t.instance || '内联').replace(/\.sm$/, ''), t.label, t.seed, taskStateText(t),
          t.elapsed === null || t.elapsed === undefined ? null : t.elapsed + 's']),
          ['center', 'center', 'center', 'center', 'center']));
      } else {
        const empty = document.createElement('div'); empty.className = 'tc-empty small';
        empty.innerHTML = '<span>⏳</span><p>该实验没有任务记录。</p>';
        box.append(empty);
      }
      return;
    }

    const h1 = document.createElement('h3'); h1.className = 'tc-h'; h1.textContent = '算法汇总';
    box.append(h1);
    box.append(mkTable(['算法', '成功/总数', '平均差距', '最好', '最差', '均值', '标准差', '命中最优', '平均耗时'], run.summary.map(s => [
      s.label, `${s.ok}/${s.count}`, s.avg_gap === null ? null : s.avg_gap + '%', s.best, s.worst,
      s.avg_makespan, s.stddev, s.hits, s.avg_time + 's']),
      ['center', 'center', 'center', 'center', 'center', 'center', 'center', 'center', 'center']));

    const charts = document.createElement('div'); charts.className = 'tc-charts';
    const c1 = document.createElement('div'); c1.className = 'tc-chart';
    const t1 = document.createElement('h3'); t1.className = 'tc-h'; t1.textContent = '平均差距';
    c1.append(t1, gapChart(run.summary));
    charts.append(c1);
    const curved = done.filter(t => (t.curve || []).length > 1);
    if (curved.length) {
      const c2 = document.createElement('div'); c2.className = 'tc-chart';
      const t2 = document.createElement('h3'); t2.className = 'tc-h'; t2.textContent = '收敛曲线（每代最优）';
      c2.append(t2, curveChart(curved));
      charts.append(c2);
    }
    box.append(charts);

    const h3 = document.createElement('h3'); h3.className = 'tc-h';
    h3.textContent = `任务明细（前 ${Math.min(tasks.length, 200)} 条 / 共 ${tasks.length} 条）`;
    box.append(h3);
    const showError = tasks.some(t => t.error);
    const headers = ['实例', '算法', '种子', '已知最优', '本次', '差距', '状态', '耗时'];
    const aligns = ['center', 'center', 'center', 'center', 'center', 'center', 'center', 'center'];
    if (showError) { headers.push('错误'); aligns.push('center'); }
    box.append(mkTable(headers, tasks.slice(0, 200).map(t => {
      const cells = [(t.instance || '内联').replace(/\.sm$/, ''), t.label, t.seed, t.known_best, t.makespan,
        t.gap === null || t.gap === undefined ? null : t.gap + '%', taskStateText(t),
        t.elapsed === null || t.elapsed === undefined ? null : t.elapsed + 's'];
      if (showError) cells.push(t.error);
      return cells;
    }), aligns));
  }

  function chartFrame(title, width, height) {
    const svg = svgElement('svg', { width, height, viewBox: `0 0 ${width} ${height}`, role: 'img', 'aria-label': title });
    return svg;
  }

  function gapChart(summary) {
    const items = summary.filter(s => s.avg_gap !== null);
    const w = 680, h = 236, left = 48, right = 16, top = 22, bottom = 186;
    const svg = chartFrame('各算法平均差距柱状图', w, h);
    const max = Math.max(1, ...items.map(i => i.avg_gap));
    for (let g = 0; g <= 4; g++) {
      const y = bottom - (bottom - top) * (g / 4);
      svg.append(svgElement('line', { x1: left, x2: w - right, y1: y, y2: y, stroke: '#eef3ef' }));
      svgText(svg, left - 9, y + 3, (max * g / 4).toFixed(max < 4 ? 1 : 0), { 'text-anchor': 'end', fill: '#a3b1a8', 'font-size': 10 });
    }
    const slot = (w - left - right) / Math.max(1, items.length);
    const bw = Math.min(64, slot * 0.45);
    items.forEach((item, i) => {
      const x = left + slot * i + (slot - bw) / 2;
      const bh = Math.max(2, (bottom - top) * (item.avg_gap / max));
      svg.append(svgElement('rect', { x, y: bottom - bh, width: bw, height: bh, rx: 5, fill: colors[i % colors.length] }));
      svgText(svg, x + bw / 2, bottom - bh - 7, item.avg_gap + '%', { 'text-anchor': 'middle', fill: '#48665a', 'font-size': 11 });
      const short = item.label.length > 10 ? item.label.slice(0, 9) + '…' : item.label;
      svgText(svg, x + bw / 2, bottom + 16, short, { 'text-anchor': 'middle', 'font-size': 10 });
      if (item.hits) svgText(svg, x + bw / 2, bottom + 30, `命中 ${item.hits}`, { 'text-anchor': 'middle', fill: '#6b9e80', 'font-size': 9 });
    });
    svg.append(svgElement('line', { x1: left, x2: w - right, y1: bottom, y2: bottom, stroke: '#dfe7e1' }));
    return svg;
  }

  function curveChart(tasks) {
    const groups = {};
    for (const t of tasks) (groups[t.instance] = groups[t.instance] || []).push(t);
    const spread = list => Math.max(...list.map(t => Math.max(...t.curve) - Math.min(...t.curve)));
    const first = Object.keys(groups).sort((a, b) => spread(groups[b]) - spread(groups[a]))[0];
    const series = groups[first].filter(t => (t.curve || []).length > 1).slice(0, 5);
    const w = 680, h = 236, left = 48, right = 118, top = 40, bottom = 196;
    const svg = chartFrame('收敛曲线', w, h);
    const maxGen = Math.max(...series.map(t => t.curve.length));
    const hi = Math.max(...series.map(t => Math.max(...t.curve)));
    const lo = Math.min(...series.map(t => Math.min(...t.curve)));
    const pad = Math.max(1, Math.round((hi - lo) * 0.1));
    const topV = hi + pad, botV = lo - pad;
    const sx = (w - left - right) / Math.max(1, maxGen - 1);
    const sy = (bottom - top) / Math.max(1, topV - botV);
    for (let g = 0; g <= 4; g++) {
      const y = bottom - (bottom - top) * (g / 4);
      const value = Math.round(botV + (topV - botV) * (g / 4));
      svg.append(svgElement('line', { x1: left, x2: w - right, y1: y, y2: y, stroke: '#eef3ef' }));
      svgText(svg, left - 9, y + 3, value, { 'text-anchor': 'end', fill: '#a3b1a8', 'font-size': 10 });
    }
    svgText(svg, left, bottom + 16, '第 1 代', { 'font-size': 10 });
    svgText(svg, w - right, bottom + 16, `第 ${maxGen} 代`, { 'text-anchor': 'end', 'font-size': 10 });
    svgText(svg, left + 2, 14, first.replace(/\.sm$/, ''), { fill: '#8fa396', 'font-size': 10 });
    series.forEach((t, i) => {
      const color = colors[i % colors.length];
      const d = t.curve.map((v, g) => `${g ? 'L' : 'M'} ${left + g * sx} ${bottom - (v - botV) * sy}`).join(' ');
      svg.append(svgElement('path', { d, fill: 'none', stroke: color, 'stroke-width': 2, 'stroke-linejoin': 'round' }));
      const y = 12 + i * 15;
      svg.append(svgElement('line', { x1: w - right + 4, x2: w - right + 18, y1: y - 3, y2: y - 3, stroke: color, 'stroke-width': 2 }));
      svgText(svg, w - right + 22, y, `${t.label} #${t.seed}`.slice(0, 18), { fill: '#6f8778', 'font-size': 9 });
    });
    return svg;
  }

  async function loadInstances() {
    const set = $('tcInstSet').value || $('tcSet').value || (st.sets[0] && st.sets[0].id);
    if (!set) { $('tcInstList').replaceChildren(); return; }
    const q = $('tcInstQuery').value.trim();
    const data = await api('/api/instances?set=' + encodeURIComponent(set) + '&q=' + encodeURIComponent(q));
    const items = data.items.slice(0, 80);
    $('tcInstList').replaceChildren(...items.map(i => {
      const chip = document.createElement('span'); chip.className = 'inst-chip';
      const name = document.createElement('b'); name.textContent = i.name.replace(/\.sm$/, '');
      const meta = document.createElement('i'); meta.textContent = `${i.activities} 活动 · 最优 ${i.known_best ?? '—'}`;
      chip.append(name, meta);
      return chip;
    }));
    if (data.items.length > 80) {
      const more = document.createElement('span'); more.className = 'inst-chip more';
      more.textContent = `…共 ${data.items.length} 个，继续输入编号缩小范围`;
      $('tcInstList').append(more);
    }
    if (!data.items.length) {
      const none = document.createElement('span'); none.className = 'inst-chip more'; none.textContent = '没有匹配的实例';
      $('tcInstList').append(none);
    }
  }

  async function rescan() {
    $('tcRescan').disabled = true; $('tcRescan').textContent = '扫描中…';
    try {
      const data = await api('/api/instances/rescan', {});
      toast(`实例库已更新：${(data.stats || []).map(s => `${s.dataset} ${s.count}`).join('，')}`);
      st.cache = {}; await loadStats(); await loadSets(); await loadInstances();
    } finally { $('tcRescan').disabled = false; $('tcRescan').textContent = '↻ 重新扫描目录并入库'; }
  }

  let bound = false;
  function bind() {
    if (bound) return; bound = true;
    $('tcSubmit').onclick = handle(submit);
    $('tcRefresh').onclick = handle(async () => { st.cache = {}; await loadStats(); await loadSets(); await loadRuns(); await loadInstances(); preview(); });
    $('tcRescan').onclick = handle(rescan);
    $('tcInstQuery').oninput = handle(loadInstances);
    $('tcInstSet').onchange = handle(async () => { await loadInstances(); });
    $('tcAlgoAll').onclick = () => { st.algos = usable().map(a => a.id); renderAlgos(); };
    $('tcAlgoNone').onclick = () => { st.algos = []; renderAlgos(); };
    for (const button of document.querySelectorAll('[data-tctab]')) {
      button.onclick = () => {
        showPane(button.dataset.tctab);
        if (button.dataset.tctab === 'detail' && st.current) renderDetail();
      };
    }
    for (const id of ['tcCount', 'tcNames', 'tcSeeds']) $(id).addEventListener('input', preview);
  }

  async function open() {
    bind();
    if (!state.algorithms.length) state.algorithms = (await api('/api/algorithms')).algorithms;
    renderAlgos();
    await loadStats(); await loadSets(); await loadRuns(); await loadInstances();
    if (st.current) renderDetail();
    showPane(st.current ? st.tab : 'runs');
  }

  function close() { clearTimeout(st.timer); }
  return { open, close, state: st, openRun };
})();
window.TestCenter = TC;