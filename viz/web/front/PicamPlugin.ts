import { DeviceStatus } from 'srf-viz/device_status';
import { t } from 'srf-viz/i18n';
import { numberDialog } from 'srf-viz/util';
import definePicam, { STREAMS, type Picam } from './Picam.ts';
import { PicamGraphs } from './PicamGraphs.ts';
import type { PicamHost } from './PicamHost.ts';
import { PicamPictures } from './PicamPictures.ts';
import { PicamSettings } from './PicamSettings.ts';
import definePicamView, { type PicamView } from './PicamView.ts';

const NO_DATA = 3000;  // ms

/**
 * Raspberry Pi camera (picam_srf, PicamNode).
 *   Main tab "Picam": the live picture (jpeg; the raw topic when only that is on) and graphs of images per second, image age, size of an image and exposure.
 *   Right panel "Picam": status, message, camera, rates, dropped images, exposure, the topic to read, then jpeg_quality and one on/off button per topic
 *     (the node's enable_* parameters; the state comes back in the same status).
 */
export class PicamPlugin implements SrfViz.PluginDefinition {
  private readonly panel: Picam;
  private readonly view: PicamView;
  private readonly graphs: PicamGraphs;
  private readonly pictures: PicamPictures;
  private readonly settings: PicamSettings;
  private readonly picker: HTMLElementTagNameMap['srf-viz-topic-picker'];
  private readonly status: DeviceStatus;
  private viewed = false;  // the main tab
  private open = 0;        // how many of the main tab and the panel are seen
  private timer = 0;
  readonly main: SrfViz.PluginMain;
  readonly menu: SrfViz.PluginMenu;

  /** names: of the status, of the node, and the topic of the jpegs */
  constructor(private readonly host: PicamHost, private readonly names: Record<'status' | 'node' | 'image', string>) {
    const { window } = host, { document } = window;
    this.graphs = new PicamGraphs(document);
    this.view = Object.assign(document.createElement(definePicamView(window)) as PicamView, { chart: this.graphs.chart });
    this.pictures = new PicamPictures(host, (image) => this.graphs.image(image), (picture) => this.view.draw(picture));
    this.settings = new PicamSettings(host, names.node);
    this.picker = document.createElement('srf-viz-topic-picker');
    this.picker.start(host, { label: t('picam-srf.picam.image_topic'), type: 'sensor_msgs/Image', kind: 17, topic: names.image, key: 'picam.image', qos: 'sensor',
      onChange: (topic) => { this.graphs.chart.clear(); this.pictures.listen(topic); } });
    this.pictures.listen(this.picker.topic);
    this.panel = this.makePanel();
    this.main = { title: 'Picam', factory: this.view, connected: () => { this.viewed = true; this.watch(1); }, disconnected: () => { this.viewed = false; this.watch(-1); } };
    this.menu = { title: 'Picam', factory: this.panel, connected: () => this.watch(1), disconnected: () => this.watch(-1) };
    this.status = new DeviceStatus(host, names.status, (_, stamp) => this.heard(stamp));
    host.references.subscribe(() => { this.pictures.forget(); this.graphs.chart.clear(); this.show(); });  // several robots: show the one in focus
    this.show();
  }

  private makePanel() {
    const { window } = this.host, panel = window.document.createElement(definePicam(window)) as Picam;
    let ask: ReturnType<typeof numberDialog> | undefined;
    return Object.assign(panel, {
      about: this.names.status, node: this.names.node, picker: this.picker,
      toggle: (stream: number) => {
        const [key, parameter, label] = STREAMS[stream], next = this.status.value(key) === 'off';
        return this.settings.set(parameter, next, label, next ? t('picam-srf.picam.on') : t('picam-srf.picam.off'));
      },
      quality: () => this.settings.quality(ask ??= numberDialog(panel.parentElement!)),
    });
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
    const { status, pictures } = this;
    if (!status) return;  // one that was there already, told while this is being made
    const value = (key: string) => Number(status.value(key));
    this.graphs.status(stamp, { camera: value('camera_fps'), sent: STREAMS.map(([key]) => value(key)).find(Number.isFinite) ?? NaN, received: pictures.rate(stamp), age: value('image_age'), exposure: value('exposure_ms') });
    this.show();
  }

  private show() {
    const { pictures } = this, { now } = this.status, on = (key: string) => !['off', '-'].includes(this.status.value(key));
    pictures.receive(!this.viewed || !now ? null : on('compressed_rate') ? 'compressed' : on('raw_rate') ? 'raw' : null);  // the jpeg first
    const trouble = this.trouble();
    this.panel.show(now);
    this.view.show(trouble, now ? [now.message, trouble ? '' : pictures.size, pictures.receiving === 'raw' ? 'raw' : ''].filter(Boolean).join(' · ') : '');
  }

  /** Why there is no picture, and what to do about it ('' = all is well) */
  private trouble() {
    const { status, pictures, picker, names } = this, { now } = status;
    if (!now) return t('picam-srf.common.sends_no_values_check_that', names.status, names.node);
    if (status.value('connected') !== 'true') return t('picam-srf.common.is_not_connected', names.status, now.message);
    if (STREAMS.every(([key]) => status.value(key) === 'off')) return t('picam-srf.common.the_picture_is_off_turn');
    if (pictures.fresh(NO_DATA)) return '';
    if (picker.available === false && pictures.receiving === 'compressed') return t('picam-srf.picam.nobody_publishes_now_choose_another', picker.topic, 'Picam');
    return now.level > 0 ? now.message : t('picam-srf.picam.waiting_for_a_picture');
  }
}
