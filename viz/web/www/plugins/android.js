// Android (android_srf, SensorServerNode).
//   Main tab "Android": graphs of the IMU (acceleration, turning speed, orientation), of the GPS error (once there is a fix) and of how often each arrives, and the phone's
//     attitude.
//   Right panel "Android": status, message, rates, sample age, clock offset, position, the topics to read, then one on/off button per kind of data (the
//     node's enable_* parameters through params/set; the state comes back in the same status).
// Module URL options: ?status=<diagnostics name> · ?node=<SensorServerNode> · ?imu=<imu topic> · ?gps=<gps topic>
import { attitude } from './attitude.js';
import { axisLines, timeChart } from './time_chart.js';
import { topicPicker } from './topic_picker.js';
import { button, buttonRow, element, row, setLevel } from './util.js';

const params = new URL(import.meta.url).searchParams;
const NAME = params.get('status') || 'Android';
const NODE = params.get('node') || 'sensor_server';
const IMU_TOPIC = params.get('imu') || 'imu/data';
const GPS_TOPIC = params.get('gps') || 'gps/fix';
const LEVELS = ['ok', 'warn', 'bad'];
const NO_DATA = 3000;  // ms
const STREAMS = [  // [diagnostics key ("off" when switched off), parameter, label, line of the rate graph]
  ['imu_rate', 'enable_imu', 'imu', { name: 'IMU', color: '#cdd6e4' }],
  ['gps_rate', 'enable_gps', 'gps', { name: 'GPS', color: '#9ccc65' }],
];

const STYLE = `
.android-tab { position:absolute; inset:0; display:flex; flex-direction:column; background:#0b0f15; }
.android-bar { flex:none; display:flex; align-items:center; gap:14px; padding:8px 12px; background:#121821; border-bottom:1px solid #263041; color:#8e9bb0; font-size:12px; }
.android-bar .title { color:#e8eef8; font-weight:600; white-space:nowrap; }
.android-bar .now { flex:1; min-width:0; overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
.android-body { flex:1; min-height:0; display:flex; }
.android-side { flex:none; width:260px; display:flex; flex-direction:column; gap:8px; padding:8px; border-left:1px solid #263041; }
.android-side > div { flex:1; min-height:0; max-height:260px; }
@media (max-width: 900px) { .android-side { width:150px; } }
`;

const DEGREES = 180 / Math.PI;
function rollPitchYaw({ x, y, z, w }) {
  return [Math.atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)), Math.asin(Math.max(-1, Math.min(1, 2 * (w * y - z * x)))),
    Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))].map((angle) => angle * DEGREES);
}

