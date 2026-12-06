/* SmartLab dashboard — talks only to the existing server.py API. No build step, no libraries. */
(function () {
  'use strict';

  // ------------------------------------------------------------------ state + helpers
  var S = {
    sum: null, items: [], members: [], txns: [], alerts: { partial: [], events: [], unknown: [] }, jobs: [],
    ok: true, loaded: false, lastTx: null, enterTx: null,
    view: { inventory: 'table', students: 'table', history: 'table' },
    filter: { inventory: 'All', students: 'All', history: 'All' }, q: ''
  };
  var PAGES = { overview: 'Lab / <b>Overview</b>', live: 'Lab / <b>Live Desk</b>', inventory: 'Lab / <b>Inventory</b>', students: 'Lab / <b>Students</b>', history: 'Lab / <b>History</b>', insights: 'Lab / <b>Insights</b>', reader: 'Devices / <b>Reader &amp; Cards</b>', alerts: 'Devices / <b>Alerts</b>', guide: 'Help / <b>Guide</b>', settings: 'Help / <b>Settings</b>' };
  var built = {};
  var regionCache = new WeakMap();

  function store(k, v) { try { if (v === undefined) return localStorage.getItem('smartlab.' + k); localStorage.setItem('smartlab.' + k, v); } catch (e) { return null; } return null; }
  function loanH() { var v = S.sum && parseFloat(S.sum.loan_hours); return v > 0 ? v : 24; }
  function esc(s) { return String(s == null ? '' : s).replace(/[&<>"']/g, function (c) { return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]; }); }
  function $(sel, root) { return (root || document).querySelector(sel); }
  function $all(sel, root) { return Array.prototype.slice.call((root || document).querySelectorAll(sel)); }
  function plural(n, one, many) { return n + ' ' + (n === 1 ? one : (many || one + 's')); }
  function parseT(s) {
    if (!s) return null;
    var m = /^(\d{4})-(\d{2})-(\d{2})[ T](\d{2}):(\d{2})(?::(\d{2}))?/.exec(s);
    return m ? new Date(+m[1], +m[2] - 1, +m[3], +m[4], +m[5], +(m[6] || 0)) : null;
  }
  function nowT() { return parseT(S.sum && S.sum.server_time) || new Date(); }
  function dur(ms) {
    if (ms == null || isNaN(ms)) return '—';
    var s = Math.max(0, Math.round(ms / 1000));
    if (s < 45) return 'just now';
    var m = Math.round(s / 60); if (m < 60) return m + ' min';
    var h = Math.floor(m / 60), mm = m % 60; if (h < 24) return h + ' h' + (mm ? ' ' + mm + ' min' : '');
    var d = Math.floor(h / 24), hh = h % 24; return d + ' d' + (hh ? ' ' + hh + ' h' : '');
  }
  function since(s) { var t = parseT(s); return t ? dur(nowT() - t) : '—'; }
  function ago(s) { var t = parseT(s); if (!t) return 'never'; var sec = Math.round((nowT() - t) / 1000); if (sec < 60) return Math.max(0, sec) + ' s ago'; return dur(nowT() - t) + ' ago'; }
  var DN = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'], MN = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
  function two(n) { return (n < 10 ? '0' : '') + n; }
  function fmtDay(t) { return DN[t.getDay()] + ' ' + t.getDate() + ' ' + MN[t.getMonth()]; }
  function fmtTime(t) { return two(t.getHours()) + ':' + two(t.getMinutes()) + ':' + two(t.getSeconds()); }
  function fmtWhen(s) { var t = parseT(s); if (!t) return '—'; var n = nowT(); return (t.toDateString() === n.toDateString() ? 'Today' : fmtDay(t)) + ' ' + two(t.getHours()) + ':' + two(t.getMinutes()); }
  function isToday(s) { var t = parseT(s); return t && t.toDateString() === nowT().toDateString(); }
  function initials(n) { return String(n || '?').replace(/[^A-Za-z ]/g, ' ').trim().split(/\s+/).map(function (w) { return w[0] || ''; }).join('').slice(0, 2).toUpperCase() || '?'; }
  var SYM = [[/esp\s*32/i, 'E32'], [/esp\s*8266|nodemcu/i, 'E82'], [/arduino\s*uno|\buno\b/i, 'Uno'], [/arduino\s*nano|\bnano\b/i, 'Na'], [/arduino\s*mega|\bmega\b/i, 'Mg'], [/raspberry|\bpi\s*\d/i, 'Pi'], [/rc522|rfid/i, 'Rc'], [/oled/i, 'Ol'], [/lcd/i, 'Lc'], [/dht/i, 'Dh'], [/hc-?sr0?4|ultrason/i, 'Us'], [/analy[sz]er/i, 'La'], [/multimeter/i, 'Mm'], [/oscillo/i, 'Os'], [/relay/i, 'Rl'], [/servo/i, 'Sv'], [/breadboard/i, 'Bb']];
  function symbol(type) {
    for (var k = 0; k < SYM.length; k++) if (SYM[k][0].test(type || '')) return SYM[k][0].source.indexOf('raspberry') >= 0 ? 'Pi' + ((String(type).match(/pi\s*(\d)/i) || [])[1] || '') : SYM[k][1];
    var t = String(type || '?'), d = (t.match(/\d+/) || [''])[0];
    if (d) return (t.replace(/[^A-Za-z]/g, '')[0] || '#').toUpperCase() + d.slice(0, 3);
    var w = t.split(/[\s\-_]+/).filter(Boolean);
    return w.length > 1 ? (w[0][0] + w[1][0]).toUpperCase() + (w[2] ? w[2][0].toLowerCase() : '') : t.slice(0, 2).replace(/^./, function (c) { return c.toUpperCase(); });
  }
  var CATS = [['mcu', 'Microcontrollers', /esp|arduino|\buno\b|nano|mega|stm32|pico|attiny|nodemcu/i], ['sbc', 'Single-board computers', /raspberry|\bpi\b|jetson|beagle/i], ['sensor', 'Sensors', /sensor|dht|hc-?sr|ultrason|\bpir\b|\bldr\b|\bmq-?\d|bmp|bme|mpu|imu|gyro|thermist|moisture/i], ['module', 'Modules and displays', /rc522|rfid|nfc|oled|lcd|display|relay|module|driver|bluetooth|hc-0|lora|gsm|gps|servo|motor|buzzer|keypad/i], ['tool', 'Tools', /analy[sz]er|multimeter|oscillo|solder|supply|probe|tool|kit|cable|breadboard/i]];
  function catOf(type) { for (var i = 0; i < CATS.length; i++) if (CATS[i][2].test(type || '')) return CATS[i]; return ['tool', 'Other equipment']; }
  function typeOf(name) { return String(name || '').split(' #')[0]; }
  function setRegion(el, html) { if (!el) return; if (regionCache.get(el) === html) return; regionCache.set(el, html); el.innerHTML = html; }
  function R(name) { return $('[data-region="' + name + '"]'); }
  function match(text) { return !S.q || String(text).toLowerCase().indexOf(S.q.toLowerCase()) >= 0; }

  // ------------------------------------------------------------------ marks (shape + word)
  var MARK = {
    ok: '<svg viewBox="0 0 10 10" aria-hidden="true"><circle cx="5" cy="5" r="4.5" fill="currentColor"></circle></svg>',
    out: '<svg viewBox="0 0 10 10" aria-hidden="true"><circle cx="5" cy="5" r="4" fill="none" stroke="currentColor" stroke-width="1.5"></circle></svg>',
    bad: '<svg viewBox="0 0 10 10" aria-hidden="true"><path d="M5 .6 9.7 9.2H.3z" fill="currentColor"></path></svg>',
    info: '<svg viewBox="0 0 10 10" aria-hidden="true"><rect x="1" y="1" width="8" height="8" rx="1" fill="currentColor"></rect></svg>',
    inactive: '<svg viewBox="0 0 10 10" aria-hidden="true"><circle cx="5" cy="5" r="4" fill="none" stroke="currentColor" stroke-width="1.5"></circle><path d="M2.2 7.8 7.8 2.2" stroke="currentColor" stroke-width="1.5"></path></svg>'
  };
  function mark(kind, word) { return '<span class="sl-status sl-status--' + kind + '">' + MARK[kind] + esc(word) + '</span>'; }
  var NFC = '<svg viewBox="0 0 12 12" aria-hidden="true"><path d="M2.5 4a3 3 0 0 1 0 4M5.5 2.5a5.5 5.5 0 0 1 0 7M8.5 1a8 8 0 0 1 0 10"></path></svg>';
  function tag(uid) { return '<span class="sl-tag">' + NFC + esc(uid) + '</span>'; }
  function help(steps) { return '<details class="help"><summary>How this works</summary><ol>' + steps.map(function (s) { return '<li><span><b>' + esc(s[0]) + '</b>' + esc(s[1]) + '</span></li>'; }).join('') + '</ol></details>'; }
  function head(title, purpose, actions) { return '<div class="ph-block"><div class="ph"><div><h1>' + esc(title) + '</h1><p class="purpose">' + purpose + '</p></div><div class="ph-actions">' + (actions || '') + '</div></div>'; }
  function empty(title, text, action) { return '<div class="sl-table-wrap"><div class="sl-empty"><svg viewBox="0 0 120 72" aria-hidden="true"><rect x="20" y="10" width="80" height="54" rx="5"></rect><rect x="30" y="18" width="44" height="22" rx="2"></rect><path d="M34 26h20M34 32h28"></path><circle cx="88" cy="22" r="2.5"></circle><path d="M30 52h60"></path><path d="M104 28a8 8 0 0 1 0 14M109 24a14 14 0 0 1 0 22"></path></svg><h3>' + esc(title) + '</h3><p>' + esc(text) + '</p>' + (action || '') + '</div></div>'; }

  // ------------------------------------------------------------------ derived data
  function isOver(it) { if (it.status !== 'OUT') return false; var t = parseT(it.since); return t && (nowT() - t) > loanH() * 3600 * 1000; }
  function unitCls(it) { return it.status !== 'OUT' ? 'sl-unit--in' : isOver(it) ? 'sl-unit--overdue' : 'sl-unit--out'; }
  function unitTip(it) { return it.status !== 'OUT' ? it.item_name + ' · in lab' : it.item_name + ' · with ' + (it.holder_name || it.holder_uid || '?') + ' · ' + since(it.since) + (isOver(it) ? ', overdue' : ''); }
  function types() {
    var by = {};
    S.items.forEach(function (it) { (by[it.item_type] = by[it.item_type] || []).push(it); });
    return Object.keys(by).map(function (k) {
      var u = by[k].slice().sort(function (a, b) { return a.item_name.localeCompare(b.item_name, undefined, { numeric: true }); });
      var inl = u.filter(function (i) { return i.status !== 'OUT'; }).length;
      var over = u.filter(isOver).length;
      return { type: k, units: u, total: u.length, inl: inl, out: u.length - inl, over: over, none: inl === 0, low: inl > 0 && inl / u.length < 0.4 };
    }).sort(function (a, b) { return (a.inl / a.total) - (b.inl / b.total) || a.type.localeCompare(b.type); });
  }
  function stockMark(t) { return t.none ? mark('bad', 'Out of stock') : t.low ? mark('out', 'Low') : mark('ok', 'Available'); }
  function strip(units, small) { return '<span class="sl-strip' + (small ? ' sl-strip--sm' : '') + '">' + units.map(function (it) { return small ? '<i class="sl-unit ' + unitCls(it) + '"></i>' : '<button class="sl-unit ' + unitCls(it) + '" type="button" aria-label="' + esc(unitTip(it)) + '"><span class="sl-unit-tip" role="tooltip">' + esc(unitTip(it)) + '</span></button>'; }).join('') + '</span>'; }
  function held(uid) { return S.items.filter(function (i) { return i.status === 'OUT' && i.holder_uid === uid; }); }
  function overdueItems() { return S.items.filter(isOver); }
  function overdueByStudent() {
    var by = {};
    overdueItems().forEach(function (i) { var k = i.holder_uid || '?'; (by[k] = by[k] || { name: i.holder_name || i.holder_uid || 'Unknown card', items: [], since: i.since }).items.push(i); if (parseT(i.since) < parseT(by[k].since)) by[k].since = i.since; });
    return Object.keys(by).map(function (k) { return by[k]; }).sort(function (a, b) { return parseT(a.since) - parseT(b.since); });
  }
  function online() { var n = S.sum && S.sum.node; var t = n && parseT(n.last_seen); return !!(t && (nowT() - t) < 20000); }
  function partialOpen() { return S.alerts.partial || []; }
  function alertCount() { return partialOpen().length + overdueItems().length + (S.alerts.unknown || []).length + (S.sum && S.sum.node && !online() ? 1 : 0); }
  function checkOf(t) { return t.status === 'PARTIAL' ? mark('bad', 'Flagged') : t.status === 'REVIEWED' ? mark('ok', 'Reviewed') : t.time_approx ? mark('info', 'Synced late') : mark('ok', 'Verified'); }
  function itemsOf(t) { return String(t.item_list || '').split(', ').filter(Boolean); }
  function insideText(uid) {
    var ev = (S.alerts.events || []).filter(function (e) { return e.card_uid === uid && /inside:/.test(e.detail || ''); })[0];
    var m = ev && /inside:\s*(.*?)\s*\)\s*$/.exec(ev.detail);
    return m ? m[1] : '';
  }

  // ------------------------------------------------------------------ network
  function api(path, body) {
    var opt = body === undefined ? {} : { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) };
    return fetch(path, opt).then(function (r) {
      return r.json().catch(function () { return {}; }).then(function (j) { if (!r.ok || j.ok === false) throw new Error(j.error || ('Server said ' + r.status)); return j; });
    });
  }
  var loading = false;
  function load() {
    if (loading) return; loading = true;
    Promise.all([api('/api/summary'), api('/api/items'), api('/api/members'), api('/api/transactions?limit=2000'), api('/api/alerts'), api('/api/write/jobs')])
      .then(function (r) {
        S.sum = r[0]; S.items = r[1]; S.members = r[2]; S.txns = r[3]; S.alerts = r[4]; S.jobs = r[5]; S.ok = true;
        var top = S.txns[0] && S.txns[0].trans_id;
        if (S.loaded && top && top !== S.lastTx) S.enterTx = top;
        S.lastTx = top; S.loaded = true;
      })
      .catch(function () { S.ok = false; })
      .then(function () { loading = false; render(); });
  }

  // ------------------------------------------------------------------ toast + dialog
  function toast(title, sub, kind) {
    var slot = $('#toast-slot');
    var ico = kind === 'bad' ? '<svg viewBox="0 0 24 24"><path d="M12 9v4M12 17h.01"></path><circle cx="12" cy="12" r="9"></circle></svg>' : '<svg viewBox="0 0 24 24"><path d="M20 6 9 17l-5-5"></path></svg>';
    var el = document.createElement('div');
    el.className = 'sl-toast sl-toast--' + (kind || 'ok') + ' is-entering'; el.setAttribute('role', 'status');
    el.innerHTML = '<span class="sl-toast__icon">' + ico + '</span><span class="sl-toast__text">' + esc(title) + '<small>' + esc(sub || '') + '</small></span><span></span><span></span>';
    slot.innerHTML = ''; slot.appendChild(el); el.getBoundingClientRect(); el.classList.remove('is-entering');
    clearTimeout(toast.t); toast.t = setTimeout(function () { el.classList.add('is-leaving'); setTimeout(function () { if (el.parentNode) el.parentNode.removeChild(el); }, 160); }, kind === 'bad' ? 7000 : 4000);
  }
  function field(id, label, value, extra) { return '<div class="sl-field"><label class="sl-label" for="' + id + '">' + esc(label) + '</label><input class="sl-input' + (/uid|reg/.test(id) ? ' sl-input--mono' : '') + '" id="' + id + '" name="' + id + '" value="' + esc(value || '') + '" ' + (extra || '') + '></div>'; }
  function dialog(title, body, okLabel, onOk, danger) {
    var d = $('#dlg'); $('#dlg-title').textContent = title; $('#dlg-body').innerHTML = body; $('#dlg-err').textContent = '';
    var ok = $('#dlg-ok'); ok.textContent = okLabel; ok.className = 'sl-btn ' + (danger ? 'sl-btn--danger' : 'sl-btn--primary');
    d.onclose = null;
    $('#dlg-form').onsubmit = function (e) {
      if (e.submitter && e.submitter.value === 'cancel') return;
      e.preventDefault();
      var vals = {}; $all('input, select, textarea', $('#dlg-body')).forEach(function (i) { vals[i.name] = i.type === 'checkbox' ? i.checked : i.value; });
      ok.classList.add('is-loading'); ok.disabled = true;
      Promise.resolve(onOk(vals)).then(function () { d.close(); load(); }).catch(function (err) { $('#dlg-err').textContent = err.message; })
        .then(function () { ok.classList.remove('is-loading'); ok.disabled = false; });
    };
    d.showModal(); var f = $('input, select', d); if (f) f.focus();
  }

  // ------------------------------------------------------------------ dialogs for admin actions
  function addMemberDlg(uid, name, reg) {
    dialog('Register student card', field('uid', 'Card UID', uid, 'required') + field('name', 'Student name', name, 'required') + field('reg', 'Register number', reg) + field('quota', 'Items allowed at once', '5', 'inputmode="numeric"'), 'Save student',
      function (v) { return api('/api/members', { uid: v.uid, name: v.name, reg: v.reg, quota: v.quota }).then(function () { toast('Student saved', v.name + ' · card ' + v.uid); }); });
  }
  function addItemDlg(uid, type) {
    dialog('Add equipment tag', field('uid', 'Tag UID', uid, 'required') + field('type', 'Kind of equipment', type || '', 'required placeholder="ESP32 DevKit" maxlength="21"') + field('name', 'Unit name (optional)', '', 'placeholder="Leave empty for “Kind #next”" maxlength="21"'), 'Add tag',
      function (v) { return api('/api/items', { uid: v.uid, type: v.type, name: v.name }).then(function (j) { toast('Tag added', j.name + ' · ' + v.uid); }); });
  }
  function editItemDlg(uid) {
    var it = S.items.filter(function (i) { return i.tag_uid === uid; })[0]; if (!it) return;
    dialog('Rename ' + it.item_name, field('type', 'Kind of equipment', it.item_type, 'required maxlength="17"') + field('name', 'Unit name', it.item_name, 'maxlength="21"') +
      '<label style="display:flex;gap:10px;align-items:center;min-height:44px;font-size:14px"><input type="checkbox" name="write" checked> Also write the kind into the tag (tap it at the reader)</label>' + field('write_text', 'Text to write (optional, max 36)', '', 'maxlength="36"'), 'Save',
      function (v) { return api('/api/items/update', { uid: uid, type: v.type, name: v.name, write: v.write, write_text: v.write_text }).then(function (j) { toast('Saved', j.name + (v.write ? ' · tap the tag at the reader to write it' : '')); }); });
  }
  function confirmDlg(title, text, okLabel, fn) { dialog(title, '<p class="note">' + esc(text) + '</p>', okLabel, fn, true); }

  // ------------------------------------------------------------------ OLED + reader panel
  function oled(rows, big) {
    var r = rows.slice(0, 6); while (r.length < 6) r.push('');
    return '<div class="sl-oled" role="img" aria-label="Reader screen: ' + esc(rows.filter(Boolean).join(', ')) + '"' + (big ? ' style="font-size:18px"' : '') + '>' + r.map(function (t, i) { return '<span class="' + (i === 0 ? 'b' : /^Tap /.test(t) ? 'act' : '') + '">' + esc(t || ' ') + '</span>'; }).join('') + '</div>';
  }
  function idleRows() { var s = S.sum || {}; return ['SMART LAB', '', '  Tap your ID card', 'In lab: ' + (s.items_in || 0) + '/' + (s.items_total || 0), online() ? 'WiFi:OK Srv:OK' : 'WiFi:-- Srv:--']; }
  function readerPanel(big) {
    var n = S.sum && S.sum.node, on = online();
    return '<div class="sl-reader' + (big ? ' sl-reader--lg' : '') + '" style="width:100%">' +
      '<div class="sl-reader__head"><span class="sl-reader__node"><span class="sl-led ' + (on ? 'sl-led--live' : 'sl-led--off') + '" aria-hidden="true"></span>' + esc(n ? n.node_id.toUpperCase() : 'NO READER YET') + '</span>' + (on ? mark('ok', 'Online') : mark('inactive', n ? 'Offline' : 'Not seen')) + '</div>' +
      oled(idleRows(), big) +
      '<dl class="sl-reader__stats" style="margin:0"><div><dt>Last seen</dt><dd>' + esc(n ? ago(n.last_seen) : '—') + '</dd></div><div><dt>IP</dt><dd>' + esc(n ? n.ip : '—') + '</dd></div><div><dt>Visits today</dt><dd>' + esc((S.sum && S.sum.transactions_today) || 0) + '</dd></div></dl>' +
      '<p class="sl-hint" style="margin:0">The idle screen, as the reader shows it. A visit appears here the moment the reader saves it.</p></div>';
  }

  // ------------------------------------------------------------------ pages
  var B = {}, U = {};

  // Overview
  B.overview = function () {
    return head('Lab overview', '<span data-region="ov-sum">Loading…</span>', '<a class="sl-btn sl-btn--primary" href="#live">Open Live Desk</a>') +
      help([['Students tap at the reader', 'ID card, then each item, then the ID card again.'], ['This page updates every 2 s', 'Each bar is one physical unit with its own tag.'], ['Act on Needs attention', 'Flagged visits, overdue loans and unknown tags show up there.']]) + '</div>' +
      '<div data-region="ov-bento"></div>' +
      '<div class="cols"><section class="sec"><div class="sec-h"><h2>Stock</h2><span class="meta">lowest availability first</span></div><div class="sl-legend"><span><i class="sl-unit sl-unit--in"></i>In lab</span><span><i class="sl-unit sl-unit--out"></i>Borrowed</span><span><i class="sl-unit sl-unit--overdue"></i>Overdue</span></div><div data-region="ov-stock"></div></section>' +
      '<aside style="display:grid;gap:32px;min-width:0"><section class="sec"><div class="sec-h"><h2>Needs attention</h2><a href="#alerts">All alerts</a></div><div data-region="ov-att"></div></section><section class="sec"><div class="sec-h"><h2>Reader</h2><a href="#reader">Details</a></div><div data-region="ov-reader"></div></section></aside></div>' +
      '<section class="sec"><div class="sec-h"><h2>Today at the desk</h2><a href="#history">History</a></div><div data-region="ov-day"></div></section>' +
      '<div class="cols"><section class="sec"><div class="sec-h"><h2>Out now</h2><span class="meta">longest first</span></div><div data-region="ov-out"></div></section>' +
      '<section class="sec"><div class="sec-h"><h2>Reader feed</h2><a href="#history">History</a></div><div data-region="ov-feed"></div><div data-region="ov-insight"></div></section></div>';
  };
  U.overview = function () {
    var s = S.sum || {}, over = overdueItems();
    setRegion(R('ov-sum'), s.items_total ? esc(s.items_in) + ' of ' + esc(plural(s.items_total, 'unit')) + ' are in the lab. ' + (over.length ? (function () { var g = overdueByStudent(); return plural(over.length, 'unit') + ' overdue with ' + plural(g.length, 'student') + '.'; })() : 'Nothing is overdue.') : 'No equipment tagged yet.');
    var t = S.txns[0];
    var live = t ? '<a class="bento-live" href="#live"><span class="bl-top"><span class="bl-eye"><span class="sl-led ' + (online() ? 'sl-led--live' : 'sl-led--off') + '" aria-hidden="true"></span>Latest visit</span><span class="bl-time">' + esc(fmtWhen(t.timestamp).replace('Today ', '')) + '</span></span><span class="bl-name">' + esc(t.student_name || t.card_uid) + '</span><span class="bl-reg">' + esc(t.txn_type === 'BORROW' ? 'Borrowed ' : 'Returned ') + esc(plural(t.scanned_qty || 0, 'item')) + ' · ' + esc(since(t.timestamp)) + ' ago</span><span class="bl-taps">' + itemsOf(t).slice(0, 4).map(function (n) { return '<span>' + (t.txn_type === 'BORROW' ? '+ ' : '− ') + esc(n) + '</span>'; }).join('') + '</span><span class="bl-hint">Open Live Desk</span></a>'
      : setupTile();
    setRegion(R('ov-bento'), '<div class="bento">' + live +
      '<div class="bento-tile"><span class="bt-n">' + esc(s.items_in || 0) + '</span>' + mark('ok', 'In lab') + '<span class="bt-c">of ' + esc(plural(s.items_total || 0, 'unit')) + '</span></div>' +
      '<div class="bento-tile"><span class="bt-n">' + esc(s.items_out || 0) + '</span>' + mark('out', 'Out') + '<span class="bt-c">with ' + esc(plural(S.members.filter(function (m) { return m.holding > 0; }).length, 'student')) + '</span></div>' +
      '<div class="bento-tile' + (over.length ? ' is-bad' : '') + '"><span class="bt-n">' + over.length + '</span>' + mark('bad', 'Overdue') + '<span class="bt-c">past ' + loanH() + ' h</span></div>' +
      '<div class="bento-tile"><span class="bt-n">' + esc(s.transactions_today || 0) + '</span>' + mark('info', 'Visits today') + '<span class="bt-c">' + esc(s.partial ? plural(s.partial, 'visit') + ' to check' : 'all verified') + '</span></div></div>');
    var ts = types();
    setRegion(R('ov-stock'), ts.length ? ts.map(function (x) { return '<div class="sl-stock-row" style="grid-template-columns:minmax(0,200px) minmax(0,1fr) 72px 120px"><span class="sl-name" title="' + esc(x.type) + '">' + esc(x.type) + '</span>' + strip(x.units) + '<span class="sl-count">' + x.inl + '<span> / ' + x.total + '</span></span>' + stockMark(x) + '</div>'; }).join('') : empty('No equipment yet', 'Add a tag on Inventory, or tap a blank tag twice at the reader.'));
    setRegion(R('ov-att'), attentionList(3));
    setRegion(R('ov-reader'), readerPanel(false));
    var today = S.txns.filter(function (x) { return isToday(x.timestamp); });
    setRegion(R('ov-day'), '<div class="dl-track" role="img" aria-label="' + esc(plural(today.length, 'visit')) + ' today between 08:00 and 20:00">' + today.map(function (x) { var d = parseT(x.timestamp), h = d.getHours() + d.getMinutes() / 60; return '<span class="dl-tick ' + (x.status === 'PARTIAL' ? 'p' : x.txn_type === 'RETURN' ? 'r' : '') + '" style="left:' + Math.max(0, Math.min(100, (h - 8) / 12 * 100)) + '%" title="' + esc(fmtTime(d) + ' ' + (x.student_name || '') + ' ' + x.txn_type) + '"></span>'; }).join('') + (function () { var n = nowT(), h = n.getHours() + n.getMinutes() / 60; return h >= 8 && h <= 20 ? '<span class="dl-now" style="left:' + ((h - 8) / 12 * 100) + '%"></span>' : ''; })() + '</div><div class="dl-hours" aria-hidden="true"><span>08</span><span>10</span><span>12</span><span>14</span><span>16</span><span>18</span><span>20</span></div><div class="sl-legend"><span><i class="sl-unit sl-unit--in" style="width:3px"></i>Borrow</span><span><i class="sl-unit" style="width:3px;background:var(--color-primary)"></i>Return</span><span><i class="sl-unit" style="width:3px;background:var(--color-bad)"></i>Flagged</span></div>');
    var out = S.members.filter(function (m) { return m.holding > 0; }).map(function (m) { var h = held(m.card_uid); var old = h.reduce(function (a, i) { var t = parseT(i.since); return t && (!a || t < a) ? t : a; }, null); return { m: m, h: h, old: old, over: h.some(isOver) }; }).sort(function (a, b) { return (a.old || 0) - (b.old || 0); });
    setRegion(R('ov-out'), out.length ? '<div class="sl-table-wrap"><table class="sl-table"><caption class="sl-sr">Units out now</caption><thead><tr><th scope="col">Student</th><th scope="col">Units</th><th scope="col" class="num">Out for</th><th scope="col">Status</th></tr></thead><tbody>' + out.map(function (o) { return '<tr><td><div class="sl-person"><span class="sl-avatar">' + esc(initials(o.m.student_name)) + '</span><span class="sl-person__text"><span class="sl-person__name">' + esc(o.m.student_name) + '</span><span class="sl-person__reg">' + esc(o.m.register_num || 'No register number') + '</span></span></div></td><td><div class="sl-cell-tags">' + o.h.map(function (i) { return '<span class="sl-tag" title="' + esc(i.tag_uid) + '">' + NFC + esc(i.item_name) + '</span>'; }).join('') + '</div></td><td class="num sl-mono">' + esc(o.old ? dur(nowT() - o.old) : '—') + '</td><td>' + (o.over ? mark('bad', 'Overdue') : mark('out', 'Borrowed')) + '</td></tr>'; }).join('') + '</tbody></table></div>' : '<p class="note">Nothing is out right now.</p>');
    setRegion(R('ov-feed'), feed(6));
    setRegion(R('ov-insight'), (function () { var top = mostBorrowed(30)[0]; return top ? '<div class="insight" style="margin-top:16px"><b>' + esc(top[0]) + ' is the most borrowed (' + esc(plural(top[1], 'time')) + ' in 30 days).</b><p>See which days are busiest and plan more units.</p><a class="link-btn" href="#insights" style="min-height:32px">See insights</a></div>' : ''; })());
  };
  function setupSteps() {
    var s = S.sum || {};
    return [
      [online(), 'Connect the reader', online() ? (s.node.node_id.toUpperCase() + ' is online') : 'Power the ESP32 and turn on the lab hotspot', '#reader', 'Check reader'],
      [(s.items_total || 0) > 0, 'Tag your equipment', (s.items_total || 0) ? plural(s.items_total, 'unit') + ' tagged' : 'Add a tag, or tap a blank tag twice at the reader', '#inventory', 'Add equipment'],
      [(s.members || 0) > 0, 'Register a student card', (s.members || 0) ? plural(s.members, 'student') + ' registered' : 'Tap an ID card at the reader, then save it', '#students', 'Register card'],
      [S.txns.length > 0, 'Do a test visit', 'ID card, an item, then the ID card again', '#live', 'Open Live Desk']
    ];
  }
  function setupTile() {
    var st = setupSteps(), done = st.filter(function (x) { return x[0]; }).length, next = st.filter(function (x) { return !x[0]; })[0];
    return '<div class="bento-live is-setup"><span class="bl-top"><span class="bl-eye"><span class="sl-led ' + (online() ? 'sl-led--live' : 'sl-led--off') + '" aria-hidden="true"></span>Getting started</span><span class="bl-prog sl-num">' + done + ' of 4 done</span></span>' +
      '<span class="bl-name">' + (next ? esc(next[1]) : 'Ready') + '</span>' +
      '<ol class="setup">' + st.map(function (x, i) { var isNext = x === next; return '<li class="' + (x[0] ? 'is-done' : isNext ? 'is-next' : '') + '"><span class="setup-n" aria-hidden="true">' + (x[0] ? '<svg viewBox="0 0 24 24"><path d="M20 6 9 17l-5-5"></path></svg>' : (i + 1)) + '</span><span class="setup-t"><b>' + esc(x[1]) + '</b><span>' + esc(x[2]) + '</span></span>' + (isNext ? '<a class="setup-go" href="' + x[3] + '">' + esc(x[4]) + '</a>' : '') + '<span class="sl-sr">' + (x[0] ? 'done' : 'to do') + '</span></li>'; }).join('') + '</ol></div>';
  }
  function feed(n) {
    var msgs = [];
    S.txns.slice(0, n).forEach(function (t) { msgs.push({ t: t.timestamp, bad: t.status === 'PARTIAL', text: (t.student_name || t.card_uid) + (t.txn_type === 'BORROW' ? ' borrowed ' : ' returned ') + (itemsOf(t).join(', ') || plural(t.scanned_qty, 'item')) + '.' + (t.status === 'PARTIAL' ? ' Needs a check.' : '') }); });
    (S.alerts.events || []).slice(0, n).forEach(function (e) { msgs.push({ t: e.timestamp, bad: /UNKNOWN/.test(e.event_type), text: e.detail || e.event_type }); });
    overdueByStudent().slice(0, 2).forEach(function (g) { msgs.push({ t: S.sum && S.sum.server_time, bad: true, text: g.name + ' has had ' + (g.items.length === 1 ? g.items[0].item_name : plural(g.items.length, 'unit')) + ' for ' + since(g.since) + '. That is past the ' + loanH() + ' h limit.' }); });
    msgs.sort(function (a, b) { return (parseT(b.t) || 0) - (parseT(a.t) || 0); });
    msgs = msgs.slice(0, n);
    return msgs.length ? '<ol class="chat">' + msgs.map(function (m) { return '<li class="msg"><span class="msg-av" aria-hidden="true"><svg viewBox="0 0 24 24"><path d="M6 8a8 8 0 0 1 0 8M10 5a12 12 0 0 1 0 14"></path></svg></span><div class="bubble' + (m.bad ? ' is-bad' : '') + '"><span class="bubble-meta">' + esc(fmtWhen(m.t)) + '</span><span>' + esc(m.text) + '</span></div></li>'; }).join('') + '</ol>' : '<p class="note">The reader has not reported anything yet.</p>';
  }
  function attentionList(max) {
    var L = [];
    partialOpen().forEach(function (t) { L.push(['bad', 'Visit needs a check', (t.student_name || t.card_uid) + ' · ' + t.txn_type.toLowerCase() + ' of ' + plural(t.scanned_qty || 0, 'item') + '. The reader flagged this visit; check it with the student.', fmtWhen(t.timestamp), '<button class="link-btn" type="button" data-act="review" data-id="' + t.trans_id + '">Mark reviewed</button>']); });
    overdueByStudent().forEach(function (g) { L.push(['bad', 'Overdue · ' + plural(g.items.length, 'unit'), g.name + ' has ' + g.items.map(function (i) { return i.item_name; }).join(', ') + '.', since(g.since) + ' out', '<button class="link-btn" type="button" data-act="find" data-val="' + esc(g.name) + '">View student</button>']); });
    (S.alerts.unknown || []).forEach(function (u) { L.push(['info', 'Unknown card or tag', u.card_uid + ' tapped ' + plural(u.taps, 'time') + (insideText(u.card_uid) ? ' (inside: ' + insideText(u.card_uid) + ')' : '') + '.', fmtWhen(u.last_seen), '<button class="link-btn" type="button" data-act="name-uid" data-uid="' + esc(u.card_uid) + '">Name it</button>']); });
    if (S.sum && S.sum.node && !online()) L.unshift(['inactive', 'Reader offline', 'No heartbeat from ' + S.sum.node.node_id + ' since ' + ago(S.sum.node.last_seen) + '. Visits wait on the reader.', '', '<a class="link-btn" href="#reader">Check reader</a>']);
    if (!L.length) return '<p class="note">Nothing needs attention.</p>';
    return '<ul class="lines">' + L.slice(0, max || 99).map(function (a) { return '<li><div class="line-top">' + mark(a[0], a[1]) + '<span class="ts">' + esc(a[3]) + '</span></div><span class="line-text">' + esc(a[2]) + '</span><span class="line-act">' + a[4] + '</span></li>'; }).join('') + '</ul>' + (L.length > (max || 99) ? '<a class="link-btn" href="#alerts">+ ' + (L.length - max) + ' more</a>' : '');
  }

  // Live Desk
  B.live = function () {
    return head('Live Desk', 'The latest visit at the reader, updated as soon as the reader saves it. Put this page full screen on the monitor.', '<button class="sl-btn sl-btn--secondary" type="button" data-act="monitor">Monitor mode</button>') + '</div>' +
      '<div class="desk"><div style="display:grid;gap:32px"><div data-region="lv-reader"></div>' +
      '<section class="sec desk-extra"><div class="sec-h"><h2>How a visit works</h2></div><ol style="margin:0;padding-left:20px;display:grid;gap:8px;font-size:14px;color:var(--color-ink-2)"><li>Tap your ID card. You hear a tick and see your name.</li><li>Tap each item. Items in the lab are borrowed; items you hold are returned.</li><li>Tap your ID card again to finish.</li><li>Wait for the long beep: saved.</li></ol></section>' +
      '<section class="sec desk-extra"><div class="sec-h"><h2>Sounds</h2></div><div class="sl-beeps"><div class="sl-beep"><span class="sl-beep__bars" aria-hidden="true"><i class="t"></i></span><span><b>Tick</b> · ID card accepted</span></div><div class="sl-beep"><span class="sl-beep__bars" aria-hidden="true"><i class="s"></i></span><span><b>Short</b> · item scanned</span></div><div class="sl-beep"><span class="sl-beep__bars" aria-hidden="true"><i class="l"></i></span><span><b>Long</b> · visit saved</span></div><div class="sl-beep"><span class="sl-beep__bars" aria-hidden="true"><i class="m"></i><i class="m"></i></span><span><b>Two medium</b> · nothing scanned</span></div><div class="sl-beep"><span class="sl-beep__bars" aria-hidden="true"><i class="f"></i><i class="f"></i><i class="f"></i></span><span><b>Three fast</b> · wrong tag or error</span></div></div></section></div>' +
      '<div style="display:grid;gap:32px;min-width:0"><section class="visit-card" aria-live="polite" data-region="lv-visit"></section><section class="sec"><div class="sec-h"><h2>Earlier today</h2><a href="#history">History</a></div><div data-region="lv-earlier"></div></section></div></div>';
  };
  U.live = function () {
    setRegion(R('lv-reader'), readerPanel(true));
    var t = S.txns[0];
    if (!t) { setRegion(R('lv-visit'), '<div class="band info"><span>' + MARK.info + '</span><div><b>Waiting for the first visit</b><span>' + (online() ? 'The reader is ready. Tap an ID card to start.' : 'Connect the reader first: power the ESP32 and turn on the lab hotspot.') + '</span></div></div><ol class="first-visit"><li><b>Tap your ID card</b><span>A tick, and your name on the reader screen</span></li><li><b>Tap each item</b><span>A short beep for every tag</span></li><li><b>Tap your ID card again</b><span>A long beep, and the visit shows up here</span></li></ol>'); }
    else {
      var fresh = (nowT() - parseT(t.timestamp)) < 120000, m = S.members.filter(function (x) { return x.card_uid === t.card_uid; })[0];
      var band = t.status === 'PARTIAL' ? '<div class="band bad"><span>' + MARK.bad + '</span><div><b>Visit needs a check</b><span>The reader flagged it. Check the items with the student.</span></div></div>'
        : fresh ? '<div class="band ok"><span>' + MARK.ok + '</span><div><b>Saved for ' + esc((t.student_name || '').split(' ')[0] || t.card_uid) + '</b><span>' + (t.txn_type === 'BORROW' ? 'Borrowed ' : 'Returned ') + esc(plural(t.scanned_qty, 'item')) + '. Long beep.</span></div></div>'
        : '<div class="band info"><span>' + MARK.info + '</span><div><b>Ready for the next visit</b><span>Last visit ' + esc(since(t.timestamp)) + ' ago.</span></div></div>';
      var html = '<div class="visit-head"><div class="sl-person"><span class="sl-avatar" style="width:52px;height:52px;font-size:16px">' + esc(initials(t.student_name)) + '</span><span class="sl-person__text"><span style="font-size:26px;line-height:1.15;font-weight:600">' + esc(t.student_name || 'Unknown card') + '</span><span class="sl-person__reg">' + esc((m && m.register_num) || t.card_uid) + (m ? ' · holds ' + m.holding + ' of ' + m.quota_limit : '') + '</span></span></div><div style="text-align:right"><div class="numeral-lg sl-num">' + esc(fmtTime(parseT(t.timestamp)).slice(0, 5)) + '</div><div class="sl-hint">' + esc((fresh ? 'Just saved · ' : '') + fmtWhen(t.timestamp).split(' ')[0]) + '</div></div></div>' + band +
        '<ol class="visit-items">' + itemsOf(t).map(function (n) { return '<li class="' + (S.enterTx === t.trans_id ? 'is-entering' : '') + '"><span class="ts">' + esc(fmtTime(parseT(t.timestamp))) + '</span><span style="font-weight:500;min-width:0;overflow-wrap:anywhere">' + esc(n) + '</span>' + (t.txn_type === 'BORROW' ? '<span class="sl-move sl-move--borrow">+ Borrow</span>' : '<span class="sl-move sl-move--return">− Return</span>') + '</li>'; }).join('') + '</ol>';
      setRegion(R('lv-visit'), html);
      if (S.enterTx === t.trans_id) { var lis = $all('.visit-items li.is-entering'); requestAnimationFrame(function () { lis.forEach(function (li) { li.classList.remove('is-entering'); }); }); S.enterTx = null; }
    }
    var e = S.txns.filter(function (x) { return isToday(x.timestamp) && x !== t; }).sort(function (a, b) { return parseT(b.timestamp) - parseT(a.timestamp); }).slice(0, 8);
    setRegion(R('lv-earlier'), e.length ? '<ul class="lines">' + e.map(function (x) { return '<li style="grid-template-columns:72px 1fr auto;display:grid;align-items:center;gap:12px"><span class="ts">' + esc(fmtTime(parseT(x.timestamp)).slice(0, 5)) + '</span><span><b style="font-weight:500">' + esc(x.student_name || x.card_uid) + '</b> <span class="sl-muted">· ' + (x.txn_type === 'BORROW' ? 'borrowed ' : 'returned ') + esc(x.scanned_qty) + '</span></span>' + checkOf(x) + '</li>'; }).join('') + '</ul>' : '<p class="note">No earlier visits today.</p>');
  };

  // Inventory
  B.inventory = function () {
    return head('Inventory', 'Every kind of equipment and each of its units, counted tag by tag.', '<button class="sl-btn sl-btn--secondary" type="button" data-act="csv-items">Export CSV</button><button class="sl-btn sl-btn--primary" type="button" data-act="add-item">Add equipment</button>') +
      help([['Add a tag', 'Tag UID + kind of equipment. The name becomes “Kind #next”.'], ['Or tap a blank tag twice', 'The reader adds it; name it here afterwards.'], ['Counts update themselves', 'Every tap at the reader moves a unit in or out.']]) + '</div>' +
      '<div class="toolbar"><div data-region="inv-chips"></div><span class="grow"></span><div class="seg" role="group" aria-label="View" data-region="inv-seg"></div></div>' +
      '<p class="result" data-region="inv-result" style="margin:0;font-size:13px;color:var(--color-ink-2)"></p><div data-region="inv-body"></div>' +
      '<details class="sec all-tags" data-region-holder="inv-tags"><summary class="sec-h"><h2>Every tag <span class="sl-count" data-region="inv-tag-n"></span></h2><span class="meta">rename, write or delete one tag</span></summary><div data-region="inv-tags"></div></details>';
  };
  function chips(key, list, counts) { return '<div class="sl-chips" role="group" aria-label="Filter">' + list.map(function (l) { return '<button class="sl-chip" type="button" data-act="filter" data-key="' + key + '" data-val="' + esc(l) + '" aria-pressed="' + (S.filter[key] === l) + '">' + esc(l) + ' <span class="sl-count">' + esc(counts[l]) + '</span></button>'; }).join('') + '</div>'; }
  function seg(key, list) { return list.map(function (l) { return '<button type="button" data-act="view" data-key="' + key + '" data-val="' + l[0] + '" aria-pressed="' + (S.view[key] === l[0]) + '">' + l[1] + '</button>'; }).join(''); }
  U.inventory = function () {
    var all = types(), f = S.filter.inventory;
    var rows = all.filter(function (t) { return (f === 'All' || (f === 'Available' && !t.low && !t.none) || (f === 'Low' && t.low) || (f === 'Out of stock' && t.none)) && (match(t.type) || t.units.some(function (u) { return match(u.item_name) || match(u.tag_uid); })); });
    setRegion(R('inv-chips'), chips('inventory', ['All', 'Available', 'Low', 'Out of stock'], { All: all.length, Available: all.filter(function (t) { return !t.low && !t.none; }).length, Low: all.filter(function (t) { return t.low; }).length, 'Out of stock': all.filter(function (t) { return t.none; }).length }));
    setRegion(R('inv-seg'), seg('inventory', [['table', 'Table'], ['tiles', 'Tiles'], ['board', 'Board']]));
    setRegion(R('inv-result'), 'Showing ' + plural(rows.length, 'kind') + ' · ' + plural(rows.reduce(function (n, t) { return n + t.total; }, 0), 'unit') + '.');
    var v = S.view.inventory, body;
    if (!S.items.length) body = empty('No equipment yet', 'Add a tag, or tap a blank tag twice at the reader.', '<button class="sl-btn sl-btn--primary" type="button" data-act="add-item">Add equipment</button>');
    else if (v === 'tiles') { var fam = {}, order = []; rows.forEach(function (t) { var c = catOf(t.type); if (!fam[c[1]]) { fam[c[1]] = []; order.push(c[1]); } fam[c[1]].push(t); }); order.sort(function (a, b) { return CATS.map(function (c) { return c[1]; }).concat(['Other equipment']).indexOf(a) - CATS.map(function (c) { return c[1]; }).concat(['Other equipment']).indexOf(b); }); var no = 0;
      body = '<div class="tile-fams">' + order.map(function (name) { return '<section class="tile-fam" aria-label="' + esc(name) + '"><h3 class="tile-fam__h">' + esc(name) + ' <span>' + fam[name].length + '</span></h3><div class="tiles">' + fam[name].map(function (t) { var i = no++; return '<a class="sl-tile sl-tile--' + catOf(t.type)[0] + '" href="#inventory" data-act="filter-type" data-val="' + esc(t.type) + '" aria-label="' + esc(t.type + ', ' + t.inl + ' of ' + t.total + ' in lab') + '"><span class="sl-tile__top"><span>' + two(i + 1) + '</span><span>' + esc(t.over ? 'OVERDUE' : '') + '</span></span><span class="sl-tile__sym">' + esc(symbol(t.type)) + '</span><span class="sl-tile__name">' + esc(t.type) + '</span><span class="sl-tile__foot"><span class="sl-tile__count"' + (t.none ? ' style="color:var(--color-bad)"' : '') + '>' + t.inl + '<span> / ' + t.total + ' in lab</span></span>' + strip(t.units, true) + '</span></a>'; }).join('') + '</div></section>'; }).join('') + '</div>'; }
    else if (v === 'board') {
      var cols = { in: [], out: [], bad: [] };
      rows.forEach(function (t) { t.units.forEach(function (u) { (u.status !== 'OUT' ? cols.in : isOver(u) ? cols.bad : cols.out).push(u); }); });
      var col = function (name, kind, list, cls) { return '<section class="col" aria-label="' + name + '"><div class="col-h">' + mark(kind, name) + '<span class="sl-mono">' + list.length + '</span></div>' + list.slice(0, 10).map(function (u) { return '<div class="ucard ' + cls + '"><b>' + esc(u.item_name) + '</b><span>' + esc(u.status === 'OUT' ? (u.holder_name || u.holder_uid) + ' · ' + since(u.since) : 'In the lab') + '</span><span class="sl-mono" style="font-size:12px;color:var(--color-muted)">' + esc(u.tag_uid) + '</span></div>'; }).join('') + (list.length > 10 ? '<span class="note">+ ' + (list.length - 10) + ' more</span>' : '') + '</section>'; };
      body = '<div class="board">' + col('In lab', 'ok', cols.in, '') + col('Borrowed', 'out', cols.out, 'out') + col('Overdue', 'bad', cols.bad, 'bad') + '</div>';
    } else body = '<div class="sl-table-wrap"><table class="sl-table"><caption class="sl-sr">Equipment kinds</caption><thead><tr><th scope="col">Equipment</th><th scope="col">Units</th><th scope="col" class="num">Total</th><th scope="col" class="num">In lab</th><th scope="col" class="num">Out</th><th scope="col">Status</th></tr></thead><tbody>' + (rows.length ? rows.map(function (t) { return '<tr><td><b class="wrap-name" style="font-weight:500;color:var(--color-ink)" title="' + esc(t.type) + '">' + esc(t.type) + '</b></td><td>' + strip(t.units) + '</td><td class="num sl-mono">' + t.total + '</td><td class="num sl-mono" style="color:var(--color-ink);font-weight:500">' + t.inl + '</td><td class="num sl-mono">' + t.out + '</td><td>' + stockMark(t) + '</td></tr>'; }).join('') : '<tr class="empty-row"><td colspan="6">No matches.</td></tr>') + '</tbody></table></div>';
    setRegion(R('inv-body'), body);
    var tags = S.items.filter(function (i) { return match(i.item_name) || match(i.tag_uid) || match(i.item_type); });
    setRegion(R('inv-tag-n'), S.q ? tags.length + ' of ' + S.items.length : String(S.items.length));
    var hold = $('.all-tags'); if (hold && S.q && !hold.dataset.auto) { hold.open = true; hold.dataset.auto = '1'; } if (hold && !S.q) delete hold.dataset.auto;
    setRegion(R('inv-tags'), S.items.length ? '<div class="sl-table-wrap"><table class="sl-table"><caption class="sl-sr">Every tag</caption><thead><tr><th scope="col">Unit</th><th scope="col">Tag UID</th><th scope="col">Inside the tag</th><th scope="col">Status</th><th scope="col"><span class="sl-sr">Actions</span></th></tr></thead><tbody>' + tags.map(function (i) {
      var w = i.write_status ? (i.write_status === 'pending' ? mark('info', 'Write waiting · tap the tag') : /^failed/.test(i.write_status) ? mark('bad', 'Write ' + i.write_status) : '') : '';
      return '<tr><td><b style="font-weight:500;color:var(--color-ink)">' + esc(i.item_name) + '</b><br><span class="sl-person__reg">' + esc(i.item_type) + '</span></td><td>' + tag(i.tag_uid) + '</td><td class="sl-mono" style="font-size:12px">' + esc(i.tag_text || (i.tag_status || '—')) + (w ? '<br>' + w : '') + '</td><td>' + (i.status !== 'OUT' ? mark('ok', 'In lab') : isOver(i) ? mark('bad', 'Overdue · ' + (i.holder_name || i.holder_uid)) : mark('out', 'With ' + (i.holder_name || i.holder_uid))) + '</td><td><div class="row-acts"><button class="sl-btn sl-btn--secondary btn-sm" type="button" data-act="edit-item" data-uid="' + esc(i.tag_uid) + '">Rename / write</button>' + (i.write_status === 'pending' ? '<button class="sl-btn sl-btn--secondary btn-sm" type="button" data-act="cancel-item-write" data-uid="' + esc(i.tag_uid) + '">Cancel write</button>' : '') + '<button class="sl-btn sl-btn--danger btn-sm" type="button" data-act="del-item" data-uid="' + esc(i.tag_uid) + '">Delete</button></div></td></tr>';
    }).join('') + '</tbody></table></div>' : '');
  };

  // Students
  B.students = function () {
    return head('Students', 'Everyone with an ID card, what they hold now, and their limit.', '<button class="sl-btn sl-btn--primary" type="button" data-act="add-member">Register card</button>') +
      help([['Tap a new ID card at the reader', 'It shows up below as “New card waiting”.'], ['Check the name and register number', 'Filled in from the text inside the card when there is some.'], ['Save student', 'The reader learns the card within 2 s.']]) + '</div>' +
      '<div data-region="st-new"></div>' +
      '<div class="toolbar"><div data-region="st-chips"></div><span class="grow"></span><div class="seg" role="group" aria-label="View" data-region="st-seg"></div></div><div data-region="st-body"></div>';
  };
  U.students = function () {
    var unk = (S.alerts.unknown || []);
    setRegion(R('st-new'), unk.length ? '<section class="sec"><div class="sec-h"><h2>New card waiting</h2><span class="meta">' + esc(plural(unk.length, 'card')) + ' tapped but not registered</span></div>' + unk.map(function (u) {
      var inside = insideText(u.card_uid), m = /^(BL\.\S+?)\s*-\s*(.+)$/.exec(inside || '');
      return '<div class="newcard"><div class="newcard__id">' + mark('info', 'Tapped ' + fmtWhen(u.last_seen)) + tag(u.card_uid) + '</div>' + field('n-' + u.card_uid, 'Name', m ? m[2] : '', '') + field('reg-' + u.card_uid, 'Register number', m ? m[1] : '', '') + '<button class="sl-btn sl-btn--primary" type="button" data-act="save-new" data-uid="' + esc(u.card_uid) + '">Save student</button><button class="sl-btn sl-btn--secondary" type="button" data-act="add-item" data-uid="' + esc(u.card_uid) + '">It is an item tag</button></div>';
    }).join('') + '</section>' : '');
    var all = S.members.map(function (m) { var h = held(m.card_uid); return { m: m, h: h, over: h.some(isOver) }; });
    var f = S.filter.students;
    var rows = all.filter(function (r) { return (f === 'All' || (f === 'Holding items' && r.h.length) || (f === 'Overdue' && r.over) || (f === 'All returned' && !r.h.length)) && (match(r.m.student_name) || match(r.m.register_num) || match(r.m.card_uid)); });
    setRegion(R('st-chips'), chips('students', ['All', 'Holding items', 'Overdue', 'All returned'], { All: all.length, 'Holding items': all.filter(function (r) { return r.h.length; }).length, Overdue: all.filter(function (r) { return r.over; }).length, 'All returned': all.filter(function (r) { return !r.h.length; }).length }));
    setRegion(R('st-seg'), seg('students', [['table', 'Table'], ['cards', 'Cards']]));
    if (!S.members.length) { setRegion(R('st-body'), empty('No students yet', 'Tap a student’s ID card at the reader, then save it here.', '<button class="sl-btn sl-btn--primary" type="button" data-act="add-member">Register card</button>')); return; }
    if (S.view.students === 'cards') {
      setRegion(R('st-body'), '<div class="wallet">' + rows.map(function (r) { return '<div class="idc ' + (r.over ? 'bad' : r.h.length ? '' : 'clear') + '"><span class="k">' + esc(r.m.card_uid) + '</span><b>' + esc(r.m.student_name) + '</b><span class="r">' + esc(r.m.register_num || 'No register number yet') + '</span><span class="t">' + r.h.map(function (i) { return '<span>' + esc(i.item_name) + '</span>'; }).join('') + '</span><span class="r" style="margin-top:auto">Holds ' + r.h.length + ' / ' + esc(r.m.quota_limit) + (r.over ? ' · overdue' : '') + '</span></div>'; }).join('') + '</div>');
      return;
    }
    setRegion(R('st-body'), '<div class="sl-table-wrap"><table class="sl-table"><caption class="sl-sr">Students</caption><thead><tr><th scope="col">Student</th><th scope="col">Register no.</th><th scope="col">Card UID</th><th scope="col">Holding</th><th scope="col">Items</th><th scope="col">Status</th><th scope="col"><span class="sl-sr">Actions</span></th></tr></thead><tbody>' + (rows.length ? rows.map(function (r) {
      var q = +r.m.quota_limit || 5;
      return '<tr><td><div class="sl-person"><span class="sl-avatar">' + esc(initials(r.m.student_name)) + '</span><span class="sl-person__text"><span class="sl-person__name" title="' + esc(r.m.student_name) + '">' + esc(r.m.student_name) + '</span></span></div></td><td class="sl-mono">' + esc(r.m.register_num || '—') + '</td><td class="sl-mono">' + esc(r.m.card_uid) + '</td><td><span class="sl-meter"><i aria-hidden="true">' + Array.apply(null, Array(Math.min(q, 10))).map(function (_, k) { return '<b class="' + (k < r.h.length ? 'on' : '') + '"></b>'; }).join('') + '</i>' + r.h.length + ' / ' + q + '</span></td><td><div class="sl-cell-tags">' + r.h.map(function (i) { return '<span class="sl-tag">' + esc(i.item_name) + '</span>'; }).join('') + '</div></td><td>' + (r.over ? mark('bad', 'Overdue') : r.h.length ? mark('out', 'Holding') : mark('ok', 'All returned')) + '</td><td><div class="row-acts"><button class="sl-btn sl-btn--secondary btn-sm" type="button" data-act="edit-member" data-uid="' + esc(r.m.card_uid) + '">Edit</button><button class="sl-btn sl-btn--danger btn-sm" type="button" data-act="del-member" data-uid="' + esc(r.m.card_uid) + '">Delete</button></div></td></tr>';
    }).join('') : '<tr class="empty-row"><td colspan="7">No matches.</td></tr>') + '</tbody></table></div>');
  };

  // History
  B.history = function () {
    return head('History', 'Every visit the reader saved. Nothing is deleted here.', '<button class="sl-btn sl-btn--primary" type="button" data-act="csv-history">Export CSV</button>') +
      help([['Each row is one visit', 'Borrow or return, with the items scanned.'], ['Flagged visits need a check', 'Mark them reviewed once you have checked with the student.'], ['Synced late', 'Saved on the reader while offline; the time is approximate.']]) + '</div>' +
      '<div class="toolbar"><div data-region="hi-chips"></div><span class="grow"></span><div class="seg" role="group" aria-label="View" data-region="hi-seg"></div></div><div data-region="hi-body"></div>';
  };
  U.history = function () {
    var f = S.filter.history, all = S.txns;
    var rows = all.filter(function (t) { return (f === 'All' || (f === 'Borrow' && t.txn_type === 'BORROW') || (f === 'Return' && t.txn_type === 'RETURN') || (f === 'Flagged' && t.status === 'PARTIAL')) && (match(t.student_name) || match(t.item_list) || match(t.card_uid)); });
    setRegion(R('hi-chips'), chips('history', ['All', 'Borrow', 'Return', 'Flagged'], { All: all.length.toLocaleString(), Borrow: all.filter(function (t) { return t.txn_type === 'BORROW'; }).length, Return: all.filter(function (t) { return t.txn_type === 'RETURN'; }).length, Flagged: all.filter(function (t) { return t.status === 'PARTIAL'; }).length }));
    setRegion(R('hi-seg'), seg('history', [['table', 'Table'], ['timeline', 'Timeline']]));
    if (!all.length) { setRegion(R('hi-body'), empty('No visits yet', 'The first visit at the reader will start this log.')); return; }
    if (S.view.history === 'timeline') {
      var today = rows.filter(function (t) { return isToday(t.timestamp); });
      setRegion(R('hi-body'), today.length ? '<div class="sl-table-wrap" style="padding:8px 16px">' + today.map(function (t) { var d = parseT(t.timestamp), h = d.getHours() + d.getMinutes() / 60; return '<div style="display:grid;grid-template-columns:220px minmax(0,1fr);gap:16px;align-items:center;min-height:44px;border-top:1px solid var(--color-hairline)"><span style="font-size:13px"><b style="font-weight:500">' + esc(t.student_name || t.card_uid) + '</b><br><span class="sl-person__reg">' + esc(fmtTime(d)) + ' · ' + esc(t.txn_type.toLowerCase()) + '</span></span><span class="dl-track" style="height:18px"><span class="dl-tick ' + (t.status === 'PARTIAL' ? 'p' : t.txn_type === 'RETURN' ? 'r' : '') + '" style="left:' + Math.max(0, Math.min(100, (h - 8) / 12 * 100)) + '%;top:2px;bottom:2px;width:6px"></span></span></div>'; }).join('') + '<div class="dl-hours" style="margin-left:236px;padding:8px 0"><span>08</span><span>10</span><span>12</span><span>14</span><span>16</span><span>18</span><span>20</span></div></div>' : '<p class="note">No visits today. Switch to Table for older visits.</p>');
      return;
    }
    var shown = rows.slice(0, 200);
    setRegion(R('hi-body'), '<div class="sl-table-wrap"><table class="sl-table"><caption class="sl-sr">Visit history</caption><thead><tr><th scope="col">Visit</th><th scope="col">When</th><th scope="col">Student</th><th scope="col">Type</th><th scope="col">Items</th><th scope="col" class="num">Scanned</th><th scope="col">Visit check</th><th scope="col"><span class="sl-sr">Actions</span></th></tr></thead><tbody>' + (shown.length ? shown.map(function (t) {
      return '<tr><td class="sl-mono">V-' + esc(t.trans_id) + '</td><td class="sl-mono nowrap">' + esc(fmtWhen(t.timestamp)) + '</td><td style="color:var(--color-ink);font-weight:500">' + esc(t.student_name || t.card_uid) + '</td><td>' + (t.txn_type === 'BORROW' ? mark('out', 'Borrow') : mark('ok', 'Return')) + '</td><td style="font-size:13px">' + esc(t.item_list || '—') + '</td><td class="num sl-mono">' + esc(t.scanned_qty) + (t.wanted_qty != null && t.wanted_qty !== t.scanned_qty ? ' / ' + esc(t.wanted_qty) : '') + '</td><td>' + checkOf(t) + (t.review_note ? '<br><span class="sl-hint">' + esc(t.review_note) + '</span>' : '') + '</td><td>' + (t.status === 'PARTIAL' ? '<button class="sl-btn sl-btn--secondary btn-sm" type="button" data-act="review" data-id="' + t.trans_id + '">Mark reviewed</button>' : '') + '</td></tr>';
    }).join('') : '<tr class="empty-row"><td colspan="8">No matches.</td></tr>') + '</tbody></table></div>' + (rows.length > 200 ? '<p class="note">Showing the latest 200 of ' + rows.length.toLocaleString() + '. Export CSV for all.</p>' : ''));
  };

  // Insights
  function mostBorrowed(days) {
    var c = {}, lim = nowT() - days * 86400000;
    S.txns.forEach(function (t) { if (t.txn_type !== 'BORROW' || parseT(t.timestamp) < lim) return; itemsOf(t).forEach(function (n) { var k = typeOf(n); c[k] = (c[k] || 0) + 1; }); });
    return Object.keys(c).map(function (k) { return [k, c[k]]; }).sort(function (a, b) { return b[1] - a[1]; });
  }
  B.insights = function () { return head('Insights', 'Patterns from saved visits, in plain words, to help plan stock.', '') + help([['Every saved visit is counted', 'Flagged and synced-late visits too.'], ['Darker blue means busier', 'Each square is one day.'], ['Hints are suggestions', 'You decide what to do.']]) + '</div><div data-region="in-body"></div>'; };
  U.insights = function () {
    if (!S.txns.length) { setRegion(R('in-body'), empty('Not enough visits yet', 'Insights appear after a few days of visits.')); return; }
    var n = nowT(), start = new Date(n.getFullYear(), n.getMonth(), n.getDate() - ((n.getDay() + 6) % 7) - 49);
    var counts = {}; S.txns.forEach(function (t) { var d = parseT(t.timestamp); if (d) { var k = d.toDateString(); counts[k] = (counts[k] || 0) + 1; } });
    var scale = ['#FFFFFF', '#E6F0FE', '#C5DBFC', '#92BAF9', '#5E98F7', '#2F7CF6', '#13254D'];
    var weeks = ''; var wd = [0, 0, 0, 0, 0, 0, 0];
    for (var w = 0; w < 8; w++) {
      var ws = new Date(start.getFullYear(), start.getMonth(), start.getDate() + w * 7);
      weeks += '<tr><th scope="row">' + ws.getDate() + ' ' + MN[ws.getMonth()] + '</th>';
      for (var d = 0; d < 7; d++) {
        var day = new Date(ws.getFullYear(), ws.getMonth(), ws.getDate() + d), c = counts[day.toDateString()] || 0, fut = day > n;
        wd[d] += c;
        var lvl = c === 0 ? 0 : c < 3 ? 1 : c < 6 ? 2 : c < 10 ? 3 : c < 15 ? 4 : c < 25 ? 5 : 6;
        weeks += '<td style="' + (fut ? 'background:transparent;border-style:dashed' : 'background:' + scale[lvl]) + '" title="' + esc(fmtDay(day) + ': ' + plural(c, 'visit')) + '"><span class="sl-sr">' + esc(fmtDay(day) + ': ' + plural(c, 'visit')) + '</span></td>';
      }
      weeks += '</tr>';
    }
    var wdn = ['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'], bi = wd.indexOf(Math.max.apply(null, wd));
    var mb = mostBorrowed(30), max = mb.length ? mb[0][1] : 1;
    var partial = S.txns.filter(function (t) { return t.status === 'PARTIAL' || t.status === 'REVIEWED'; }).length;
    var lent = S.items.filter(function (i) { return i.status === 'OUT' && parseT(i.since); }).map(function (i) { return nowT() - parseT(i.since); });
    var hints = [];
    types().forEach(function (t) { if (t.none) hints.push(t.type + ' is out of stock right now (all ' + t.total + ' units out). Buy more?'); else if (t.low) hints.push(t.type + ' is low: ' + t.inl + ' of ' + t.total + ' left.'); });
    if (mb[0]) hints.push(mb[0][0] + ' is the most borrowed kind in the last 30 days (' + plural(mb[0][1], 'time') + ').');
    if (partial) hints.push(plural(partial, 'visit') + ' had fewer scans than typed. A sign at the reader may help.');
    if ((S.alerts.unknown || []).length) hints.push(plural(S.alerts.unknown.length, 'card or tag') + ' tapped but not registered. Name them on Students or Reader & Cards.');
    setRegion(R('in-body'), '<div class="kpis"><div><b>' + S.txns.length.toLocaleString() + '</b><span>visits saved</span></div><div><b>' + (wd[bi] ? wdn[bi] : '—') + '</b><span>busiest day, last 8 weeks</span></div><div><b>' + esc(lent.length ? dur(lent.reduce(function (a, b) { return a + b; }, 0) / lent.length) : '—') + '</b><span>average time out (units out now)</span></div><div><b style="color:var(--color-bad)">' + partial + '</b><span>partial visits</span></div></div>' +
      '<div class="cols" style="grid-template-columns:minmax(0,1.2fr) minmax(0,1fr)"><section class="sec"><div class="sec-h"><h2>Visits per day</h2><span class="meta">last 8 weeks</span></div><table class="heat"><caption class="sl-sr">Visits per day, last 8 weeks</caption><thead><tr><th scope="col"><span class="sl-sr">Week of</span></th>' + wdn.map(function (x) { return '<th scope="col">' + x + '</th>'; }).join('') + '</tr></thead><tbody>' + weeks + '</tbody></table></section>' +
      '<section class="sec"><div class="sec-h"><h2>Most borrowed</h2><span class="meta">last 30 days</span></div>' + (mb.length ? '<ul class="bars">' + mb.slice(0, 8).map(function (m) { return '<li><span style="font-weight:500;overflow:hidden;text-overflow:ellipsis;white-space:nowrap">' + esc(m[0]) + '</span><span class="track" aria-hidden="true"><span class="fill" style="width:' + Math.round(m[1] / max * 100) + '%"></span></span><span class="sl-mono" style="text-align:right">' + m[1] + '</span></li>'; }).join('') + '</ul>' : '<p class="note">No borrows in the last 30 days.</p>') + '</section></div>' +
      '<section class="sec"><div class="sec-h"><h2>Hints</h2></div>' + (hints.length ? '<ul class="lines">' + hints.map(function (h) { return '<li><span>' + esc(h) + '</span></li>'; }).join('') + '</ul>' : '<p class="note">No hints right now.</p>') + '</section>');
  };

  // Reader & Cards
  B.reader = function () {
    return head('Reader & Cards', 'The reader’s status, writing text into cards and tags, and tags that still need a name.', '') +
      help([['Type the text', 'Up to 36 letters. The preview shows the reader screen.'], ['Send to reader', 'The reader picks the job up within 2 s.'], ['Tap the card', 'Leave the UID empty to write whichever card is tapped next.']]) + '</div>' +
      '<div class="cols" style="grid-template-columns:minmax(0,1.3fr) minmax(320px,1fr)"><section class="card" aria-labelledby="wr-h"><h2 id="wr-h">Write to card</h2><div class="form-row">' + field('w-uid', 'Card or tag UID (optional)', '', 'placeholder="Empty = next card tapped"') + field('w-label', 'Label on the reader (optional)', '', 'maxlength="21" placeholder="ESP32 DevKit #13"') + '</div>' +
      '<div class="sl-field"><label class="sl-label" for="w-text">Text to write</label><input class="sl-input sl-input--mono" id="w-text" maxlength="36" placeholder="BL.EN.U4CSE23118 - Rahul Menon"><span class="sl-hint" id="w-count">0 of 36 letters</span></div>' +
      '<div style="display:grid;grid-template-columns:minmax(0,300px) auto;gap:16px;align-items:end"><div><span class="sl-eyebrow">Reader will show</span><div id="w-preview" style="margin-top:8px"></div></div><button class="sl-btn sl-btn--primary" type="button" data-act="send-write">Send to reader</button></div><p class="note" data-region="w-off"></p><p class="err" id="w-err" role="alert"></p>' +
      '<div class="sec-h" style="margin-top:8px"><h2 style="font-size:16px">Write jobs</h2></div><div data-region="rd-jobs"></div></section>' +
      '<div style="display:grid;gap:24px;align-content:start"><div data-region="rd-node"></div></div></div>' +
      '<section class="sec"><div class="sec-h"><h2>Tags and cards without a name</h2><span class="meta">tapped at the reader</span></div><div data-region="rd-unknown"></div></section>';
  };
  function wPreview() { var t = ($('#w-text') || {}).value || ''; $('#w-count').textContent = t.length + ' of 36 letters'; $('#w-preview').innerHTML = oled(['WRITE TO CARD', t.slice(0, 21), t.slice(21, 36), 'Hold card on reader']); }
  U.reader = function () {
    setRegion(R('w-off'), online() ? '' : mark('inactive', 'Reader offline') + ' The job waits and starts when the reader is back.');
    if ($('#w-preview') && !$('#w-preview').innerHTML) wPreview();
    var jobs = S.jobs || [];
    setRegion(R('rd-jobs'), jobs.length ? '<ul class="lines">' + jobs.map(function (j) {
      var st = j.status === 'done' ? mark('ok', 'Written') : j.status === 'failed' ? mark('bad', 'Failed' + (j.error ? ': ' + j.error : '')) : j.status === 'active' ? mark('info', 'Reader waiting for the tap') : j.status === 'pending' ? mark('out', 'Waiting for the reader') : mark('inactive', 'Cancelled');
      return '<li><div class="line-top"><span class="line-title mono" style="font-size:13px">' + esc(j.text) + '</span>' + st + '</div><span class="line-text">' + esc(j.label || 'Any card') + (j.card_uid ? ' · card ' + esc(j.card_uid) : j.uid ? ' · for ' + esc(j.uid) : '') + ' · ' + esc(fmtWhen(j.done_at || j.created)) + '</span>' + (/pending|active/.test(j.status) ? '<span class="line-act"><button class="link-btn" type="button" data-act="cancel-job" data-id="' + j.job_id + '">Cancel</button></span>' : '') + '</li>';
    }).join('') + '</ul>' : '<p class="note">No write jobs yet.</p>');
    var n = S.sum && S.sum.node;
    setRegion(R('rd-node'), '<section class="card"><div style="display:flex;justify-content:space-between;align-items:center"><span class="mono" style="font-size:18px;font-weight:500">' + esc(n ? n.node_id.toUpperCase() : 'No reader yet') + '</span>' + (online() ? mark('ok', 'Online') : mark('inactive', n ? 'Offline' : 'Not seen')) + '</div><dl class="kv"><dt>Last heartbeat</dt><dd class="mono">' + esc(n ? ago(n.last_seen) : '—') + '</dd><dt>IP</dt><dd class="mono">' + esc(n ? n.ip : '—') + '</dd><dt>Visits today</dt><dd class="mono">' + esc((S.sum && S.sum.transactions_today) || 0) + '</dd><dt>Students</dt><dd class="mono">' + esc((S.sum && S.sum.members) || 0) + '</dd><dt>Tags</dt><dd class="mono">' + esc((S.sum && S.sum.items_total) || 0) + '</dd></dl>' + oled(idleRows()) + '<p class="sl-hint" style="margin:0">The reader checks in every 2 s while idle. Offline means no check-in for 20 s.</p></section>');
    var unk = S.alerts.unknown || [];
    setRegion(R('rd-unknown'), unk.length ? '<div class="sl-table-wrap"><table class="sl-table"><caption class="sl-sr">Unknown cards and tags</caption><thead><tr><th scope="col">UID</th><th scope="col">Inside</th><th scope="col">Last tapped</th><th scope="col" class="num">Taps</th><th scope="col"><span class="sl-sr">Actions</span></th></tr></thead><tbody>' + unk.map(function (u) { return '<tr><td>' + tag(u.card_uid) + '</td><td class="sl-mono" style="font-size:12px">' + esc(insideText(u.card_uid) || '—') + '</td><td class="sl-mono">' + esc(fmtWhen(u.last_seen)) + '</td><td class="num sl-mono">' + esc(u.taps) + '</td><td><div class="row-acts"><button class="sl-btn sl-btn--secondary btn-sm" type="button" data-act="add-item" data-uid="' + esc(u.card_uid) + '">Add as item</button><button class="sl-btn sl-btn--secondary btn-sm" type="button" data-act="name-uid" data-uid="' + esc(u.card_uid) + '">Register student</button></div></td></tr>'; }).join('') + '</tbody></table></div>' : '<p class="note">Every tapped card and tag has a name.</p>');
  };

  // Alerts
  B.alerts = function () { return head('Alerts', 'Things that need a person: flagged visits, overdue loans, unknown cards and a silent reader.', '') + help([['Each alert says what happened', 'With the action that fixes it.'], ['Flagged visits stay until reviewed', 'Mark reviewed after checking with the student.'], ['Overdue uses the loan limit', 'Change it in Settings.']]) + '</div><section class="sec"><div class="sec-h"><h2>Open</h2></div><div data-region="al-open"></div></section><section class="sec"><div class="sec-h"><h2>Reader event log</h2><span class="meta">latest 30</span></div><div data-region="al-log"></div></section>'; };
  U.alerts = function () {
    setRegion(R('al-open'), attentionList());
    var ev = S.alerts.events || [];
    setRegion(R('al-log'), ev.length ? '<div class="sl-table-wrap"><table class="sl-table"><caption class="sl-sr">Reader events</caption><thead><tr><th scope="col">When</th><th scope="col">Event</th><th scope="col">Detail</th></tr></thead><tbody>' + ev.map(function (e) { return '<tr><td class="sl-mono nowrap">' + esc(fmtWhen(e.timestamp)) + '</td><td>' + (/UNKNOWN|PARTIAL|FAIL/.test(e.event_type) ? mark('bad', e.event_type.replace(/_/g, ' ').toLowerCase()) : mark('info', e.event_type.replace(/_/g, ' ').toLowerCase())) + '</td><td style="font-size:13px;overflow-wrap:anywhere">' + esc(e.detail) + '</td></tr>'; }).join('') + '</tbody></table></div>' : empty('Nothing needs attention', 'Reader events will show up here.'));
  };

  // Guide
  B.guide = function () {
    return head('Guide', 'How SmartLab works, from the first tap to fixing the reader.', '') + '</div><article style="display:grid;gap:40px;max-width:70ch;font-size:15px;line-height:1.65;color:var(--color-ink-2)">' +
      '<section><h2 style="font-family:var(--font-serif);font-weight:400;font-size:28px;color:var(--color-primary);margin:0 0 8px">Getting started</h2><p>Each unit of equipment carries its own NFC tag, and each student an NFC ID card. One reader at the lab desk reads both and sends every visit to this server.</p><ol><li>Add tags on Inventory (or tap a blank tag twice at the reader).</li><li>Register student cards on Students.</li><li>Leave this page open; it updates every 2 seconds.</li></ol></section>' +
      '<section><h2 style="font-family:var(--font-serif);font-weight:400;font-size:28px;color:var(--color-primary);margin:0 0 8px">Borrowing at the reader</h2><p>Tap your ID card, tap each item, then tap your ID card again. A unit in the lab is borrowed; a unit you hold is returned. Each student can hold up to their limit (5 by default).</p></section>' +
      '<section><h2 style="font-family:var(--font-serif);font-weight:400;font-size:28px;color:var(--color-primary);margin:0 0 8px">Writing cards</h2><p>On Reader &amp; Cards, type up to 36 letters and choose Send to reader. The reader shows WRITE TO CARD; tap the card within 30 seconds. Student cards hold <span class="mono">REGNO - Name</span>.</p></section>' +
      '<section><h2 style="font-family:var(--font-serif);font-weight:400;font-size:28px;color:var(--color-primary);margin:0 0 8px">Troubleshooting</h2><details open><summary style="min-height:44px;font-weight:500;color:var(--color-ink);cursor:pointer">The reader shows offline</summary><p>Check the hotspot and that the ESP32 has power. Visits are kept on the reader and sent later (marked “Synced late”).</p></details><details><summary style="min-height:44px;font-weight:500;color:var(--color-ink);cursor:pointer">Can’t reach the SmartLab server</summary><p>Start <span class="mono">setup_and_start.bat</span> again and keep its window open.</p></details><details><summary style="min-height:44px;font-weight:500;color:var(--color-ink);cursor:pointer">A card keeps showing as unknown</summary><p>Register it on Students, or add it as an item on Reader &amp; Cards.</p></details></section></article>';
  };
  U.guide = function () {};

  // Settings
  B.settings = function () {
    return head('Settings', 'How SmartLab counts overdue loans, and how this screen looks.', '') + '</div>' +
      '<section class="card" style="max-width:720px"><h2>Lending</h2><div class="form-row">' + field('s-loan', 'Loan limit (hours) before a loan counts as overdue', String(loanH()), 'inputmode="decimal"') + '</div><p class="note">Saved on the server, so every computer counts overdue loans the same way. Items per student is set per student (Students › Edit). The visit time-out (30 s) is set in the reader firmware.</p><div><button class="sl-btn sl-btn--primary" type="button" data-act="save-settings">Save settings</button></div></section>' +
      '<section class="card" style="max-width:720px"><h2>Screens</h2><label style="display:flex;gap:10px;align-items:center;min-height:44px"><input type="checkbox" id="s-dark"' + (store('dark') === '1' ? ' checked' : '') + '> Dark mode on this computer</label><p class="note">Saved in this browser only. For the monitor beside the reader, open Live Desk and choose Monitor mode.</p></section>' +
      '<section class="danger" style="max-width:720px"><h2 style="margin:0;font-size:18px;color:var(--color-bad)">Delete everything</h2><p class="note">Removes every student, tag, visit and event. The tables stay, empty. This cannot be undone; keep a copy of lab_inventory.db first.</p><div><button class="sl-btn sl-btn--danger" type="button" data-act="reset">Delete all data…</button></div></section>';
  };
  U.settings = function () {};

  // ------------------------------------------------------------------ render + routing
  function current() { var h = (location.hash || '#overview').slice(1).split('?')[0]; return PAGES[h] ? h : 'overview'; }
  function render() {
    var p = current();
    $('#err-banner').hidden = S.ok || !S.loaded && S.ok;
    if (!S.ok) $('#err-banner').hidden = false;
    var n = S.sum && S.sum.node, on = online();
    $('#off-banner').hidden = !(S.ok && n && !on);
    if (n && !on) $('#off-text').textContent = 'No heartbeat since ' + ago(n.last_seen) + '. The reader keeps visits on board and sends them when it is back.';
    var led = '<span class="sl-led ' + (on ? 'sl-led--live' : 'sl-led--off') + '" aria-hidden="true"></span>';
    $('#tb-reader').innerHTML = led + esc(n ? n.node_id.toUpperCase() + ' · ' + (on ? ago(n.last_seen) : 'offline') : 'No reader yet');
    $('#rail-reader').innerHTML = led + esc(n ? n.node_id.toUpperCase() + ' · ' + (on ? 'online' : 'offline') : 'Reader not seen');
    var t = nowT(); $('#clock').textContent = fmtDay(t) + ' · ' + fmtTime(t);
    var c = alertCount(); $('#alert-count').textContent = c ? c : '';
    if (!S.loaded) return;
    if (U[p]) U[p]();
  }
  function route() {
    var p = current();
    $all('[data-page]').forEach(function (s) { s.hidden = s.getAttribute('data-page') !== p; });
    $all('.rail-link, .mbar a').forEach(function (a) { if (a.getAttribute('href') === '#' + p) a.setAttribute('aria-current', 'page'); else a.removeAttribute('aria-current'); });
    $('#crumb').innerHTML = PAGES[p];
    var sec = $('[data-page="' + p + '"]');
    if (!built[p]) { sec.innerHTML = B[p](); built[p] = true; }
    document.title = sec.getAttribute('aria-label') + ' — SmartLab';
    render();
  }

  // ------------------------------------------------------------------ actions
  function csv(name, head, rows) {
    var q = function (v) { v = v == null ? '' : String(v); return /[",\n]/.test(v) ? '"' + v.replace(/"/g, '""') + '"' : v; };
    var txt = [head].concat(rows).map(function (r) { return r.map(q).join(','); }).join('\n');
    var a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([txt], { type: 'text/csv' })); a.download = name; document.body.appendChild(a); a.click(); a.remove();
    toast('Export ready', name);
  }
  document.addEventListener('click', function (e) {
    var b = e.target.closest('[data-act]'); if (!b) return;
    var a = b.getAttribute('data-act'), uid = b.getAttribute('data-uid'), id = b.getAttribute('data-id');
    if (a === 'retry') load();
    else if (a === 'filter') { S.filter[b.getAttribute('data-key')] = b.getAttribute('data-val'); render(); }
    else if (a === 'filter-type') { e.preventDefault(); S.q = b.getAttribute('data-val'); $('#q').value = S.q; S.view.inventory = 'table'; render(); window.scrollTo(0, 0); }
    else if (a === 'find') { S.q = b.getAttribute('data-val'); $('#q').value = S.q; location.hash = '#students'; render(); }
    else if (a === 'view') { S.view[b.getAttribute('data-key')] = b.getAttribute('data-val'); render(); }
    else if (a === 'add-item') addItemDlg(uid || '');
    else if (a === 'add-member') addMemberDlg('', '', '');
    else if (a === 'name-uid') { var ins = insideText(uid), m = /^(BL\.\S+?)\s*-\s*(.+)$/.exec(ins || ''); addMemberDlg(uid, m ? m[2] : '', m ? m[1] : ''); }
    else if (a === 'edit-item') editItemDlg(uid);
    else if (a === 'edit-member') { var mm = S.members.filter(function (x) { return x.card_uid === uid; })[0]; if (mm) dialog('Edit ' + mm.student_name, field('name', 'Student name', mm.student_name, 'required') + field('reg', 'Register number', mm.register_num) + field('quota', 'Items allowed at once', String(mm.quota_limit), 'inputmode="numeric"'), 'Save', function (v) { return api('/api/members', { uid: uid, name: v.name, reg: v.reg, quota: v.quota }).then(function () { toast('Student saved', v.name); }); }); }
    else if (a === 'del-item') confirmDlg('Delete this tag?', 'The tag ' + uid + ' is removed from the inventory. Its past visits stay in History.', 'Delete tag', function () { return api('/api/items/delete', { uid: uid }).then(function () { toast('Tag deleted', uid); }); });
    else if (a === 'del-member') confirmDlg('Delete this student?', 'The card ' + uid + ' is removed. Past visits stay in History.', 'Delete student', function () { return api('/api/members/delete', { uid: uid }).then(function () { toast('Student deleted', uid); }); });
    else if (a === 'cancel-item-write') api('/api/items/cancel-write', { uid: uid }).then(function () { toast('Write cancelled', uid); load(); }).catch(function (er) { toast('Could not cancel', er.message, 'bad'); });
    else if (a === 'cancel-job') api('/api/write/cancel', { id: +id }).then(function () { toast('Write cancelled', ''); load(); }).catch(function (er) { toast('Could not cancel', er.message, 'bad'); });
    else if (a === 'review') dialog('Mark visit V-' + id + ' reviewed', field('note', 'Note', 'Checked by lab admin'), 'Mark reviewed', function (v) { return api('/api/review/' + id, { note: v.note }).then(function () { toast('Alert resolved', 'Visit V-' + id + ' reviewed'); }); });
    else if (a === 'save-new') { var nm = ($('#n-' + uid) || {}).value || '', rg = ($('#reg-' + uid) || {}).value || ''; if (!nm.trim()) { toast('Name needed', 'Type the student name first', 'bad'); return; } api('/api/members', { uid: uid, name: nm, reg: rg, quota: 5 }).then(function () { toast('Student saved', nm + ' · card ' + uid); load(); }).catch(function (er) { toast('Could not save', er.message, 'bad'); }); }
    else if (a === 'send-write') { var tx = $('#w-text').value.trim(); $('#w-err').textContent = ''; if (!tx) { $('#w-err').textContent = 'Type the text to write first.'; $('#w-text').focus(); return; } var off = !online(); api('/api/write', { uid: $('#w-uid').value.trim(), text: tx, label: $('#w-label').value.trim() }).then(function () { toast(off ? 'Queued for the reader' : 'Sent to reader', off ? 'The reader is offline. The write starts when it is back.' : 'Tap the card within 30 seconds'); $('#w-text').value = ''; wPreview(); load(); }).catch(function (er) { $('#w-err').textContent = er.message; }); }
    else if (a === 'monitor') { document.body.classList.toggle('monitor'); var on = document.body.classList.contains('monitor'); document.documentElement.setAttribute('data-theme', on ? 'monitor' : (store('dark') === '1' ? 'monitor' : 'light')); b.textContent = on ? 'Exit monitor mode' : 'Monitor mode'; if (on && document.documentElement.requestFullscreen) document.documentElement.requestFullscreen().catch(function () {}); }
    else if (a === 'save-settings') { var h = parseFloat($('#s-loan').value); if (!(h > 0)) { toast('Check the loan limit', 'Use a number of hours above 0', 'bad'); return; } b.classList.add('is-loading'); b.disabled = true; api('/api/settings', { loan_hours: h }).then(function () { toast('Settings saved', 'Loan limit ' + h + ' h, for every browser'); load(); }).catch(function (er) { toast('Could not save', er.message, 'bad'); }).then(function () { b.classList.remove('is-loading'); b.disabled = false; }); }
    else if (a === 'reset') dialog('Delete all data?', '<p class="note">Type <b class="mono">DELETE EVERYTHING</b> to confirm.</p>' + field('confirm', 'Confirmation', '', 'autocomplete="off"'), 'Delete everything', function (v) { return api('/api/admin/reset', { confirm: v.confirm }).then(function () { toast('All data deleted', ''); }); }, true);
    else if (a === 'csv-history') csv('smartlab-history.csv', ['visit', 'when', 'student', 'card_uid', 'type', 'items', 'typed', 'scanned', 'status', 'synced_late', 'review_note'], S.txns.map(function (t) { return [t.trans_id, t.timestamp, t.student_name, t.card_uid, t.txn_type, t.item_list, t.wanted_qty, t.scanned_qty, t.status, t.time_approx ? 'yes' : 'no', t.review_note]; }));
    else if (a === 'csv-items') csv('smartlab-inventory.csv', ['tag_uid', 'name', 'kind', 'status', 'holder', 'since'], S.items.map(function (i) { return [i.tag_uid, i.item_name, i.item_type, i.status, i.holder_name || i.holder_uid, i.since]; }));
  });
  document.addEventListener('input', function (e) {
    if (e.target.id === 'w-text') wPreview();
    if (e.target.id === 'q') { S.q = e.target.value.trim(); render(); }
  });
  document.addEventListener('change', function (e) {
    if (e.target.id === 's-dark') { store('dark', e.target.checked ? '1' : '0'); document.documentElement.setAttribute('data-theme', e.target.checked ? 'monitor' : 'light'); }
  });
  document.addEventListener('keydown', function (e) { if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') { e.preventDefault(); $('#q').focus(); } });
  window.addEventListener('hashchange', route);

  if (store('dark') === '1') document.documentElement.setAttribute('data-theme', 'monitor');
  route(); load();
  setInterval(function () { if (!document.hidden) load(); }, 2500);
})();
