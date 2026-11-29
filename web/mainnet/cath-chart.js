/* CATH uses the LKCT pool chart style with independent history per algorithm. */
(() => {
  'use strict';

  let config = JSON.parse(document.getElementById('cath-chart-data').textContent);
  const network = config.network;
  const buttons = Array.from(document.querySelectorAll('#cath-periods button'));
  const locale = {cs: 'cs-CZ', en: 'en-GB', de: 'de-DE'}[document.documentElement.lang];
  const number = new Intl.NumberFormat(locale, {maximumFractionDigits: 2});
  const smallNumber = new Intl.NumberFormat(locale, {maximumFractionDigits: 6});
  const theme = getComputedStyle(document.documentElement);
  const grid = theme.getPropertyValue('--line').trim() || '#1f3547';
  const muted = theme.getPropertyValue('--muted').trim() || '#7f9aac';
  const line = '#56d9f2';
  const hour = 3600;
  const copy = {
    cs: {group:'Metrika grafu', pool:'Pool H/s', network:'Práce v blocích/s', difficulty:'Obtížnost',
         netLabel:'Práce v blocích/s · 15 min', diffLabel:'Obtížnost sítě',
         netNote:'Potvrzená práce za 15 minut, dělená dobou celých kol. Pro celkový hashrate chybí nezávislé měření jednotlivých algoritmů.',
         diffNote:'Skutečný těžební cíl přepočtený na očekávaný počet hashů.'},
    en: {group:'Chart metric', pool:'Pool H/s', network:'Confirmed work/s', difficulty:'Difficulty',
         netLabel:'Confirmed work/s · 15 min', diffLabel:'Network difficulty',
         netNote:'Confirmed work over 15 minutes, divided by complete round time. Total hashrate needs independent measurements for each algorithm.',
         diffNote:'The actual mining target expressed as expected hashes.'},
    de: {group:'Diagrammmetrik', pool:'Pool H/s', network:'Bestätigte Arbeit/s', difficulty:'Schwierigkeit',
         netLabel:'Bestätigte Arbeit/s · 15 Min.', diffLabel:'Netzwerkschwierigkeit',
         netNote:'Bestätigte Arbeit in 15 Minuten geteilt durch die gesamte Rundenzeit. Die gesamte Hashrate braucht unabhängige Messungen für jeden Algorithmus.',
         diffNote:'Das tatsächliche Mining-Ziel als erwartete Anzahl von Hashes.'},
  }[document.documentElement.lang];
  const showNetwork = network === 'mainnet' && !config.snapshot && Boolean(copy);
  const compactNumber = new Intl.NumberFormat(locale, {notation:'compact', maximumFractionDigits:2});
  let metric = 'pool';
  let networkData = null;


  function formatRate(value) {
    const units = ['H/s', 'kH/s', 'MH/s', 'GH/s', 'TH/s', 'PH/s'];
    let unit = 0;
    while (value >= 1000 && unit < units.length - 1) {
      value /= 1000;
      unit++;
    }
    const format = value > 0 && value < 0.01 ? smallNumber : number;
    return format.format(value) + '\u00a0' + units[unit];
  }

  const charts = Array.from(document.querySelectorAll('[data-cath-algorithm]'), panel => {
    return {lane: panel.dataset.cathAlgorithm, panel, canvas: panel.querySelector('canvas'), empty: panel.querySelector('.chart-empty'),
            note: panel.querySelector('.chart-history-note')};
  });

  if (showNetwork) {
    const periodControls = document.getElementById('cath-periods');
    const metricControls = document.createElement('div');
    metricControls.className = periodControls.className;
    metricControls.style.marginBlock = '.4rem';
    metricControls.setAttribute('role','group');
    metricControls.setAttribute('aria-label', copy.group);
    for (const key of ['pool','network','difficulty']) {
      const control = document.createElement('button');
      control.type = 'button';
      control.className = buttons[0].className;
      control.classList.toggle('active', key === metric);
      control.textContent = copy[key];
      control.setAttribute('aria-pressed', String(key === metric));
      control.addEventListener('click', () => {
        metric = key;
        for (const sibling of metricControls.children) {
          sibling.classList.toggle('active', sibling === control);
          sibling.setAttribute('aria-pressed', String(sibling === control));
        }
        for (const chart of charts)
          chart.canvas.setAttribute('aria-label', chart.lane + ' · ' + copy[key]);
        redraw();
      });
      metricControls.append(control);
    }
    periodControls.after(metricControls);
    for (const chart of charts) {
      const stats = chart.panel.querySelector('[data-stat="hashrate"]')?.closest('dl');
      if (!stats) continue;
      for (const [key, label] of [['network',copy.netLabel], ['difficulty',copy.diffLabel]]) {
        const field = document.createElement('div');
        const term = document.createElement('dt');
        const value = document.createElement('dd');
        term.textContent = label;
        value.textContent = '—';
        value.dataset.cathNetworkStat = key;
        field.append(term, value);
        stats.append(field);
      }
    }
  }

  function historicalPoints(lane) {
    const hours = config.series?.[lane] || [];
    const lastHour = Math.floor(config.end / hour) * hour;
    return hours.flatMap((value, index) => {
      if (value === null) return [];
      const hoursAgo = hours.length - 1 - index;
      return [{index, value, time: hoursAgo ? lastHour - (hoursAgo - 1) * hour : config.end}];
    });
  }
  let period = Number(buttons.find(button => button.getAttribute('aria-pressed') === 'true').dataset.poolPeriod);

  function drawSeries(ctx, points, chartBottom) {
    const segments = [];
    for (const point of points) {
      const last = segments.at(-1);
      if (last && point.index === last.at(-1).index + 1) last.push(point);
      else segments.push([point]);
    }
    for (const segment of segments) {
      const start = segment[0];
      if (segment.length === 1) {
        ctx.beginPath();
        ctx.arc(start.x, start.y, 3, 0, 2 * Math.PI);
        ctx.fillStyle = line;
        ctx.fill();
        continue;
      }
      ctx.beginPath();
      ctx.moveTo(start.x, start.y);
      for (const point of segment.slice(1)) ctx.lineTo(point.x, point.y);
      ctx.strokeStyle = line;
      ctx.lineWidth = 2;
      ctx.stroke();
      ctx.lineTo(segment.at(-1).x, chartBottom);
      ctx.lineTo(start.x, chartBottom);
      ctx.closePath();
      ctx.fillStyle = 'rgba(86,217,242,.08)';
      ctx.fill();
    }
  }

  function draw(chart) {
    const {canvas, empty, note} = chart;
    const end = metric === 'pool' ? config.end : networkData?.end ?? config.end;
    const cutoff = end - period;
    const samples = config.windows?.[String(period)]?.[chart.lane];
    const format = metric === 'pool' ? formatRate : value => compactNumber.format(value);
    const networkPoints = networkData?.windows?.[String(period)]?.[chart.lane] ?? [];
    const column = metric === 'difficulty' ? 1 : 2;
    const source = metric !== 'pool'
      ? networkPoints.flatMap((row, index) => row && Number.isFinite(row[0]) && Number.isFinite(row[column])
        ? [{index, time:row[0], value:row[column]}] : [])
      : Array.isArray(samples)
      ? samples.flatMap(row => Array.isArray(row) && row.length === 3 && row.every(Number.isFinite)
        ? [{index: row[0], time: row[1], value: row[2]}] : [])
      : historicalPoints(chart.lane);
    const points = source.filter(point => point.time >= cutoff && point.time <= end);
    canvas.dataset.samples = points.length;
    empty.hidden = points.length > 0;
    const peak = points.length ? Math.max(...points.map(point => point.value)) : null;
    note.textContent = peak === null ? '' : config.peak + ' ' + format(peak) + ' · ' + (metric === 'pool' ? config.partial : metric === 'network' ? copy.netNote : copy.diffNote);

    const dpr = window.devicePixelRatio || 1;
    const width = canvas.clientWidth;
    const height = canvas.clientHeight;
    canvas.width = Math.round(width * dpr);
    canvas.height = Math.round(height * dpr);
    const ctx = canvas.getContext('2d');
    if (!ctx || peak === null || width < 100) return;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.font = '11px system-ui, sans-serif';
    ctx.fillStyle = muted;

    const top = 16;
    const bottom = height - 34;
    const right = width - 14;
    const max = Math.max(1, peak) * 1.15;
    const rates = Array.from({length: 5}, (_, i) => format(max * (1 - i / 4)));
    const left = Math.ceil(Math.max(...rates.map(rate => ctx.measureText(rate).width))) + 11;
    ctx.strokeStyle = grid;
    for (const [index, rate] of rates.entries()) {
      const y = top + (bottom - top) * index / 4;
      ctx.beginPath();
      ctx.moveTo(left, y);
      ctx.lineTo(right, y);
      ctx.stroke();
      ctx.fillText(rate, 2, y + 4);
    }

    drawSeries(ctx, points.map(point => ({
      index: point.index,
      x: left + ((point.time - cutoff) / period) * (right - left),
      y: bottom - (point.value / max) * (bottom - top),
    })), bottom);

    const timeZone = config.snapshot ? 'UTC' : undefined;
    const dateStyle = period >= 604800
      ? {day: '2-digit', month: '2-digit', year: period >= 2592000 ? '2-digit' : undefined}
      : period >= 86400 ? {day:'numeric', month:'numeric', hour:'2-digit', minute:'2-digit'} : {hour: '2-digit', minute: '2-digit'};
    const date = new Intl.DateTimeFormat(locale, {...dateStyle, timeZone});
    ctx.fillStyle = muted;
    ctx.fillText(date.format(cutoff * 1000), left, height - 10);
    const endLabel = date.format(end * 1000);
    ctx.fillText(endLabel, right - ctx.measureText(endLabel).width, height - 10);
  }

  function redraw() {
    charts.forEach(draw);
  }

  for (const button of buttons) {
    button.addEventListener('click', () => {
      period = Number(button.dataset.poolPeriod);
      for (const control of buttons) {
        const selected = control === button;
        control.classList.toggle('active', selected);
        control.setAttribute('aria-pressed', String(selected));
      }
      const url = new URL(location.href);
      url.searchParams.set('range', button.dataset.range);
      history.replaceState(null, '', url);
      for (const a of document.querySelectorAll('.pool-languages a')) {
        const langUrl = new URL(a.href);
        langUrl.searchParams.set('range', button.dataset.range);
        a.href = langUrl.href;
      }
      redraw();
    });
  }
  if ('ResizeObserver' in window) {
    const observer = new ResizeObserver(redraw);
    for (const chart of charts) observer.observe(chart.canvas);
  } else {
    window.addEventListener('resize', redraw);
  }
  function renderStats() {
    const state = document.querySelector('[data-pool-status]');
    state.textContent = config.status;
    state.classList.toggle('online', config.online);
    state.classList.toggle('offline', !config.online);
    const source = document.querySelector('[data-pool-source]');
    source.hidden = !config.stamp;
    source.querySelector('strong').textContent = config.source || '';
    const time = source.querySelector('time');
    time.textContent = config.stamp || '';
    if (config.stamp) time.dateTime = new Date(config.end * 1000).toISOString();
    else time.removeAttribute('datetime');
    for (const {panel,lane} of charts) {
      for (const el of panel.querySelectorAll('[data-stat]')) {
        el.textContent = config.stats?.[lane]?.[el.dataset.stat] ?? '—';
      }
    }
    const ledger = document.getElementById('cath-live-ledger');
    if (ledger && typeof config.ledger === 'string' && !ledger.contains(document.activeElement)) {
      ledger.innerHTML = config.ledger;
    }
    redraw();
  }

  let fetching = false;
  async function refresh() {
    if (fetching || document.hidden) return;
    fetching = true;
    try {
      const url = new URL(location.href);
      url.searchParams.set('data', 'stats');
      const res = await fetch(url, {cache:'no-store', signal:AbortSignal.timeout(8000)});
      if (!res.ok) throw Error();
      const next = await res.json();
      if (next.network !== network || !Number.isFinite(next.end) || !next.stats ||
          !charts.every(({lane}) => typeof next.stats[lane]?.miners === 'string')) throw Error();
      config = next;
    } catch {
      config = {...config, online:false, status:config.unavailable, stamp:null, windows:null, series:{}, stats:{}};
    } finally {
      fetching = false;
      renderStats();
    }
  }
  let fetchingNetwork = false;
  async function refreshNetwork() {
    if (fetchingNetwork || document.hidden) return;
    fetchingNetwork = true;
    try {
      const response = await fetch('/cath/mainnet/cath-network.php', {cache:'no-store', signal:AbortSignal.timeout(11000)});
      if (!response.ok) throw Error();
      const next = await response.json();
      if (next.genesis !== '699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb' ||
          !Number.isFinite(next.end) || !Array.isArray(next.current) || !next.windows) throw Error();
      networkData = next;
    } catch {
      networkData = null;
    } finally {
      fetchingNetwork = false;
      const lanes = ['sha256d','scrypt','randomx'];
      for (const chart of charts) {
        const index = lanes.indexOf(chart.lane);
        const values = {network:networkData?.current[2]?.[index], difficulty:networkData?.next_difficulty?.[index] ?? networkData?.current[1]?.[index]};
        for (const element of chart.panel.querySelectorAll('[data-cath-network-stat]')) {
          const kind = element.dataset.cathNetworkStat;
          const value = values[kind];
          element.textContent = Number.isFinite(value)
            ? number.format(value) : '—';
          element.title = kind === 'difficulty' ? copy.diffNote : copy.netNote;
        }
      }
      redraw();
    }
  }
  if (showNetwork) {
    window.setInterval(refreshNetwork, 30000);
    document.addEventListener('visibilitychange', refreshNetwork);
    refreshNetwork();
  }

  window.setInterval(refresh, 15000);
  document.addEventListener('visibilitychange', refresh);
  redraw();
})();
