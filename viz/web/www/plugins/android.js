import { button, buttonRow, row, setLevel } from './util.js';

// Android panel (android_srf): the phone's diagnostics status from SensorServerNode — level, message, IMU rate,
// orientation, turning speed, acceleration, bad messages, sample age — and an on/off button for the IMU (the node's enable_imu
// parameter through params/set; the state comes back in the same status).
// Module URL options: ?status=<diagnostics name> · ?node=<SensorServerNode>
const params = new URL(import.meta.url).searchParams;
const NAME = params.get('status') || 'Android';
const NODE = params.get('node') || 'sensor_server';
const LEVELS = ['ok', 'warn', 'bad'];

export function init(host) {
  const body = host.addPanel('Android');
  const status = row(body, 'status');
  const imu = row(body, 'imu');
  const orientation = row(body, 'orientation');
  const turning = row(body, 'turning');
  const acceleration = row(body, 'acceleration');
  const bad = row(body, 'bad messages');
  const age = row(body, 'sample age');
  for (const node of [imu, turning, acceleration]) node.style.fontWeight = '600';

  let latest = null;
  let at = 0;
  const toggle = button(buttonRow(body), 'imu', async () => {
    const next = ((latest && latest.values) || []).some((entry) => entry.key === 'imu_rate' && entry.value === 'off');
    toggle.disabled = true;
    const r = await host.rpc('params/set', { node: NODE, parameters: { enable_imu: next } })
      .catch((error) => ({ results: [{ successful: false, reason: error.message }] }));
    toggle.disabled = false;
    const result = (r.results || [])[0] || {};
    host.toast?.(result.successful ? `imu: ${next ? 'on' : 'off'}` : `imu: ${result.reason || 'failed'}`);
  });
  toggle.title = `${NODE} parameter enable_imu`;
  const show = () => {
    if (!latest || performance.now() - at > 3000) {
      setLevel(status, `no data (${NAME})`);
      for (const node of [imu, orientation, turning, acceleration, bad, age]) setLevel(node, '-');
      return;
    }
    const values = new Map((latest.values || []).map((entry) => [entry.key, entry.value]));
    const get = (key) => values.get(key) ?? '-';
    setLevel(status, latest.message || '-', LEVELS[Math.min(latest.level, 2)]);
    const off = get('imu_rate') === 'off';
    setLevel(imu, off ? 'off' : `${get('imu_rate')} Hz`);
    setLevel(orientation, get('orientation'));
    toggle.textContent = `imu ${off ? 'on' : 'off'}`;
    setLevel(turning, `${get('angular_speed')} °/s`);
    setLevel(acceleration, `${get('acceleration')} m/s²`);
    setLevel(bad, get('bad_messages'));
    setLevel(age, `${get('sample_age')} s · connected ${get('connected')}`);
  };
  host.onTopic('diagnostics', (message) => {
    for (const item of (message.status || [])) {
      if (item.name !== NAME) continue;
      latest = item;
      at = performance.now();
    }
    show();
  });
  window.addEventListener('robot-focus', () => { latest = null; show(); });  // several robots: show the one in focus
  setInterval(show, 1000);
  show();
}
