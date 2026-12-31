// <picam-srf-view>: the main tab, the live picture and the graphs beside it. PicamPlugin.ts hands over the chart, the pictures and why there is none
import { elementDefine, onConnectedAfter, onConnectedBody, query } from '@dooboostore/simple-web-component';
import { say } from 'srf-viz/i18n';

export interface PicamView extends HTMLElement {
  /** set before the element is on the page */
  chart: HTMLElementTagNameMap['srf-viz-time-chart'];
  /** why there is no picture ('' = there is one), and the line at the top */
  show(trouble: SrfViz.Said, now: string): void;
  draw(picture: ImageBitmap | ImageData): void;
}

export default (w: Window) => {
  const tagName = 'picam-srf-view';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class PicamViewImpl extends w.HTMLElement implements PicamView {
    chart!: PicamView['chart'];
    private trouble: SrfViz.Said = '';
    private now = '';
    @query('canvas') private canvas!: HTMLCanvasElement | null;

    @onConnectedBody
    render() {
      return `
        <style>
          picam-srf-view { position:absolute; inset:0; display:flex; flex-direction:column; background:#0b0f15; }
          .picam-bar { flex:none; display:flex; align-items:center; gap:14px; padding:8px 12px; background:#121821; border-bottom:1px solid #263041; color:#8e9bb0; font-size:12px; }
          .picam-bar .title { color:#e8eef8; font-weight:600; white-space:nowrap; }
          .picam-bar .now { flex:1; min-width:0; overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
          .picam-body { flex:1; min-height:0; display:flex; }
          .picam-stage { flex:3; min-width:0; position:relative; background:#000; }
          .picam-stage canvas { position:absolute; inset:0; width:100%; height:100%; object-fit:contain; }
          .picam-stage .empty { position:absolute; inset:0; display:flex; align-items:center; justify-content:center; padding:12px 40px; color:#667286; font-size:13px; text-align:center; }
          .picam-stage .empty[hidden] { display:none; }
          .picam-graphs { flex:2; min-width:0; display:flex; border-left:1px solid #263041; }
          @media (max-width: 900px) { .picam-body { flex-direction:column; } .picam-graphs { border-left:none; border-top:1px solid #263041; } }
        </style>
        <div class="picam-bar"><span class="title">Picam</span><span class="now"></span></div>
        <div class="picam-body"><div class="picam-stage"><canvas></canvas><div class="empty"></div></div><div class="picam-graphs"></div></div>
      `;
    }

    @onConnectedAfter
    fill() {
      this.querySelector('.picam-graphs')!.append(this.chart);
      this.querySelector('.picam-bar')!.append(this.chart.controls);
      this.write();
    }

    show(trouble: SrfViz.Said, now: string) {
      this.trouble = trouble;
      this.now = now;
      if (this.canvas) this.write();
    }

    private write() {
      const empty = this.querySelector<HTMLElement>('.empty')!;
      empty.hidden = !this.trouble;
      say(empty, this.trouble);
      this.canvas!.hidden = !!this.trouble;
      this.querySelector('.now')!.textContent = this.now;
    }

    draw(picture: ImageBitmap | ImageData) {
      const { canvas } = this;
      if (!canvas) return;
      const { width, height } = picture, context = canvas.getContext('2d')!;
      if (canvas.width !== width || canvas.height !== height) { canvas.width = width; canvas.height = height; }
      if (picture instanceof ImageData) context.putImageData(picture, 0, 0);
      else context.drawImage(picture, 0, 0);
    }
  }

  return tagName;
};
