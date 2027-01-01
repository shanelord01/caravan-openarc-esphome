/* Demo unit: stands in for a real unit so the caravan page runs on GitHub Pages with nothing real
 * behind it. It answers the page's /events stream and its REST and sign-in requests from a
 * sample Zone RV, and runs a small simulation: solar charging, loads that follow the switches,
 * and pumps that empty their tanks. Changes are kept in this browser only (localStorage).
 * Load it before caravan_ui.js. */
(function () {
  'use strict';
  var KEY = 'cvDemo1';
  var VERSION = '__VERSION__';   // the release build puts the version here
  if (VERSION.indexOf('__') === 0) VERSION = 'dev';

  // A Zone RV as RedVision names it: channel key (node.channel) and name.
  var NAMES = [
    ['48.15', 'Ceiling Lights Master'], ['48.16', 'Bed Light'], ['48.17', 'Kitchen Light'],
    ['48.18', 'Lounge Light'], ['48.19', 'Toilet Light'], ['49.13', 'External Lights'],
    ['49.17', 'GPS'], ['49.19', 'Apple TV'], ['49.9', 'Water Tank 3'], ['49.10', 'Grey Water'],
    ['50.13', 'Fresh Water Pump'], ['50.14', 'Water Tank 1'], ['50.15', 'Water Tank 2'],
    ['50.16', 'Water Tank 3'], ['50.17', 'Fridge'], ['50.19', 'Starlink'], ['50.21', 'Inverter'],
    ['50.9', 'Water Tank 1'], ['50.10', 'Water Tank 2']
  ];
  // Home Assistant slot name for each channel, as the firmware binds them.
  function slotName(key) {
    var p = key.split('.'), r = { 48: 1, 49: 2, 50: 3 }[p[0]], ch = +p[1];
    return ch <= 10 ? 'Module ' + r + ' Tank ' + (ch - 8) : 'Module ' + r + ' Output ' + (ch - 11);
  }
  // Current each output draws when on (A), and which tank a pump empties.
  var AMPS = { '48.15': 0.2, '48.16': 0.4, '48.17': 0.5, '48.18': 0.5, '48.19': 0.3, '49.13': 1.8,
    '49.17': 0.1, '49.19': 0.7, '50.13': 4, '50.14': 4, '50.15': 4, '50.16': 4, '50.17': 0, '50.19': 3.6, '50.21': 1.4 };
  var PUMPS = { '50.13': '50.9', '50.14': '50.9', '50.15': '50.10', '50.16': '49.9' };
  var START_ON = { '49.17': 1, '50.17': 1, '50.19': 1 };
  var START_TANK = { '50.9': 72, '50.10': 45, '49.9': 18, '49.10': 31 };

  var saved = {};
  try { saved = JSON.parse(localStorage.getItem(KEY) || '{}') || {}; } catch (e) { saved = {}; }
  saved.sw = saved.sw || {}; saved.txt = saved.txt || {}; saved.sel = saved.sel || {}; saved.num = saved.num || {};
  function persist() { try { localStorage.setItem(KEY, JSON.stringify(saved)); } catch (e) {} }

  /* ------------------------------------------------------------ entities */
  var E = {}, order = [];
  function add(dom, name, state, extra) {
    var id = dom + '/' + name;
    E[id] = { dom: dom, name: name, v: state, x: extra || {} };
    order.push(id);
  }
  var switchKeys = [], tankKeys = [], label = {};
  NAMES.forEach(function (n) {
    label[n[0]] = n[1];
    (+n[0].split('.')[1] <= 10 ? tankKeys : switchKeys).push(n[0]);
  });
  var sim = { soc: 86, tank: {}, fridge: 0, t: 0 };
  tankKeys.forEach(function (k) { sim.tank[k] = saved.tank && saved.tank[k] !== undefined ? saved.tank[k] : START_TANK[k]; });

  var SENS = [
    ['Battery State of Charge', '%', 0], ['Battery Voltage', 'V', 2], ['Battery Current', 'A', 1],
    ['Battery Power', 'W', 0], ['Battery Temperature', '°C', 1], ['Load Current', 'A', 1],
    ['Solar Power', 'W', 0], ['Solar Voltage', 'V', 1], ['Solar Current', 'A', 1], ['Solar Energy Today', 'Wh', 0],
    ['Car Input Voltage', 'V', 1], ['Car Input Current', 'A', 1], ['Mains Input Voltage', 'V', 0],
    ['Mains Input Current', 'A', 1], ['Charger Output Current', 'A', 1], ['Display Last Heard', 's', 0],
    ['Free Memory', 'B', 0], ['Largest Free Block', 'B', 0], ['Wi-Fi Signal', 'dBm', 0],
    ['Bluetooth Signal', 'dBm', 0], ['Bluetooth Disconnects', '', 0]
  ];
  SENS.forEach(function (s) { add('sensor', s[0], 0, { uom: s[1], dp: s[2] }); });
  tankKeys.forEach(function (k) { add('sensor', slotName(k), sim.tank[k], { uom: '%', dp: 0 }); });
  ['Mains Connected', 'Car Charging', 'Solar Charging', 'Display Busy', 'Pairing Required', 'Fault Active']
    .forEach(function (n) { add('binary_sensor', n, n === 'Solar Charging'); });
  add('text_sensor', 'Display Found', 'RedVision display');
  add('text_sensor', 'Bluetooth Link Status', 'Streaming');
  add('text_sensor', 'Bluetooth Last Disconnect', 'never');
  add('text_sensor', 'Active Faults', 'None');
  add('text_sensor', 'Charging Stage', 'Bulk');
  add('text_sensor', 'Battery Time Status', '');
  add('text_sensor', 'Level Sensor', saved.level && saved.level.off ? 'Not set up' : 'Set up');
  add('sensor', 'Battery Time Left', null, { uom: 'min' });
  add('sensor', 'Battery Time to Full', null, { uom: 'min' });
  add('text_sensor', 'Switch Names', NAMES.map(function (n) { return n[0] + '=' + n[1]; }).join('; '));
  add('text_sensor', 'Fixed Channels', '');
  // "?master=off" in the demo's address shows the page with RedVision's Master Switch holding
  // everything off but the fridge and inverter, as Zone RV sets it up.
  var MASTER_OFF = /[?&]master=off\b/.test(location.search);
  var LOCKED = MASTER_OFF ? switchKeys.filter(function (k) { return !/fridge|inverter/i.test(label[k]); }) : [];
  add('text_sensor', 'Master Power', MASTER_OFF ? 'Off' : 'On');
  add('text_sensor', 'Locked Outputs', LOCKED.join(' ') || 'none');
  // History the display keeps, newest first: a sunny month with a couple of cloudy spells.
  (function () {
    var wave = function (i, a, b) { return Math.sin(i * a + b) * 0.5 + 0.5; }, hrs = [], lo = [], hi = [], sd = [], sh = [], i;
    for (i = 0; i < 24; i++) {            // i hours ago, early evening now
      var hod = (18 - i + 24) % 24, sun = Math.max(0, Math.sin((hod - 6) / 13 * Math.PI));
      sh.push(Math.round(sun * 310 * (0.85 + 0.15 * wave(i, 2.1, 1))));
      hrs.push(Math.round(hod >= 7 && hod <= 17 ? Math.min(100, 74 + (hod - 7) * 4) : hod > 17 ? 98 - (hod - 18) * 1.5 : 80 - hod * 1.2));
    }
    for (i = 0; i < 30; i++) {
      var cloud = (i >= 8 && i <= 10) || i === 19 ? 0.35 : 1;
      sd.push(Math.round((1500 + 900 * wave(i, 0.9, 2)) * cloud));
      lo.push(Math.round(cloud < 1 ? 58 + 10 * wave(i, 1.7, 0) : 72 + 14 * wave(i, 1.3, 1)));
      hi.push(cloud < 1 ? Math.round(84 + 8 * wave(i, 2.3, 0)) : 100);
    }
    sd[0] = sh.reduce(function (a, b) { return a + b; }, 0);
    add('text_sensor', 'Battery Hourly Log', hrs.join(','));
    add('text_sensor', 'Battery Daily Lowest Log', lo.join(','));
    add('text_sensor', 'Battery Daily Highest Log', hi.join(','));
    add('text_sensor', 'Solar Daily Log', sd.join(','));
    add('text_sensor', 'Solar Hourly Log', sh.join(','));
  })();
  add('text_sensor', 'Module Types', '48=Rogue;49=Rogue;50=Rogue');
  add('text_sensor', 'Channel Map', NAMES.map(function (n) { return slotName(n[0]) + '=' + n[0]; }).join(';'));
  switchKeys.forEach(function (k) {
    add('switch', slotName(k), LOCKED.indexOf(k) >= 0 ? false : saved.sw[slotName(k)] !== undefined ? saved.sw[slotName(k)] : !!START_ON[k]);
  });
  add('switch', 'All Lights', false);
  add('switch', 'Show Load Split', saved.sw['Show Load Split'] !== undefined ? saved.sw['Show Load Split'] : true);
  // What the unit would have learned each switch draws, from the survey of a real van at 13.3 V.
  var DRAW = { 'Ceiling Lights Master': 1.2, 'Bed Light': 0.8, 'Kitchen Light': 1.9, 'Lounge Light': 1.7, 'Toilet Light': 1.5,
    'External Lights': 2.7, 'GPS': 0.08, 'Apple TV': 0.5, 'Fridge': 4.5, 'Starlink': 3.6, 'Inverter': 2.9, 'Water Tank 2': 3.4, 'Water Tank 3': 3.1 };
  function learnedText() { return switchKeys.filter(function (k) { return DRAW[label[k]]; }).map(function (k) {
    return slotName(k).replace(/^Module (\d) Output (\d+)$/, '$1.$2') + '=' + DRAW[label[k]].toFixed(2) + '/' + (3 + k.length % 4) + (/fridge|freezer/i.test(label[k]) ? 'f' : '') + ';';
  }).join(''); }
  add('text_sensor', 'Learned Loads', learnedText());
  add('text_sensor', 'Load Split', '');
  ['Read Switch Names', 'Pair Now', 'Check Now', 'Check for Update', 'Restart', 'Save Wi-Fi Networks', 'Relearn Loads',
    'Add to Home Assistant', 'VPN Reconnect']
    .forEach(function (n) { add('button', n, ''); });
  var SELECTS = {
    'Page Theme': [['Spring', 'Summer', 'Autumn', 'Winter'], 'Summer'],
    'Fitted In': [['Caravan', 'Camper', 'Motorhome', '4WD', 'Unit name'], 'Caravan'],
    'Page Mode': [['System', 'Light', 'Dark'], 'System'],
    'Display Connection': [['Always on', 'Connect when in use', 'Off (phone app)'], 'Always on'],
    'Battery Type': [['Gel', 'AGM', 'Lead acid', 'Calcium', 'Lithium', 'Heated lithium'], 'Lithium'],
    'System Mode': [['Touring', 'Storage'], 'Touring'],
    'Night Mode': [['Off', 'On'], 'On'],
    'Vehicle Ignition Input': [['Automatic', '12V', '24V', 'Ignition', 'Solar', 'Always On', 'Smart Alternator', 'Automatic LV'], 'Automatic']
  };
  Object.keys(SELECTS).forEach(function (n) { add('select', n, saved.sel[n] || SELECTS[n][1]); });
  add('number', 'Pairing Code', 0, { uom: '' });
  add('number', 'Check Every', saved.num['Check Every'] !== undefined ? saved.num['Check Every'] : 5, { uom: 'min' });
  // RedVision settings, at the values of a typical van.
  [['Battery Capacity', 400, 'Ah'], ['Battery Current Limit', 100, 'A'], ['Low SOC Alarm', 15, '%'], ['Battery Cutoff', 20, '%'], ['Low Voltage Alarm', 10.5, 'V', 1],
    ['Vehicle Current Limit', 50, 'A'], ['AC Current Limit', 10, 'A', 1], ['Storage AC Limit', 5, 'A', 1]].forEach(function (n) {
    add('number', n[0], saved.num[n[0]] !== undefined ? saved.num[n[0]] : n[1], { uom: n[2], dp: n[3] || 0 });
  });
  add('switch', 'Storage Profile', saved.sw['Storage Profile'] !== undefined ? saved.sw['Storage Profile'] : false);
  add('time', 'Night Mode Start', saved.txt['Night Mode Start'] || '20:00:00');
  add('time', 'Night Mode End', saved.txt['Night Mode End'] || '07:00:00');
  add('text', 'Storage Keep On', saved.txt['Storage Keep On'] || '');
  add('binary_sensor', 'Battery Calibrating', false);
  var TEXTS = {
    'Display MAC': 'D4:CA:6E:00:00:01', 'Page Title': 'Demo caravan',
    'Page Layout 1': '48.16~~~~~~d|48.17~~~~~~d|48.18~~~~~~d|48.19~~~~~~d|50.13~~~~o|master~~~1~', 'Page Layout 2': '', 'Page Layout 3': '', 'Page Layout 4': '',
    'Wi-Fi 1 Name': 'Van Wi-Fi', 'Wi-Fi 1 Password': '', 'Wi-Fi 2 Name': '', 'Wi-Fi 2 Password': '',
    'Wi-Fi 3 Name': '', 'Wi-Fi 3 Password': '',
    'All Lights Group': '48.16 48.17 48.18 48.19', 'Van Template': 'Zone RV', 'Timezone': 'Australia/Sydney|-36000|-39600|10.1.0.7200|4.1.0.10800', 'Dimmable Lights': '48.16 48.17 48.18 48.19'
  };
  Object.keys(TEXTS).forEach(function (n) { add('text', n, saved.txt[n] !== undefined ? saved.txt[n] : TEXTS[n]); });
  // A brightness for each light marked dimmable, as the unit has after its restart.
  function addDimmers() {
    String(E['text/Dimmable Lights'].v || '').split(' ').forEach(function (k) {
      var n = slotName(k) + ' Brightness';
      if (k && keyOf(slotName(k)) && !E['number/' + n]) add('number', n, saved.num[n] !== undefined ? saved.num[n] : 100, { uom: '%' });
    });
  }
  addDimmers();
  add('update', 'Firmware', 'NO UPDATE');
  add('text_sensor', 'Last Update', '1.10.00 installed 2027-01-05 19:42');
  add('switch', 'Install Updates Automatically', saved.sw['Install Updates Automatically'] !== undefined ? saved.sw['Install Updates Automatically'] : false);
  // Tailscale, as on an AtomS3R or Freenove board: shown connected, with a made-up address.
  add('binary_sensor', 'VPN Connected', true);
  add('text_sensor', 'VPN IP', '100.101.102.103');
  add('text_sensor', 'VPN Setup Hint', '');
  add('text_sensor', 'VPN Auth Key Source', 'Added 2026-12-01 09:00');
  add('switch', 'VPN Enabled', saved.sw['VPN Enabled'] !== undefined ? saved.sw['VPN Enabled'] : true);
  add('switch', 'VPN Detailed Log', saved.sw['VPN Detailed Log'] !== undefined ? saved.sw['VPN Detailed Log'] : false);
  add('text', 'VPN Auth Key Override', '');

  function keyOf(name) {
    for (var i = 0; i < NAMES.length; i++) if (slotName(NAMES[i][0]) === name) return NAMES[i][0];
    return null;
  }
  function on(key) { var e = E['switch/' + slotName(key)]; return !!(e && e.v); }

  /* -------------------------------------------------------- event stream */
  var streams = [];
  function msg(id) {
    var e = E[id], d = { id: id.replace('/', '-').toLowerCase().replace(/[^a-z0-9-]+/g, '_'), name_id: id, name: e.name };
    if (e.dom === 'sensor' || e.dom === 'number') {
      d.value = e.v; d.state = (typeof e.v === 'number' ? e.v.toFixed(e.x.dp || 0) : e.v) + (e.x.uom ? ' ' + e.x.uom : '');
      if (e.x.uom) d.uom = e.x.uom;
    } else if (e.dom === 'binary_sensor' || e.dom === 'switch') {
      d.value = !!e.v; d.state = e.v ? 'ON' : 'OFF';
    } else if (e.dom === 'update') {
      d.state = e.v; d.value = VERSION; d.current_version = VERSION; d.summary = 'Openarc ' + VERSION;
      d.release_url = 'https://github.com/shanelord01/caravan-openarc-esphome/releases';
    } else { d.state = String(e.v); d.value = String(e.v); }
    return JSON.stringify(d);
  }
  function emit(type, data) {
    streams.forEach(function (s) {
      if (s.closed) return;
      (s.h[type] || []).forEach(function (fn) { try { fn({ data: data }); } catch (err) {} });
    });
  }
  function push(id) { emit('state', msg(id)); }
  function pushAll() { order.forEach(push); }
  function set(id, v) { if (!E[id]) return; if (E[id].v !== v) { E[id].v = v; push(id); } }

  function FakeSource(url) {
    this.url = url; this.h = {}; this.readyState = 0; this.closed = false;
    var me = this;
    streams.push(me);
    setTimeout(function () {
      me.readyState = 1;
      (me.h.open || []).forEach(function (fn) { fn({}); });
      order.forEach(function (id) { (me.h.state || []).forEach(function (fn) { fn({ data: msg(id) }); }); });
    }, 250);
  }
  FakeSource.prototype.addEventListener = function (t, fn) { (this.h[t] = this.h[t] || []).push(fn); };
  FakeSource.prototype.removeEventListener = function (t, fn) {
    this.h[t] = (this.h[t] || []).filter(function (f) { return f !== fn; });
  };
  FakeSource.prototype.close = function () { this.closed = true; this.readyState = 2; };
  var RealSource = window.EventSource;
  window.EventSource = function (url, opts) {
    return /^\/?events$/.test(String(url).replace(location.origin, '')) ? new FakeSource(url) : new RealSource(url, opts);
  };

  /* ---------------------------------------------------------------- logs */
  function stamp() {
    var d = new Date();
    return [d.getHours(), d.getMinutes(), d.getSeconds()].map(function (n) { return (n < 10 ? '0' : '') + n; }).join(':');
  }
  function log(level, tag, text) { emit('log', '[' + stamp() + '][' + level + '][' + tag + ']: ' + text); }

  /* ----------------------------------------------------------- simulation */
  // The unit goes by the last hour. Here the fridge's cycles are evened out instead.
  function batteryTime(load, solar) {
    var amps = (sim.soc >= 99.5 ? 0 : solar / 13.6) - load + (on('50.17') ? sim.fridge - 1.8 : 0);
    var cut = parseFloat(E['number/Battery Cutoff'].v), h = 0, st;
    if (amps < -0.5) { h = 400 * (sim.soc - cut) / 100 / -amps; st = h <= 0 ? 'At or under cutoff' : h > 48 ? 'Over 2 days left' : 'Time left'; }
    else if (sim.soc >= 99.5) st = 'Full';
    else if (amps < 0.5) st = 'Holding steady';
    else { h = 400 * (100 - sim.soc) / 100 / amps; st = sim.soc >= 98 ? 'Nearly full' : h > 4 ? 'Charging slowly' : 'Time to full'; }
    var step = h < 2 ? 5 : h < 10 ? 30 : 60, m = Math.max(5, Math.round(h * 60 / step) * step);
    if (st === 'Time left') set('sensor/Battery Time Left', m);
    if (st === 'Time to full') set('sensor/Battery Time to Full', m);
    set('text_sensor/Battery Time Status', st);
  }
  function tick() {
    sim.t += 1;
    var solar = Math.max(0, 260 + 60 * Math.sin(sim.t / 40) + (Math.random() * 30 - 15));
    sim.fridge = sim.t % 30 < 12 ? 4.5 : 0;   // the compressor cycles
    var load = 0.5;
    switchKeys.forEach(function (k) { if (on(k)) load += k === '50.17' ? sim.fridge : AMPS[k] || 0.2; });
    var charger = sim.soc >= 99.5 ? Math.min(load, solar / 13.6) : solar / 13.6;
    var batt = charger - load;
    sim.soc = Math.max(5, Math.min(100, sim.soc + batt * (1 / 60) / 200 * 100));   // 2 s here is a minute there
    var volts = 12.6 + sim.soc * 0.0075 + batt * 0.012;
    Object.keys(PUMPS).forEach(function (k) {
      if (!on(k)) return;
      var t = PUMPS[k];
      sim.tank[t] = Math.max(0, sim.tank[t] - 1);
      sim.tank['49.10'] = Math.min(100, sim.tank['49.10'] + 0.5);
      if (sim.tank[t] === 0) { set('switch/' + slotName(k), false); log('W', 'demo', label[t] + ' is empty, pump off'); }
    });
    saved.tank = sim.tank; persist();
    var r = function (v, d) { var m = Math.pow(10, d); return Math.round(v * m) / m; };
    set('sensor/Battery State of Charge', r(sim.soc, 1));
    set('sensor/Battery Voltage', r(volts, 2));
    set('sensor/Battery Current', r(batt, 1));
    set('sensor/Battery Power', r(batt * volts, 0));
    set('sensor/Battery Temperature', r(23.5 + Math.sin(sim.t / 90), 1));
    set('sensor/Load Current', r(load, 1));
    showSplit(load);
    set('sensor/Solar Power', r(solar, 0));
    set('sensor/Solar Voltage', r(37.8 + Math.random(), 1));
    set('sensor/Solar Current', r(solar / 38, 1));
    set('sensor/Solar Energy Today', r(1840 + sim.t * solar / 1800, 0));
    set('sensor/Charger Output Current', r(charger, 1));
    set('sensor/Display Last Heard', r(Math.random() * 2, 0));
    set('sensor/Free Memory', 120000 + Math.round(Math.random() * 6000));
    set('sensor/Largest Free Block', 77824);
    set('sensor/Wi-Fi Signal', -54 - Math.round(Math.random() * 4));
    set('sensor/Bluetooth Signal', -60 - Math.round(Math.random() * 5));
    set('text_sensor/Charging Stage', sim.soc >= 99.5 ? 'Float' : batt > 0 ? 'Bulk' : 'Not Charging');
    batteryTime(load, solar);
    tankKeys.forEach(function (k) { set('sensor/' + slotName(k), Math.round(sim.tank[k])); });
    if (sim.t % 5 === 0) log('D', 'redarc_rbus', 'Battery ' + sim.soc.toFixed(1) + '% ' + volts.toFixed(2) + ' V, ' + batt.toFixed(1) + ' A');
    if (sim.t % 5 === 0) emit('ping', '');
  }

  /* --------------------------------------------------------------- loads */
  // Step by step, as the unit does it but about five times as fast: OFF, the owner's part, what has
  // its own battery, the baseline, each switch, items without one, then everything back.
  function slot(k) { return slotName(k).replace(/^Module (\d) Output (\d+)$/, '$1.$2'); }
  // A water pump: 0.5 A with the taps closed, 4.5 A with one open. Outside a test one is always open.
  function pumpOf(k) { return !!PUMPS[k] && loads[slot(k)].c === 'p'; }
  function drawOf(k) { return k === '50.17' ? sim.fridge : pumpOf(k) ? (test && !tap ? 0.5 : 4.5) : AMPS[k] || 0.2; }
  var loads = {}, items = [{ name: 'Router', always: 1 }, { name: 'Cameras', always: 1 }, { name: 'Roof fan', a: 0.3 }], test = null, byHand = 0, tap = 0, savedBase = 0, feeds = {};
  switchKeys.forEach(function (k) {
    loads[slot(k)] = { c: k === '50.17' ? 'f' : 'n' };
    if (DRAW[label[k]]) loads[slot(k)].a = DRAW[label[k]];
  });
  // ?loads=done: as it is after a run, with a few left.
  if (/[?&]loads=done\b/.test(location.search)) {
    switchKeys.forEach(function (k, i) { var l = loads[slot(k)]; if (l.c === 'f') return; l.c = PUMPS[k] ? 'p' : 'm'; l.a = PUMPS[k] ? 0.5 : drawOf(k); if (i % 7 !== 3) l.m = 1; if (PUMPS[k]) l.p = 4.5; });
    feeds = { power: 'none', wifi: 'none', pump: 'one' }; savedBase = 0.5;
  }
  loads[slot('48.17')].m = 1; loads[slot('48.17')].c = 'm'; loads[slot('48.17')].now = 1.2; loads[slot('48.17')].was = loads[slot('48.17')].a || 1.9;
  function keyAt(s) { return switchKeys.filter(function (k) { return slot(k) === s; })[0]; }
  function loadNow() { return 0.5 + byHand + switchKeys.reduce(function (a, k) { return a + (on(k) ? drawOf(k) : 0); }, 0); }
  function showSplit(load) {
    var s = 'total=' + load.toFixed(2) + ';', rest = load, p = '';
    switchKeys.forEach(function (k) { if (on(k) && loads[slot(k)].a !== undefined) { rest -= drawOf(k); p += slot(k) + '=' + drawOf(k).toFixed(2) + ';'; } });
    set('text_sensor/Load Split', s + 'mixed=' + Math.max(0, rest).toFixed(2) + ';base=0.50;' + p + (savedBase || test ? '' : on('50.17') ? 'hold=' + slot('50.17') + 'f;' : '') + 'steady=1;' + (test && !/^(restore|done)$/.test(test.step) ? 'test=1;' : ''));
  }
  function inAdd(k) { return test.add.split(',').indexOf(k) >= 0; }
  var BASE = /[?&]base=more\b/.test(location.search) ? 1.3 : /[?&]base=less\b/.test(location.search) ? 0.2 : 0.5;   // what the next run finds
  function goTo(step, stage) { test.step = step; test.stage = stage || 'rest'; test.at = Date.now(); test.ready = 0; delete test.item; delete test.adds; }
  function testTick() {
    if (!test || test.step === 'done') return;
    var t = (Date.now() - test.at) / 1000, k, todo;
    test['for'] = Math.floor(t * 5); test.left = Math.max(0, 1800 + (test.extra || 0) - Math.floor((Date.now() - test.t0) / 200));
    if (!/^(restore|done)$/.test(test.step)) {
      if (test.left <= 60) test.ending = 1; else delete test.ending;
      if (!test.left) { stopTest('time'); return; }
    } else delete test.ending;
    test.load = Math.round(loadNow() * 100) / 100;
    var pick = function (c) { return switchKeys.filter(function (x) { return c.indexOf(loads[slot(x)].c) >= 0 && (!test.add || c.indexOf('f') >= 0 || inAdd(slot(x))); }); };
    if (test.step === 'off') {
      todo = switchKeys.filter(function (x) { return on(x) && (/[fmp]/.test(loads[slot(x)].c) || loads[slot(x)].c === 'b' && test.add && !inAdd(slot(x))); });
      if (!todo.length) goTo('hand_off');
      else if (t > 1) { setSwitch(slotName(todo[0]), false); test.item = slot(todo[0]); test.at = Date.now(); }
    } else if (/^(hand_off|heater|base|hand_on|pump_on)$/.test(test.step)) {
      test.ready = t > 3 ? 1 : 0;
      delete test.base; delete test.was; delete test.same; delete test.go;
      if (test.step === 'base' && test.add && savedBase && test.ready) { test.base = BASE; test.was = savedBase; if (Math.abs(BASE - savedBase) < 0.15) test.same = 1; }
      if (test.step === 'base' && (!test.add || test.ready && (!savedBase || test.same))) test.go = 1;
    }
    else if (test.step === 'battery') {
      todo = pick('b').filter(on);
      if (test.stage === 'settling') { if (t > 3) { loads[test.item].s = drawOf(keyAt(test.item)); loads[test.item].m = 2; measured(keyAt(test.item), loads[test.item].s); test.results.push({ o: test.item, r: 'o', a: loads[test.item].s }); goTo('battery'); } }
      else if (!todo.length) goTo('base');
      else if (t <= 2) test.item = slot(todo[0]);
      else { k = todo[0]; setSwitch(slotName(k), false); goTo('battery', 'settling'); test.item = slot(k); }
    } else if (test.step === 'items') {
      todo = pick('mp').filter(function (x) { return !test.did[x]; });
      k = test.item && keyAt(test.item);
      if (test.stage === 'rest') {
        if (todo.length) test.item = slot(todo[0]);
        if (!todo.length) goTo('pump');
        else if (t > 2) { k = todo[0]; setSwitch(slotName(k), true); goTo('items', 'running'); test.item = slot(k); }
      } else if (test.stage === 'running') {
        test.adds = drawOf(k);
        if (t > 6 || test.skip) { setSwitch(slotName(k), false); test.stage = 'settling'; test.at = Date.now(); delete test.adds; }
      } else if (t > 2) {
        if (!test.skip) { loads[slot(k)].a = drawOf(k); loads[slot(k)].m = 1; measured(k, drawOf(k)); delete loads[slot(k)].now; }
        test.results.push(test.skip ? { o: slot(k), r: 'k' } : { o: slot(k), r: 'o', a: drawOf(k) });
        test.did[k] = 1; test.skip = 0; goTo('items');
      }
    } else if (test.step === 'pump') {
      todo = pick('p').filter(function (x) { return !test.tapped[x]; });
      if (!todo.length) goTo(!test.add || inAdd('own') ? 'hand' : 'restore');
      else if (t <= 2) test.item = slot(todo[0]);
      else { k = todo[0]; setSwitch(slotName(k), true); goTo('pump_on'); test.item = slot(k); }
    } else if (test.step === 'pump_run') { test.adds = 4; if (t > 6) { k = test.item; goTo('pump_back'); test.item = k; test.adds = 4; test.ready = 1; } }
    else if (test.step === 'pump_end') {
      if (t > 2) {
        k = keyAt(test.item);
        (feeds.pump === 'one' ? pick('p') : [k]).forEach(function (x) { test.tapped[x] = 1; loads[slot(x)].p = 4.5; });
        test.results.push({ o: test.item, r: 'o', a: 4.5, p: 1 }); setSwitch(slotName(k), false); goTo('pump');
      }
    } else if (test.step === 'hand_run') { test.adds = 0.3; if (t > 6) { goTo('hand_back'); test.adds = 0.3; } }
    else if (test.step === 'hand_end') { if (t > 2) { items = items.filter(function (i) { return i.name !== test.name; }); items.push({ name: test.name, a: 0.3 }); test.results.push({ name: test.name, r: 'o', a: 0.3 }); goTo('hand'); } }
    else if (test.step === 'restore') {
      todo = test.back.filter(function (x) { return !on(x); });
      if (!todo.length) goTo('done'); else if (t > 1) { setSwitch(slotName(todo[0]), true); test.at = Date.now(); }
    }
  }
  function stopTest(why) {
    if (test.item && (test.stage !== 'rest' || /^pump_/.test(test.step)) && on(keyAt(test.item)) && test.back.indexOf(keyAt(test.item)) < 0) setSwitch(slotName(keyAt(test.item)), false);
    test.why = why; goTo('restore');
  }
  // Measured figures replace what was learned.
  function measured(k, a) { DRAW[label[k]] = a; set('text_sensor/Learned Loads', learnedText()); }
  setInterval(testTick, 300);
  /* -------------------------------------------------------- level sensor */
  // Answers /auth/level as components/level_sensor does, with a van that sways a little. "?level=1.2,-3" in the
  // demo's address sets the tilt, side to side then front to back.
  var LEVEL_AT = (/[?&]level=(-?[\d.]+),(-?[\d.]+)/.exec(location.search) || [0, 0.7, -0.6]).slice(1).map(Number);
  var lvs = saved.level = saved.level || { units: 'mm', width: 2100, length: 4500, hitch: null, at: 0 };
  var lvOpen = 0, lvFound = 0, lvFind = '';
  function lvLength(mm) {
    mm = Math.abs(mm);
    if (lvs.units !== 'in') return Math.max(5, Math.round(mm / 5) * 5) + ' mm';
    var q = Math.max(1, Math.round(mm / 25.4 * 4)), part = ['', '\u00bc', '\u00bd', '\u00be'][q % 4];
    return (q < 4 ? '' : Math.floor(q / 4)) + part + ' in';
  }
  function lvDeg(d) { return Math.max(0.1, Math.abs(d)).toFixed(1) + '\u00b0'; }
  function lvRise(d, l) { return Math.sin(d * Math.PI / 180) * l; }
  function lvSits(roll, pitch) {
    var flat = Math.abs(roll) <= 0.2, even = Math.abs(pitch) <= 0.2;
    return { side: { lean: flat ? '' : roll > 0 ? 'left' : 'right', deg: lvDeg(roll), by: flat || !lvs.width ? '' : lvLength(lvRise(roll, lvs.width)) },
      front: { nose: even ? '' : pitch < 0 ? 'down' : 'up', deg: lvDeg(pitch), by: even || !lvs.length ? '' : lvLength(lvRise(pitch, lvs.length)) } };
  }
  function levelReply(q, method) {
    var now = Date.now(), fit = E['select/Fitted In'].v, motor = fit === 'Motorhome' || fit === '4WD', wob = Math.sin(now / 4000) * 0.02;
    var roll = LEVEL_AT[0] + wob, pitch = LEVEL_AT[1] + wob, a = q['do'];
    if (method !== 'GET') {
      if (q.val === 'rain') lvs.rain = a === 'save' ? [roll, pitch] : null;
      else if (a === 'save') { lvs.hitch = pitch; lvs.at = Math.floor(now / 1000); }
      else if (a === 'clear') lvs.hitch = null;
      else if (a === 'find' || a === 'no') { lvFind = 'finding'; lvFound = now; }
      else if (a === 'cancel') lvFind = '';
      else if (a === 'use' || a === 'remove') { lvs.off = a === 'remove'; lvs.hitch = lvs.rain = null; lvFind = ''; set('text_sensor/Level Sensor', lvs.off ? 'Not set up' : 'Set up'); }
      else if (a === 'units') lvs.units = q.val;
      else if (/^(width|length)$/.test(a)) {
        var n = +q.val, lim = { width: [1000, 4000], length: [1000, 15000] }[a];
        if (n && (n < lim[0] || n > lim[1])) return reply({ error: 'That size doesn\'t look right.' }, 409);
        lvs[a] = n;
      }
      persist();
    }
    if (lvFind === 'finding' && now - lvFound > 3000) lvFind = 'trial';
    var open = q.open === '1';
    if (method === 'GET') { if (!open) lvOpen = 0; else if (!lvOpen) lvOpen = now; }
    open = open || !!lvOpen;
    var state = lvFind === 'finding' ? 'finding' : !lvFind && lvs.off ? 'off' : open && now - lvOpen > 1500 || lvFind === 'trial' ? 'live' : 'connecting';
    var j = { state: state, set: !lvs.off, motor: motor, units: lvs.units, trial: lvFind === 'trial', width: lvs.width, length: lvs.length, ago: 120 };
    if (lvs.hitch !== null && !motor) j.hitch = { at: lvs.at };
    if (lvs.rain) {
      j.rain = lvSits(lvs.rain[0], lvs.rain[1]);
      if (state === 'live') j.rain.here = Math.max(Math.abs(roll - lvs.rain[0]), Math.abs(pitch - lvs.rain[1])) <= 0.2;
    }
    if (state === 'live') {
      j.roll = roll; j.pitch = pitch;
      Object.assign(j, lvSits(roll, pitch));
      if (j.hitch) {
        var go = lvRise(lvs.hitch, lvs.length || 4500) - lvRise(pitch, lvs.length || 4500), ready = go <= 5 && go >= -25;
        j.hitch['do'] = ready ? '' : go > 0 ? 'raise' : 'lower'; j.hitch.by = ready ? '' : lvs.length ? lvLength(go) : lvDeg(lvs.hitch - pitch);
      }
    }
    return reply(j);
  }
  function loadsReply(q, method) {
    if (method === 'GET') {
      var j = { loads: loads, items: items };
      if (savedBase) j.saved_base = savedBase;
      if (feeds.power) j.power = feeds.power;
      if (feeds.wifi) j.wifi = feeds.wifi;
      if (feeds.pump) j.pump = feeds.pump;
      if (feeds.heating) j.heating = feeds.heating;
      if (test) { j.test = {}; Object.keys(test).forEach(function (k) { if (!/^(at|t0|back|did|tapped|skip|extra)$/.test(k)) j.test[k] = test[k]; }); if (!test.ready) delete j.test.ready; }
      return reply(j);
    }
    var a = q['do'], s = test && test.step;
    if (a === 'start') {
      String(q.val || '').split(';').forEach(function (p) { p = p.split('='); if (loads[p[0]]) loads[p[0]].c = p[1]; else if (p[1] && p[0] !== 'add') feeds[p[0]] = p[1]; });
      test = { t0: Date.now(), results: [], did: {}, tapped: {} };
      tap = 0;
      if (/(^|;)add=/.test(q.val || '')) { test.adding = 1; test.add = /(?:^|;)add=([^;]*)/.exec(q.val)[1]; }
      test.back = switchKeys.filter(function (k) { return on(k) && /[fmbp]/.test(loads[slot(k)].c); })
        .sort(function (x, y) { return (loads[slot(y)].c === 'f') - (loads[slot(x)].c === 'f'); });
      goTo('off'); testTick(); showSplit(loadNow());
    } else if (a === 'stop' && test && !/^(restore|done)$/.test(s)) stopTest('stop');
    else if (a === 'more' && test && test.ending) test.extra = (test.extra || 0) + 60 * q.val;
    else if (a === 'close') test = null;
    else if (a === 'feeds') { feeds[q.val] = q.out || 'none'; if (loads[q.out]) loads[q.out].c = 'k'; }
    else if (a === 'pumps') feeds.pump = q.val;
    else if (a === 'heating') { if (q.val === 'none') delete feeds.heating; else feeds.heating = q.val; }
    else if (a === 'choice' && loads[q.out]) loads[q.out].c = q.val;
    else if (a === 'use' && loads[q.out]) { loads[q.out].a = loads[q.out].now; delete loads[q.out].now; }
    else if (a === 'keep' && loads[q.out]) delete loads[q.out].now;
    else if (a === 'unname') items = items.filter(function (i) { return i.name !== q.text; });
    else if (a === 'forget') (q.out ? [q.out] : Object.keys(loads)).forEach(function (k) { delete loads[k].m; delete loads[k].now; if (q.val === 'all') savedBase = 0; if (q.out) { delete loads[k].a; delete loads[k].s; } });
    else if (a === 'base') { items = items.filter(function (i) { return !i.always; }); String(q.text || '').split('\n').forEach(function (n) { if (n) items.push({ name: n, always: 1 }); }); test.base_saved = 1; savedBase = test.base || 0.5; goTo('items'); }
    else if (a === 'auto') savedBase = 0;
    else if (a === 'heater') { goTo('heater'); test.name = q.text; }
    else if (a === 'item') { goTo('hand_on'); test.name = q.text; }
    else if (a === 'skip') {
      if (s === 'items') test.skip = 1;
      else if (/^pump_/.test(s)) { var pk = keyAt(test.item); tap = 0; test.tapped[pk] = 1; test.results.push({ o: test.item, r: 'k', p: 1 }); setSwitch(slotName(pk), false); goTo('pump'); }
      else goTo(s === 'heater' ? 'hand_off' : 'hand'); }
    else if (a === 'next' && /^pump_/.test(s) && q.val === s) { var it = test.item; tap = s === 'pump_on' ? 1 : 0; goTo(s === 'pump_on' ? 'pump_run' : 'pump_end'); test.item = it; }
    else if (a === 'next' && s === 'heater' && q.val === s) { test.results = test.results.filter(function (r) { return r.name !== test.name; }); test.results.push({ name: test.name, r: 'o', a: 1.3 }); items = items.filter(function (i) { return i.name !== test.name; }); items.push({ name: test.name, a: 1.3 }); goTo('hand_off'); }
    else if (a === 'next' && (!q.val || q.val === s)) goTo({ hand_off: 'battery', heater: 'hand_off', base: 'items', hand: 'restore', hand_on: 'hand_run', hand_back: 'hand_end' }[s] || s);
    return reply({ ok: true });
  }

  /* ------------------------------------------------------------- requests */
  var lightsT = [];
  function groupKeys() { return String(E['text/All Lights Group'].v || '').split(/\s+/).filter(function (k) { return label[k]; }); }
  function setAllLights(v) {
    lightsT.forEach(clearTimeout); lightsT = [];
    groupKeys().forEach(function (k, i) {
      lightsT.push(setTimeout(function () { setSwitch(slotName(k), v); }, i * 150));
    });
  }
  function setSwitch(name, v) {
    if (name === 'All Lights') { setAllLights(v); return; }
    if (LOCKED.indexOf(keyOf(name)) >= 0) return;
    if (v && E['number/' + name + ' Brightness']) set('number/' + name + ' Brightness', 100);   // switching on brings it back at 100%
    if (name === 'Storage Profile') {   // as on the unit: only the kept outputs stay on, the rest come back after
      var keep = ' ' + (E['text/Storage Keep On'].v || '') + ' ';
      if (v && !E['switch/Storage Profile'].v) {
        saved.wasOn = switchKeys.filter(on);
        saved.wasOn.forEach(function (k) { if (keep.indexOf(' ' + k + ' ') < 0) setSwitch(slotName(k), false); });
      } else if (!v && E['switch/Storage Profile'].v) {
        (saved.wasOn || []).forEach(function (k) { if (!on(k)) setSwitch(slotName(k), true); });
        saved.wasOn = [];
      }
      set('switch/' + name, v); saved.sw[name] = v; persist(); return;
    }
    if (name === 'VPN Enabled') { set('switch/' + name, v); set('binary_sensor/VPN Connected', v); saved.sw[name] = v; persist(); return; }
    set('switch/' + name, v);
    saved.sw[name] = v; persist();
    var k = keyOf(name);
    if (k) log('I', 'redarc_rbus', (label[k] || name) + ' ' + (v ? 'on' : 'off'));
    var g = groupKeys();
    set('switch/All Lights', g.length > 0 && g.every(on));
  }
  function press(name) {
    log('I', 'button', name + ' pressed');
    if (name === 'Read Switch Names') {
      log('I', 'redarc_rbus', 'Reading channel labels from 3 Rogues');
      setTimeout(function () { log('I', 'redarc_rbus', 'Channel label read finished: 99 channels'); push('text_sensor/Switch Names'); }, 3000);
    } else if (name === 'Check for Update') {
      setTimeout(function () { log('I', 'update', 'Version ' + VERSION + ' is the latest'); }, 800);
    } else if (name === 'VPN Reconnect') {
      set('binary_sensor/VPN Connected', false); set('text_sensor/VPN Setup Hint', 'Reconnecting...');
      setTimeout(function () { set('text_sensor/VPN Setup Hint', ''); set('binary_sensor/VPN Connected', !!E['switch/VPN Enabled'].v); }, 3000);
    } else if (name === 'Restart' || name === 'Add to Home Assistant') {
      log('I', 'app', 'Rebooting safely (the demo pretends)');
      streams.forEach(function (s) { (s.h.error || []).forEach(function (fn) { fn({}); }); });
      setTimeout(function () { streams.forEach(function (s) { (s.h.open || []).forEach(function (fn) { fn({}); }); }); pushAll(); }, 3000);
    } else if (name === 'Save Wi-Fi Networks') {
      log('I', 'wifi_list', 'Wi-Fi networks saved (the demo does not restart)');
    } else if (name === 'Pair Now' || name === 'Check Now') {
      log('I', 'redarc_rbus', 'Connected to the display');
    }
  }
  function reply(obj, status) {
    return Promise.resolve(new Response(JSON.stringify(obj), { status: status || 200, headers: { 'Content-Type': 'application/json' } }));
  }
  function form(body) {
    var o = {};
    String(body || '').split('&').forEach(function (p) {
      if (!p) return;
      var i = p.indexOf('='), k = i < 0 ? p : p.slice(0, i), v = i < 0 ? '' : p.slice(i + 1);
      o[decodeURIComponent(k.replace(/\+/g, ' '))] = decodeURIComponent(v.replace(/\+/g, ' '));
    });
    return o;
  }
  var authState = { set: true, master: true, access: false, guest: 'control', signed_in: true, role: 'admin', level: 3, admin: true, codes: 5, recovered: false,
    kiosks: [{ id: 3, name: 'Lounge tablet' }] };
  var demoNow = Math.floor(Date.now() / 1000);
  var crashState = { on: false, board: 'atoms3r', crashes: [], restarts: [
    { when: demoNow - 3 * 3600, ran: 187200, crash: false, free: 73, big: 31, why: 'Software restart: Firmware update installed' },
    { when: demoNow - 190800, ran: -1, crash: false, free: -1, big: -1, why: 'Power on' }] };
  function handle(path, query, method, body) {
    var parts = path.split('/').map(decodeURIComponent);   // ['', dom, name, action]
    var dom = parts[1], name = parts[2], act = parts[3], q = form(body || query);
    if (dom === 'auth') {
      if (name === 'state') return reply(authState);
      if (name === 'password') return reply({ ok: true });
      if (name === 'loads') return loadsReply(q, act === 'stop' ? 'POST' : method);
      if (name === 'level') return levelReply(q, method);
      if (name === 'codes') return reply({ codes: ['DEMO-1111', 'DEMO-2222', 'DEMO-3333', 'DEMO-4444', 'DEMO-5555'] });
      if (name === 'guest') { authState.guest = q.mode; return reply({ ok: true }); }
      if (name === 'access') { authState.access = !!q['new']; return reply({ ok: true }); }
      if (name === 'kiosk_remove') { authState.kiosks = authState.kiosks.filter(function (k) { return String(k.id) !== q.id; }); return reply({ ok: true }); }
      if (name === 'crash') {
        if (q['do'] === 'on' || q['do'] === 'off') crashState.on = q['do'] === 'on';
        if (q['do'] === 'clear') { crashState.crashes = []; crashState.restarts = crashState.restarts.slice(0, 1); }
        return reply(crashState);
      }
      if (name === 'master') { set('text_sensor/Master Power', q['do'] === 'on' ? 'On' : 'Off'); return reply({ ok: true }); }
      if (name === 'kiosk') return reply({ error: 'The demo stays an admin, so you can keep exploring.' }, 400);
      return reply({ error: 'Signing out does nothing in the demo.' }, 400);
    }
    var id = dom + '/' + name, e = E[id];
    if (!e) return reply({ error: 'not found' }, 404);
    if (method === 'GET') {
      var r = JSON.parse(msg(id));
      if (dom === 'select') r.option = SELECTS[name][0];
      return reply(r);
    }
    if (dom === 'switch') setSwitch(name, act === 'toggle' ? !e.v : act === 'turn_on');
    else if (dom === 'button') press(name);
    else if (dom === 'select' && q.option !== undefined) { set(id, q.option); saved.sel[name] = q.option; persist(); }
    else if (dom === 'number' && q.value !== undefined) {
      set(id, +q.value); saved.num[name] = +q.value; persist();
      var lit = name.replace(/ Brightness$/, '');   // a level turns the light on at that level
      if (lit !== name && E['switch/' + lit] && !E['switch/' + lit].v) { set('switch/' + lit, true); saved.sw[lit] = true; persist(); }
    }
    else if (dom === 'time' && q.value !== undefined) { set(id, q.value); saved.txt[name] = q.value; persist(); }
    else if (dom === 'text' && q.value !== undefined) {
      if (/password|auth key/i.test(name)) set(id, '');   // never kept, as on the unit
      else { set(id, q.value); saved.txt[name] = q.value; persist(); }
      if (name === 'Dimmable Lights') addDimmers();
      if (name === 'All Lights Group') set('switch/All Lights', groupKeys().length > 0 && groupKeys().every(on));
    } else if (dom === 'update') log('I', 'update', 'Already on ' + VERSION);
    return reply({});
  }
  var realFetch = window.fetch.bind(window);
  window.fetch = function (input, opts) {
    var url = typeof input === 'string' ? input : input.url;
    var u = new URL(url, location.href);
    if (u.origin === location.origin && /^\/(auth|switch|text|select|number|button|update|sensor|binary_sensor|text_sensor|time)\//.test(u.pathname))
      return handle(u.pathname, u.search.slice(1), ((opts && opts.method) || 'GET').toUpperCase(), opts && opts.body);
    return realFetch(input, opts);
  };

  /* --------------------------------------------------------------- banner */
  function banner() {
    if (document.getElementById('demo-banner')) return;
    var b = document.createElement('div');
    b.id = 'demo-banner';
    b.setAttribute('role', 'note');
    b.style.cssText = 'position:fixed;left:50%;bottom:12px;transform:translateX(-50%);z-index:8;display:flex;gap:10px;' +
      'align-items:center;padding:8px 14px;border-radius:999px;background:rgba(20,16,12,.82);color:#fff;font:13px system-ui,' +
      '-apple-system,sans-serif;box-shadow:0 4px 18px rgba(0,0,0,.25);max-width:calc(100% - 24px)';
    b.style.whiteSpace = 'nowrap';
    b.title = 'This is a demo. Nothing here is connected to a real caravan.';
    b.innerHTML = '<span>Demo, no real caravan</span>' +
      '<a href="../" style="color:#ffd9a0">Install</a>' +
      '<button type="button" style="font:inherit;color:#ffd9a0;background:none;border:0;padding:0;cursor:pointer;text-decoration:underline">Reset</button>';
    b.querySelector('button').addEventListener('click', function () {
      try { localStorage.removeItem(KEY); localStorage.removeItem('cvSetupSkipped'); localStorage.removeItem('cvTplUndo'); } catch (e) {}
      location.hash = ''; location.reload();
    });
    document.body.appendChild(b);
    document.body.style.paddingBottom = '56px';
  }
  /* ------------------------------------------------- page text for translators */
  // openarcCollectText() in the browser console: visits every view of the page, collects its
  // English text and the messages in caravan_ui.js, and downloads en.json for web/lang/.
  window.openarcCollectText = async function () {
    var wait = function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); };
    var seen = {};
    var grab = function () { window.__openarcText(document.getElementById('app')).forEach(function (t) { seen[t] = 1; }); };
    var hashes = ['', '#settings', '#help', '#history', '#loads', '#level', '#quick', '#steps', '#settings/measure', '#settings/startover', '#customise', '#templates', '#logs', '#setup'];
    ['van', 'display', 'net', 'access', 'unit', 'extras', 'loads', 'aircon', 'level', 'battery', 'charger', 'master', 'night', 'storage', 'look', 'bright', 'pages', 'chip',
      'bluetooth', 'pairing', 'wifi', 'phones', 'tailscale', 'diag'].forEach(function (p) { hashes.push('#settings/' + p); });
    for (var i = 0; i < hashes.length; i++) {
      if (document.activeElement) document.activeElement.blur();   // the page waits while a field has focus
      location.hash = hashes[i]; await wait(1500); grab();
      if (hashes[i] === '#setup') {
        for (var k = 0; k < 12; k++) {
          var nx = document.querySelector('[data-act="wiznext"]');
          if (!nx) break;
          nx.click(); await wait(500);
          if (document.activeElement) document.activeElement.blur();
          await wait(300); grab();
        }
      }
    }
    // Messages shown as a toast or asked as a question: whole string literals only.
    var src = await (await fetch('caravan_ui.js')).text();
    var re = /\b(?:say|confirm)\('((?:[^'\\]|\\.)*)'\)/g, m;
    while ((m = re.exec(src))) seen[m[1].replace(/\\n/g, '\n').replace(/\\'/g, "'")] = 1;
    var out = { '@name': 'English' };
    Object.keys(seen).sort().forEach(function (k) { out[k] = k; });
    location.hash = '';
    window.__openarcEn = out;
    if (window.__openarcSave) { await fetch(window.__openarcSave, { method: 'POST', body: JSON.stringify(out) }); return 'saved'; }
    var a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([JSON.stringify(out, null, 2) + '\n'], { type: 'application/json' }));
    a.download = 'en.json'; a.click();
    return Object.keys(out).length - 1 + ' texts';
  };
  function start() {
    setTimeout(banner, 0);
    new MutationObserver(banner).observe(document.body, { childList: true });
    setInterval(tick, 2000);
    tick();
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', start); else start();
})();
