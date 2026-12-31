// <android-srf-panel>: what the phone says about itself, as AndroidPlugin.ts hands it over, the topics to read and one button per kind of data. It only says which one was pressed
import { elementDefine, eventClickDelegateLight, onConnectedAfter, onConnectedBody } from '@dooboostore/simple-web-component';
import { say, t } from 'srf-viz/i18n';
import { setLevel } from 'srf-viz/util';

export type Status = SrfViz.Messages[10]['status'][number];

export const STREAMS: [key: string, parameter: string, label: SrfViz.Said, line: { name: SrfViz.Said; color: string }][] = [  // [diagnostics key ("off" when switched off), parameter, label, line of the rate graph]
  ['imu_rate', 'enable_imu', 'imu', { name: 'IMU', color: '#cdd6e4' }],
  ['gps_rate', 'enable_gps', 'gps', { name: 'GPS', color: '#9ccc65' }],
];

export interface Android extends HTMLElement {
  /** the names of the status and of the node, for the texts. These and the pickers are set before the element is on the page */
  about: string;
  node: string;
  pickers: HTMLElement[];
  /** the button of a stream (STREAMS) was pressed: it cannot be pressed again until this is done */
  toggle(stream: number): Promise<unknown>;
  /** null: nothing came for a while. place: where the phone is */
  show(status: Status | null, place: SrfViz.Said): void;
}

const LEVELS = ['ok', 'warn', 'bad'];

export default (w: Window) => {
  const tagName = 'android-srf-panel';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AndroidImpl extends w.HTMLElement implements Android {
    about = '';
    node = '';
    pickers: HTMLElement[] = [];
    toggle!: Android['toggle'];
    private status: Status | null = null;
    private place: SrfViz.Said = '-';

    @onConnectedBody
    render() {
      const row = (name: string, label: SrfViz.Said) => `<div class="field"><label>${label}</label><div class="value" data-value="${name}"></div></div>`;
      return `
        <style>
          android-srf-panel { display: contents; }
          android-srf-panel :is([data-value$=_rate], [data-value=turning], [data-value=acceleration]) { font-weight: 600; }
        </style>
        ${row('status', t('android-srf.android.status'))}
        ${STREAMS.map(([key, , label]) => row(key, label)).join('')}
        ${row('orientation', t('android-srf.android.orientation'))}
        ${row('turning', t('android-srf.common.turning'))}
        ${row('acceleration', t('android-srf.common.acceleration'))}
        ${row('bad', t('android-srf.common.bad_messages'))}
        ${row('age', t('android-srf.common.sample_age'))}
        ${row('clock', t('android-srf.common.clock_offset'))}
        ${row('position', t('android-srf.android.position'))}
        <div class="btn-row">${STREAMS.map(([, , label], i) => `<button type="button" data-stream="${i}">${label}</button>`).join('')}</div>
      `;
    }

    @onConnectedAfter
    fill() {
      this.querySelector('.btn-row')!.before(...this.pickers);
      STREAMS.forEach(([, parameter], i) => say(this.button(i), t('android-srf.android.parameter_2', this.node, parameter), 'title'));
      this.draw();
    }

    show(status: Status | null, place: SrfViz.Said) {
      this.status = status;
      this.place = place;
      if (this.firstElementChild) this.draw();
    }

    private button(stream: number) { return this.querySelector<HTMLButtonElement>(`[data-stream="${stream}"]`)!; }

    private draw() {
      const write = (name: string, text: SrfViz.Said, level = '') => setLevel(this.querySelector<HTMLElement>(`[data-value=${name}]`)!, text, level);
      const { status } = this;
      if (!status) {
        write('status', t('android-srf.android.no_data_2', this.about));
        for (const name of [...STREAMS.map(([key]) => key), 'orientation', 'turning', 'acceleration', 'bad', 'age', 'clock', 'position']) write(name, '-');
        return;
      }
      const get = (key: string) => (status.values || []).find((entry) => entry.key === key)?.value ?? '-';
      write('status', status.message || '-', LEVELS[Math.min(status.level, 2)]);
      STREAMS.forEach(([key, , label], i) => {
        const off = get(key) === 'off';
        write(key, off ? t('android-srf.common.off') : `${get(key)} Hz`);
        say(this.button(i), off ? t('android-srf.android.on_3', label) : t('android-srf.android.off_2', label));
      });
      write('orientation', get('orientation'));
      write('turning', `${get('angular_speed')} °/s`);
      write('acceleration', `${get('acceleration')} m/s²`);
      write('bad', get('bad_messages'));
      write('age', t('android-srf.common.s_connected', get('sample_age'), get('connected')));
      write('clock', get('clock_offset') === '-' ? '-' : `${Number(get('clock_offset')).toFixed(3)} s`);
      write('position', this.place);
    }

    @eventClickDelegateLight('[data-stream]')
    async onStream(event: Event) {
      const button = (event.target as HTMLElement).closest<HTMLButtonElement>('[data-stream]')!;
      button.disabled = true;
      await this.toggle(Number(button.dataset.stream));
      button.disabled = false;
    }
  }

  return tagName;
};