export function init(host) {
  // ---- the device's last status: the panel, the tab and its notice all read it here ----
  let latest = null;
  let at = 0;
  const fresh = () => !!latest && performance.now() - at <= NO_DATA;
  const get = (key) => (latest?.values || []).find((entry) => entry.key === key)?.value ?? '-';

  // ---- right panel: status, then the switches ----
  const body = host.addPanel('Android');
  const status = row(body, 'status');
  const rates = STREAMS.map(([, , label]) => row(body, label));
  const orientation = row(body, 'orientation');
  const turning = row(body, 'turning');
  const acceleration = row(body, 'acceleration');
  const bad = row(body, 'bad messages');
  const age = row(body, 'sample age');
  for (const node of [...rates, turning, acceleration]) node.style.fontWeight = '600';
  const clock = row(body, 'clock offset');
  const position = row(body, 'position');
  const buttons = buttonRow(body);
  const toggles = STREAMS.map(([key, param, label]) => {
    const b = button(buttons, label, async () => {
      const next = get(key) === 'off';
      b.disabled = true;
      const r = await host.rpc('params/set', { node: NODE, parameters: { [param]: next } })
        .catch((error) => ({ results: [{ successful: false, reason: error.message }] }));
      b.disabled = false;
      const result = (r.results || [])[0] || {};
      host.toast?.(result.successful ? `${label}: ${next ? 'on' : 'off'}` : `${label}: ${result.reason || 'failed'}`);
    });
    b.title = `${NODE} parameter ${param}`;
    return b;
  });

  // ---- main tab: the graphs, the attitude ----
  if (!document.getElementById('android-style')) {
    const style = element('style', '', STYLE);
    style.id = 'android-style';
    document.head.append(style);
  }
  const view = host.addView({ id: 'android', title: 'Android' });
  const tab = element('div', 'android-tab'), bar = element('div', 'android-bar'), now = element('span', 'now'), content = element('div', 'android-body');
  tab.append(bar, content);
  view.panel.append(tab);
  const chart = timeChart(content);
  bar.append(element('span', 'title', 'Android'), now, chart.controls);
  const cells = {
    acceleration: chart.cell({ title: '가속도', unit: 'm/s²', lines: axisLines(), minRange: 2 }),
    turning: chart.cell({ title: '도는 빠르기', unit: '°/s', lines: axisLines(), minRange: 10, digits: 1 }),
    orientation: chart.cell({ title: '방향', unit: '°', lines: axisLines('roll', 'pitch', 'yaw'), minRange: 10, wrap: 360, digits: 1 }),
    rate: chart.cell({ title: '초당 횟수', unit: 'Hz', lines: STREAMS.map(([, , , line]) => line), gap: 3, minRange: 10, floor: 0, digits: 1 }),
    gps: chart.cell({ title: 'GPS 오차 (σ)', unit: 'm', lines: [{ name: '옆으로', color: '#cdd6e4' }, { name: '위로', color: '#f0b35a' }], gap: 5, minRange: 5, floor: 0, digits: 1, optional: true }),
  };
  const side = element('div', 'android-side'), pose = element('div');
  side.append(pose);
  content.append(side);
  const phone = attitude(pose, [0.5, 1, 0.07]);

  // Why there is nothing to see, and what to do about it ('' = all is well)
  const trouble = () => {
    if (!fresh()) return `${NAME} 값이 오지 않는다 — 고른 로봇에 ${NODE} 노드가 켜져 있는지 본다`;
    if (get('connected') !== 'true') return `${NAME} 연결 안 됨 — ${latest.message}`;
    if (get('imu_rate') === 'off') return 'IMU 가 꺼져 있다 — 오른쪽 Android 패널의 imu 단추로 켠다';
    if (imu.available === false) return `${imu.topic} 을(를) 지금 내는 곳이 없다 — 오른쪽 Android 패널에서 다른 토픽을 고른다`;
    return Number(get('imu_rate')) > 0 ? '' : latest.message;
  };
  const pick = (options) => {  // settings: which topics this tab reads, above the switches
    const picker = topicPicker(body, host, { qos: 'sensor', ...options });
    buttons.before(picker.element);
    return picker;
  };
  const onImu = (message) => {
    if (!fresh()) return;  // another device of this robot may use the same topic
    const { stamp } = message.header, { orientation: q, angular, linear } = message;
    const known = q.x !== 0 || q.y !== 0 || q.z !== 0;  // exactly "no turn" = the phone gives no orientation
    cells.acceleration.push(stamp, [linear.x, linear.y, linear.z]);
    cells.turning.push(stamp, [angular.x, angular.y, angular.z].map((v) => v * DEGREES));
    cells.orientation.push(stamp, known ? rollPitchYaw(q) : []);
    phone.set(known ? q : null);
  };
  const imu = pick({ label: 'imu topic', type: 'sensor_msgs/Imu', kind: 5, topic: IMU_TOPIC, key: 'android.imu', onMessage: onImu, onChange: () => chart.clear() });


  // ---- position ----
  let fix = null, fixAt = 0;
  const onFix = (message) => {
    if (!fresh()) return;
    fix = message;
    fixAt = performance.now();
    const c = message.position_covariance_type > 0 ? message.position_covariance : null;
    cells.gps.push(message.header.stamp, c ? [Math.sqrt((c[0] + c[4]) / 2), Math.sqrt(c[8])] : []);
  };
  pick({ label: 'gps topic', type: 'sensor_msgs/NavSatFix', kind: 22, topic: GPS_TOPIC, key: 'android.gps', onMessage: onFix, onChange: () => { fix = null; chart.clear(); } });
  const place = () => {
    if (get('gps_rate') === 'off') return 'off';
    if (!fix || performance.now() - fixAt > 5000) return '-';
    if (fix.status.status < 0) return 'no fix';
    const height = Number.isFinite(fix.altitude) ? ` · ${fix.altitude.toFixed(1)} m` : '';
    return `${fix.latitude.toFixed(6)}, ${fix.longitude.toFixed(6)}${height}`;
  };
  const show = () => {
    const reason = trouble();
    chart.notice(reason);
    if (reason) phone.set(null);
    if (!fresh()) {
      setLevel(status, `no data (${NAME})`);
      for (const node of [...rates, orientation, turning, acceleration, bad, age, clock, position]) setLevel(node, '-');
      now.textContent = '';
      return;
    }
    setLevel(status, latest.message || '-', LEVELS[Math.min(latest.level, 2)]);
    STREAMS.forEach(([key, , label], i) => {
      const off = get(key) === 'off';
      setLevel(rates[i], off ? 'off' : `${get(key)} Hz`);
      toggles[i].textContent = `${label} ${off ? 'on' : 'off'}`;
    });
    setLevel(orientation, get('orientation'));
    setLevel(turning, `${get('angular_speed')} °/s`);
    setLevel(acceleration, `${get('acceleration')} m/s²`);
    setLevel(bad, get('bad_messages'));
    setLevel(age, `${get('sample_age')} s · connected ${get('connected')}`);
    setLevel(clock, get('clock_offset') === '-' ? '-' : `${Number(get('clock_offset')).toFixed(3)} s`);
    setLevel(position, place());
    now.textContent = latest.message || '';
  };
  host.onTopic('diagnostics', (message) => {
    for (const item of (message.status || [])) {
      if (item.name !== NAME) continue;
      latest = item;
      at = performance.now();
      cells.rate.push(message.header.stamp, STREAMS.map(([key]) => Number(get(key))));  // "off" → a gap
      show();
    }
  });
  window.addEventListener('robot-focus', () => { latest = null; fix = null; chart.clear(); show(); });  // several robots: show the one in focus
  setInterval(show, 1000);
  show();
}
