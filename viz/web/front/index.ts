// Android (android_srf, SensorServerNode).
//   Main tab "Android": graphs of the IMU (acceleration, turning speed, orientation), of the GPS error (once there is a fix) and of how often each arrives, and the phone's
//     attitude.
//   Right panel "Android": status, message, rates, sample age, clock offset, position, the topics to read, then one on/off button per kind of data (the
//     node's enable_* parameters through params/set; the state comes back in the same status).
// Module URL options: ?status=<diagnostics name> · ?node=<SensorServerNode> · ?imu=<imu topic> · ?gps=<gps topic>
import { t } from 'srf-viz/i18n';
import defineAndroid, { STREAMS, type Android } from './Android.ts';
import defineAndroidView, { type AndroidView } from './AndroidView.ts';

const params = new URL(import.meta.url).searchParams;
const NAME = params.get('status') || 'Android';
const NODE = params.get('node') || 'sensor_server';
const IMU_TOPIC = params.get('imu') || 'imu/data';
const GPS_TOPIC = params.get('gps') || 'gps/fix';
const NO_DATA = 3000;  // ms

const DEGREES = 180 / Math.PI;
function rollPitchYaw({ x, y, z, w }: SrfViz.Messages[5]['orientation']) {
  return [Math.atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)), Math.asin(Math.max(-1, Math.min(1, 2 * (w * y - z * x)))),
    Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))].map((angle) => angle * DEGREES);
}

type Diagnostics = SrfViz.Messages[10];
type Imu = SrfViz.Messages[5];
type Fix = SrfViz.Messages[22];
type Results = { results?: { successful: boolean; reason?: string }[] };
type AndroidHost = {
  onTopic(name: 'diagnostics', callback: (message: Diagnostics) => void): () => void;
  rpc(method: 'params/set', params: { node: string; parameters: Record<string, unknown> }): Promise<Results>;
} & Parameters<HTMLElementTagNameMap['srf-viz-topic-picker']['start']>[0];

