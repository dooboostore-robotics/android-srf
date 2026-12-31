// <android-srf-view>: the main tab, the graphs and beside them how the phone is held. AndroidPlugin.ts hands over the chart and the attitude
import { elementDefine, onConnectedAfter, onConnectedBody, query } from '@dooboostore/simple-web-component';

export interface AndroidView extends HTMLElement {
  /** set before the element is on the page */
  chart: HTMLElementTagNameMap['srf-viz-time-chart'];
  attitude: HTMLElementTagNameMap['srf-viz-attitude'];
  /** the line at the top */
  show(now: string): void;
}

export default (w: Window) => {
  const tagName = 'android-srf-view';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class AndroidViewImpl extends w.HTMLElement implements AndroidView {
    chart!: AndroidView['chart'];
    attitude!: AndroidView['attitude'];
    private now = '';
    @query('.now') private line!: HTMLElement | null;

    @onConnectedBody
    render() {
      return `
        <style>
          android-srf-view { position:absolute; inset:0; display:flex; flex-direction:column; background:#0b0f15; }
          .android-bar { flex:none; display:flex; align-items:center; gap:14px; padding:8px 12px; background:#121821; border-bottom:1px solid #263041; color:#8e9bb0; font-size:12px; }
          .android-bar .title { color:#e8eef8; font-weight:600; white-space:nowrap; }
          .android-bar .now { flex:1; min-width:0; overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
          .android-body { flex:1; min-height:0; display:flex; }
          .android-side { flex:none; width:260px; display:flex; flex-direction:column; gap:8px; padding:8px; border-left:1px solid #263041; }
          .android-side > div { flex:1; min-height:0; max-height:260px; }
          @media (max-width: 900px) { .android-side { width:150px; } }
        </style>
        <div class="android-bar"><span class="title">Android</span><span class="now"></span></div>
        <div class="android-body"><div class="android-side"><div></div></div></div>
      `;
    }

    @onConnectedAfter
    fill() {
      this.querySelector('.android-body')!.prepend(this.chart);
      this.querySelector('.android-bar')!.append(this.chart.controls);
      this.querySelector('.android-side > div')!.append(this.attitude);
      this.line!.textContent = this.now;
    }

    show(now: string) {
      this.now = now;
      if (this.line) this.line.textContent = now;
    }
  }

  return tagName;
};
