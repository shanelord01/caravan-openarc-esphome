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
    ['Bluetooth Signal', 'dBm', 0], ['Bluetooth Disconnects', '', 0],
    ['Temperature 1', '°C', 1], ['Temperature 1 Last Heard', 's', 0], ['Temperature 1 Signal', 'dBm', 0], ['Temperature 1 Sensor Battery', 'V', 2],
    ['Temperature 2', '°C', 1], ['Temperature 2 Last Heard', 's', 0], ['Temperature 2 Signal', 'dBm', 0], ['Temperature 2 Sensor Battery', 'V', 2],
    ['Temperature 3', '°C', 1], ['Temperature 3 Last Heard', 's', 0], ['Temperature 3 Signal', 'dBm', 0], ['Temperature 3 Sensor Battery', 'V', 2],
    ['Temperature 4', '°C', 1], ['Temperature 4 Last Heard', 's', 0], ['Temperature 4 Signal', 'dBm', 0], ['Temperature 4 Sensor Battery', 'V', 2]
  ];
  SENS.forEach(function (s) { add('sensor', s[0], 0, { uom: s[1], dp: s[2] }); });
  tankKeys.forEach(function (k) { add('sensor', slotName(k), sim.tank[k], { uom: '%', dp: 0 }); });
  ['Mains Connected', 'Car Charging', 'Solar Charging', 'Display Busy', 'Pairing Required', 'Fault Active']
    .forEach(function (n) { add('binary_sensor', n, n === 'Solar Charging'); });
  add('text_sensor', 'Display Found', 'RedVision display');
  add('text_sensor', 'Temperature Sensors Found', '');
  add('text_sensor', 'Bluetooth Link Status', 'Streaming');
  add('text_sensor', 'Bluetooth Last Disconnect', 'never');
  add('text_sensor', 'Active Faults', 'None');
  add('text_sensor', 'Charging Stage', 'Bulk');
  add('text_sensor', 'Switch Names', NAMES.map(function (n) { return n[0] + '=' + n[1]; }).join('; '));
  add('text_sensor', 'Fixed Channels', '');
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
    add('switch', slotName(k), saved.sw[slotName(k)] !== undefined ? saved.sw[slotName(k)] : !!START_ON[k]);
  });
  add('switch', 'All Lights', false);
  add('switch', 'Show Load Split', saved.sw['Show Load Split'] !== undefined ? saved.sw['Show Load Split'] : true);
  // What the unit would have learned each switch draws, from the survey of a real van at 13.3 V.
  var DRAW = { 'Ceiling Lights Master': 1.2, 'Bed Light': 0.8, 'Kitchen Light': 1.9, 'Lounge Light': 1.7, 'Toilet Light': 1.5,
    'External Lights': 2.7, 'GPS': 0.08, 'Apple TV': 0.5, 'Fridge': 4.0, 'Starlink': 2.5, 'Inverter': 2.9, 'Water Tank 2': 3.4, 'Water Tank 3': 3.1 };
  add('text_sensor', 'Learned Loads', switchKeys.filter(function (k) { return DRAW[label[k]]; }).map(function (k) {
    return slotName(k).replace(/^Module (\d) Output (\d+)$/, '$1.$2') + '=' + DRAW[label[k]].toFixed(2) + '/' + (3 + k.length % 4) + (/fridge|freezer/i.test(label[k]) ? 'f' : '') + ';';
  }).join(''));
  ['Read Switch Names', 'Pair Now', 'Check Now', 'Check for Update', 'Restart', 'Save Wi-Fi Networks', 'Relearn Loads',
    'Add to Home Assistant', 'VPN Reconnect']
    .forEach(function (n) { add('button', n, ''); });
  var SELECTS = {
    'Page Theme': [['Spring', 'Summer', 'Autumn', 'Winter'], 'Summer'],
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
  [['Battery Capacity', 400, 'Ah'], ['Battery Current Limit', 100, 'A'], ['Low SOC Alarm', 15, '%'], ['Low Voltage Alarm', 10.5, 'V', 1],
    ['Vehicle Current Limit', 50, 'A'], ['AC Current Limit', 10, 'A', 1], ['Storage AC Limit', 5, 'A', 1]].forEach(function (n) {
    add('number', n[0], saved.num[n[0]] !== undefined ? saved.num[n[0]] : n[1], { uom: n[2], dp: n[3] || 0 });
  });
  add('switch', 'Storage Profile', saved.sw['Storage Profile'] !== undefined ? saved.sw['Storage Profile'] : false);
  add('time', 'Night Mode Start', saved.txt['Night Mode Start'] || '20:00:00');
  add('time', 'Night Mode End', saved.txt['Night Mode End'] || '07:00:00');
  add('text', 'Storage Keep On', saved.txt['Storage Keep On'] || '');
  add('binary_sensor', 'Battery Calibrating', false);
  var TEXTS = {
    'Display MAC': 'D4:CA:6E:00:00:01', 'Temperature Sensor 1': 'D4:CA:6E:00:0A:01 fridge', 'Temperature Sensor 2': 'D4:CA:6E:00:0A:02 freezer',
    'Temperature Sensor 3': '', 'Temperature Sensor 4': '',
    'Page Title': 'Demo caravan',
    'Page Layout 1': '48.16~~~~~~d|48.17~~~~~~d|48.18~~~~~~d|48.19~~~~~~d|50.13~~~~o', 'Page Layout 2': '', 'Page Layout 3': '', 'Page Layout 4': '',
    'Wi-Fi 1 Name': 'Van Wi-Fi', 'Wi-Fi 1 Password': '', 'Wi-Fi 2 Name': '', 'Wi-Fi 2 Password': '',
    'Wi-Fi 3 Name': '', 'Wi-Fi 3 Password': '',
    'All Lights Group': '48.16 48.17 48.18 48.19', 'Van Template': 'Zone RV', 'Dimmable Lights': '48.16 48.17 48.18 48.19'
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
    // Three made-up RuuviTags: in the fridge, in the freezer and one not set up yet.
    var tags = { 'D4:CA:6E:00:0A:01': r(4 + Math.sin(sim.t / 60), 1), 'D4:CA:6E:00:0A:02': r(-18 + Math.sin(sim.t / 70), 1), 'D4:CA:6E:00:0A:03': r(22 + Math.sin(sim.t / 50), 1) };
    set('text_sensor/Temperature Sensors Found', Object.keys(tags).map(function (m) { return m + ' ' + tags[m].toFixed(1) + ' -71'; }).join('; '));
    [1, 2, 3, 4].forEach(function (i) {
      var v = tags[String(E['text/Temperature Sensor ' + i].v).slice(0, 17)], none = v === undefined, n = 'sensor/Temperature ' + i;
      set(n, none ? NaN : v);
      set(n + ' Last Heard', none ? NaN : 1);
      set(n + ' Signal', none ? NaN : -71);
      set(n + ' Sensor Battery', none ? NaN : 2.98);
    });
    set('text_sensor/Charging Stage', sim.soc >= 99.5 ? 'Float' : batt > 0 ? 'Bulk' : 'Not Charging');
    tankKeys.forEach(function (k) { set('sensor/' + slotName(k), Math.round(sim.tank[k])); });
    if (sim.t % 5 === 0) log('D', 'redarc_rbus', 'Battery ' + sim.soc.toFixed(1) + '% ' + volts.toFixed(2) + ' V, ' + batt.toFixed(1) + ' A');
    if (sim.t % 5 === 0) emit('ping', '');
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
  var authState = { set: true, access: false, guest: 'control', signed_in: true, role: 'admin', level: 3, admin: true, codes: 5, recovered: false,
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
      if (name === 'codes') return reply({ codes: ['DEMO-1111', 'DEMO-2222', 'DEMO-3333', 'DEMO-4444', 'DEMO-5555'] });
      if (name === 'guest') { authState.guest = q.mode; return reply({ ok: true }); }
      if (name === 'access') { authState.access = !!q['new']; return reply({ ok: true }); }
      if (name === 'kiosk_remove') { authState.kiosks = authState.kiosks.filter(function (k) { return String(k.id) !== q.id; }); return reply({ ok: true }); }
      if (name === 'crash') {
        if (q['do'] === 'on' || q['do'] === 'off') crashState.on = q['do'] === 'on';
        if (q['do'] === 'clear') { crashState.crashes = []; crashState.restarts = crashState.restarts.slice(0, 1); }
        return reply(crashState);
      }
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
      if (/^Temperature Sensor \d$/.test(name) && q.value) [1, 2, 3, 4].forEach(function (i) {   // as on the unit: a tag has one place
        var o = 'Temperature Sensor ' + i;
        if (o !== name && String(E['text/' + o].v).slice(0, 17) === q.value.slice(0, 17)) { set('text/' + o, ''); saved.txt[o] = ''; persist(); }
      });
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
    var hashes = ['', '#settings', '#help', '#history', '#loads', '#customise', '#templates', '#logs', '#setup'];
    ['van', 'display', 'net', 'access', 'unit', 'loads', 'aircon', 'temps', 'tadd', 'temp1', 'tpick1', 'battery', 'charger', 'night', 'storage', 'look', 'bright', 'pages', 'chip',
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