function android(host: AndroidHost) {
  // ---- the device's last status: the panel, the tab and its notice all read it here ----
  let latest: Diagnostics['status'][number] | null = null;
  let at = 0;
  const fresh = () => !!latest && performance.now() - at <= NO_DATA;
  const get = (key: string) => (latest?.values || []).find((entry) => entry.key === key)?.value ?? '-';

  // ---- right panel: status, then the switches ----
  const body = host.addPanel('Android');
  const panel = document.createElement(defineAndroid(window)) as Android;
  panel.about = NAME;
  panel.node = NODE;
  panel.toggle = async (stream) => {
    const [key, param, label] = STREAMS[stream], next = get(key) === 'off';
    const r = await host.rpc('params/set', { node: NODE, parameters: { [param]: next } })
      .catch((error): Results => ({ results: [{ successful: false, reason: error.message }] }));
    const result: Partial<NonNullable<Results['results']>[number]> = (r.results || [])[0] || {};
    host.toast?.(result.successful ? t((tr) => `${label}: ${next ? tr('android-srf.android.on') : tr('android-srf.common.off')}`) : t((tr) => `${label}: ${result.reason || tr('android-srf.android.failed_2')}`));
  };

  // ---- main tab: the graphs, the attitude ----
  const view = host.addView({ id: 'android', title: 'Android' });
  const tab = document.createElement(defineAndroidView(window)) as AndroidView;
  const chart = document.createElement('srf-viz-time-chart'), phone = document.createElement('srf-viz-attitude');
  phone.box = [0.5, 1, 0.07];
  tab.chart = chart;
  tab.attitude = phone;
  view.panel.append(tab);
  const cells = {
    acceleration: chart.cell({ title: t('android-srf.common.acceleration'), unit: 'm/s²', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 2 }),
    turning: chart.cell({ title: t('android-srf.common.turning'), unit: '°/s', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 10, digits: 1 }),
    orientation: chart.cell({ title: t('android-srf.android.orientation'), unit: '°', lines: [{ name: 'roll' }, { name: 'pitch' }, { name: 'yaw' }], minRange: 10, wrap: 360, digits: 1 }),
    rate: chart.cell({ title: t('android-srf.android.messages_per_second'), unit: 'Hz', lines: STREAMS.map(([, , , line]) => line), gap: 3, minRange: 10, floor: 0, digits: 1 }),
    gps: chart.cell({ title: t('android-srf.android.gps_error'), unit: 'm', lines: [{ name: t('android-srf.android.sideways'), color: '#cdd6e4' }, { name: t('android-srf.android.upward'), color: '#f0b35a' }], gap: 5, minRange: 5, floor: 0, digits: 1, optional: true }),
  };

  // Why there is nothing to see, and what to do about it ('' = all is well)
  const trouble = () => {
    if (!fresh()) return t('android-srf.common.sends_no_values_check_that', NAME, NODE);
    if (get('connected') !== 'true') return t('android-srf.common.is_not_connected', NAME, latest!.message);
    if (get('imu_rate') === 'off') return t('android-srf.common.the_imu_is_off_turn');
    if (imu.available === false) return t('android-srf.android.nobody_publishes_now_choose_another_2', imu.topic, 'Android');
    return Number(get('imu_rate')) > 0 ? '' : latest!.message;
  };
  const pick = (options: Parameters<HTMLElementTagNameMap['srf-viz-topic-picker']['start']>[1]) => {  // settings: which topics this tab reads, above the switches
    const picker = document.createElement('srf-viz-topic-picker');
    picker.start(host, { qos: 'sensor', ...options });
    panel.pickers.push(picker);
    return picker;
  };
  const onImu = (message: Imu) => {
    if (!fresh()) return;  // another device of this robot may use the same topic
    const { stamp } = message.header, { orientation: q, angular, linear } = message;
    const known = q.x !== 0 || q.y !== 0 || q.z !== 0;  // exactly "no turn" = the phone gives no orientation
    cells.acceleration.push(stamp, [linear.x, linear.y, linear.z]);
    cells.turning.push(stamp, [angular.x, angular.y, angular.z].map((v) => v * DEGREES));
    cells.orientation.push(stamp, known ? rollPitchYaw(q) : []);
    phone.set(known ? q : null);
  };
  const imu = pick({ label: t('android-srf.android.imu_topic'), type: 'sensor_msgs/Imu', kind: 5, topic: IMU_TOPIC, key: 'android.imu', onMessage: onImu, onChange: () => chart.clear() });

  // ---- position ----
  let fix: Fix | null = null, fixAt = 0;
  const onFix = (message: Fix) => {
    if (!fresh()) return;
    fix = message;
    fixAt = performance.now();
    const c = message.position_covariance_type > 0 ? message.position_covariance : null;
    cells.gps.push(message.header.stamp, c ? [Math.sqrt((c[0] + c[4]) / 2), Math.sqrt(c[8])] : []);
  };
  pick({ label: t('android-srf.android.gps_topic'), type: 'sensor_msgs/NavSatFix', kind: 22, topic: GPS_TOPIC, key: 'android.gps', onMessage: onFix, onChange: () => { fix = null; chart.clear(); } });
  body.append(panel);
  const place = () => {
    if (get('gps_rate') === 'off') return t('android-srf.common.off');
    if (!fix || performance.now() - fixAt > 5000) return '-';
    if (fix.status.status < 0) return t('android-srf.android.no_fix');
    const height = Number.isFinite(fix.altitude) ? ` · ${fix.altitude.toFixed(1)} m` : '';
    return `${fix.latitude.toFixed(6)}, ${fix.longitude.toFixed(6)}${height}`;
  };
  const show = () => {
    const reason = trouble();
    chart.notice(reason);
    if (reason) phone.set(null);
    const live = fresh();
    panel.show(live ? latest : null, place());
    tab.show(live ? latest!.message || '' : '');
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
  window.addEventListener('app-reference', () => { latest = null; fix = null; chart.clear(); show(); });  // several robots: show the one in focus
  setInterval(show, 1000);
  show();
}

export const plugins = { android };
