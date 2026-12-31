import { DeviceStatus } from 'srf-viz/device_status';
import { t } from 'srf-viz/i18n';
import defineAndroid, { STREAMS, type Android } from './Android.ts';
import { AndroidGraphs } from './AndroidGraphs.ts';
import type { AndroidHost, Fix, Imu } from './AndroidHost.ts';
import { AndroidPosition } from './AndroidPosition.ts';
import defineAndroidView, { type AndroidView } from './AndroidView.ts';

type Picker = HTMLElementTagNameMap['srf-viz-topic-picker'];

/**
 * Android (android_srf, SensorServerNode).
 *   Main tab "Android": graphs of the IMU (acceleration, turning speed, orientation), of the GPS error (once there is a fix) and of how often each arrives, and the phone's attitude.
 *   Right panel "Android": status, message, rates, sample age, clock offset, position, the topics to read, then one on/off button per kind of data
 *     (the node's enable_* parameters through params/set; the state comes back in the same status).
 */
export class AndroidPlugin implements SrfViz.PluginDefinition {
  private readonly panel: Android;
  private readonly view: AndroidView;
  private readonly graphs: AndroidGraphs;
  private readonly attitude: HTMLElementTagNameMap['srf-viz-attitude'];
  private readonly position = new AndroidPosition();
  private readonly imu: Picker;
  private readonly status: DeviceStatus;
  private open = 0;  // how many of the main tab and the panel are seen
  private timer = 0;
  readonly main: SrfViz.PluginMain;
  readonly menu: SrfViz.PluginMenu;

  /** names: of the status, of the node, and the topics */
  constructor(private readonly host: AndroidHost, private readonly names: Record<'status' | 'node' | 'imu' | 'gps', string>) {
    const { window } = host, { document } = window;
    this.graphs = new AndroidGraphs(document);
    const { chart } = this.graphs;
    this.attitude = Object.assign(document.createElement('srf-viz-attitude'), { box: [0.5, 1, 0.07] });
    this.view = Object.assign(document.createElement(defineAndroidView(window)) as AndroidView, { chart, attitude: this.attitude });
    this.imu = this.pick({ label: t('android-srf.android.imu_topic'), type: 'sensor_msgs/Imu', kind: 5, topic: names.imu, key: 'android.imu', onMessage: (message: Imu) => this.onImu(message), onChange: () => chart.clear() });
    const gps = this.pick({ label: t('android-srf.android.gps_topic'), type: 'sensor_msgs/NavSatFix', kind: 22, topic: names.gps, key: 'android.gps', onMessage: (fix: Fix) => this.onFix(fix), onChange: () => { this.position.forget(); chart.clear(); } });
    this.panel = Object.assign(document.createElement(defineAndroid(window)) as Android, { about: names.status, node: names.node, pickers: [this.imu, gps], toggle: (stream: number) => this.toggle(stream) });
    const connected = () => this.watch(1), disconnected = () => this.watch(-1);
    this.main = { title: 'Android', factory: this.view, connected, disconnected };
    this.menu = { title: 'Android', factory: this.panel, connected, disconnected };
    this.status = new DeviceStatus(host, names.status, (_, stamp) => this.heard(stamp));
    host.references.subscribe(() => { this.position.forget(); chart.clear(); this.show(); });  // several robots: show the one in focus
    this.show();
  }

  /** settings: which topics this tab reads, above the switches */
  private pick(options: Parameters<Picker['start']>[1]) {
    const picker = this.host.window.document.createElement('srf-viz-topic-picker');
    picker.start(this.host, { qos: 'sensor', ...options });
    return picker;
  }

  private async toggle(stream: number) {
    const [key, parameter, label] = STREAMS[stream], next = this.status.value(key) === 'off';
    const { results } = await this.host.callService('params/set', { node: this.names.node, parameters: { [parameter]: next } })
      .catch((error: Error) => ({ results: [{ successful: false, reason: error.message }] }));
    const result: Partial<SrfViz.ParameterResult> = results?.[0] ?? {};
    this.host.toast(t((tr) => `${label}: ${result.successful ? next ? tr('android-srf.android.on') : tr('android-srf.common.off') : result.reason || tr('android-srf.android.failed_2')}`));
  }

  /** what got old is told once a second, as long as the main tab or the panel is seen */
  private watch(change: 1 | -1) {
    const { window } = this.host;
    this.open += change;
    window.clearInterval(this.timer);
    if (this.open) this.timer = window.setInterval(() => this.show(), 1000);
    this.show();
  }

  private heard(stamp: number) {
    if (!this.status) return;  // one that was there already, told while this is being made
    this.graphs.rates(stamp, STREAMS.map(([key]) => Number(this.status.value(key))));  // "off" → a gap
    this.show();
  }

  private onImu(message: Imu) {
    if (!this.status?.now) return;  // another device of this robot may use the same topic
    const { orientation: q } = message, turn = q.x !== 0 || q.y !== 0 || q.z !== 0 ? q : null;  // exactly "no turn" = the phone gives no orientation
    this.graphs.imu(message, turn);
    this.attitude.set(turn);
  }

  private onFix(fix: Fix) {
    if (!this.status?.now) return;
    this.position.take(fix);
    this.graphs.fix(fix);
  }

  private show() {
    const { now } = this.status, trouble = this.trouble();
    this.graphs.chart.notice(trouble);
    if (trouble) this.attitude.set(null);
    this.panel.show(now, this.status.value('gps_rate') === 'off' ? t('android-srf.common.off') : this.position.text());
    this.view.show(now?.message || '');
  }

  /** Why there is nothing to see, and what to do about it ('' = all is well) */
  private trouble() {
    const { status, names, imu } = this, { now } = status;
    if (!now) return t('android-srf.common.sends_no_values_check_that', names.status, names.node);
    if (status.value('connected') !== 'true') return t('android-srf.common.is_not_connected', names.status, now.message);
    if (status.value('imu_rate') === 'off') return t('android-srf.common.the_imu_is_off_turn');
    if (imu.available === false) return t('android-srf.android.nobody_publishes_now_choose_another_2', imu.topic, 'Android');
    return Number(status.value('imu_rate')) > 0 ? '' : now.message;
  }
}
