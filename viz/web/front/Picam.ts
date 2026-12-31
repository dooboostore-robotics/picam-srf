// <picam-srf-panel>: what the camera node says about itself, as PicamPlugin.ts hands it over, the topic to read and the settings. It only says which button was pressed
import { elementDefine, eventClickDelegateLight, onConnectedAfter, onConnectedBody } from '@dooboostore/simple-web-component';
import { say, t } from 'srf-viz/i18n';
import { setLevel } from 'srf-viz/util';

export type Status = SrfViz.Messages[10]['status'][number];

export const STREAMS = [  // [diagnostics key ("off" when switched off), parameter, label]
  ['compressed_rate', 'enable_compressed', 'jpeg'],
  ['raw_rate', 'enable_raw', 'raw'],
] as const;

export interface Picam extends HTMLElement {
  /** the names of the status and of the node, for the texts. These and the picker are set before the element is on the page */
  about: string;
  node: string;
  picker: HTMLElement;
  /** the button of a stream (STREAMS) was pressed: it cannot be pressed again until this is done */
  toggle(stream: number): Promise<unknown>;
  quality(): void;
  /** null: nothing came for a while */
  show(status: Status | null): void;
}

const LEVELS = ['ok', 'warn', 'bad'];

export default (w: Window) => {
  const tagName = 'picam-srf-panel';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class PicamImpl extends w.HTMLElement implements Picam {
    about = '';
    node = '';
    picker!: HTMLElement;
    toggle!: Picam['toggle'];
    quality!: Picam['quality'];
    private status: Status | null = null;

    @onConnectedBody
    render() {
      const row = (name: string, label: SrfViz.Said) => `<div class="field"><label>${label}</label><div class="value" data-value="${name}"></div></div>`;
      return `
        <style>
          picam-srf-panel { display: contents; }
          picam-srf-panel :is([data-value=camera], [data-value$=_rate]) { font-weight: 600; }
        </style>
        ${row('status', t('picam-srf.picam.status'))}
        ${row('camera', t('picam-srf.common.camera'))}
        ${STREAMS.map(([key, , label]) => row(key, label)).join('')}
        ${row('dropped', t('picam-srf.common.dropped'))}
        ${row('exposure', t('picam-srf.common.exposure'))}
        ${row('age', t('picam-srf.common.image_age'))}
        <div class="btn-row">
          ${STREAMS.map(([, , label], i) => `<button type="button" data-stream="${i}">${label}</button>`).join('')}
          <button type="button" data-quality>${t('picam-srf.picam.jpeg_quality')}</button>
        </div>
      `;
    }

    @onConnectedAfter
    fill() {
      this.querySelector('.btn-row')!.before(this.picker);
      STREAMS.forEach(([, parameter], i) => say(this.button(i), t('picam-srf.picam.parameter_2', this.node, parameter), 'title'));
      say(this.querySelector<HTMLElement>('[data-quality]')!, t('picam-srf.picam.parameter_2', this.node, 'jpeg_quality'), 'title');
      this.draw();
    }

    show(status: Status | null) {
      this.status = status;
      if (this.firstElementChild) this.draw();
    }

    private button(stream: number | string) { return this.querySelector<HTMLButtonElement>(`[data-stream="${stream}"]`)!; }

    private draw() {
      const write = (name: string, text: SrfViz.Said, level = '') => setLevel(this.querySelector<HTMLElement>(`[data-value=${name}]`)!, text, level);
      const { status } = this;
      if (!status) {
        write('status', t('picam-srf.picam.no_data_2', this.about));
        for (const name of ['camera', ...STREAMS.map(([key]) => key), 'dropped', 'exposure', 'age']) write(name, '-');
        return;
      }
      const get = (key: string) => (status.values || []).find((entry) => entry.key === key)?.value ?? '-';
      write('status', status.message || '-', LEVELS[Math.min(status.level, 2)]);
      STREAMS.forEach(([key, , label], i) => {
        const off = get(key) === 'off';
        write(key, off ? t('picam-srf.picam.off') : `${get(key)} Hz`);
        say(this.button(i), off ? t('picam-srf.picam.on_3', label) : t('picam-srf.picam.off_3', label));
      });
      write('camera', `${get('camera')} · ${get('camera_fps')} fps`);
      write('dropped', t('picam-srf.common.late', get('dropped_frames'), get('late_frames')));
      write('exposure', t('picam-srf.common.ms_gain', get('exposure_ms'), get('analogue_gain')));
      write('age', t('picam-srf.common.s_connected', get('image_age'), get('connected')));
    }

    @eventClickDelegateLight('[data-stream]')
    async onStream(event: Event) {
      const button = (event.target as HTMLElement).closest<HTMLButtonElement>('[data-stream]')!;
      button.disabled = true;
      await this.toggle(Number(button.dataset.stream));
      button.disabled = false;
    }

    @eventClickDelegateLight('[data-quality]')
    onQuality() { this.quality(); }
  }

  return tagName;
};
