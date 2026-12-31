// Raspberry Pi camera (picam_srf, PicamNode).
//   Main tab "Picam": the live picture (jpeg; the raw topic when only that is on) and graphs of images per second, image age, size of
//     an image and exposure.
//   Right panel "Picam": status, message, camera, rates, dropped images, exposure, the topic to read, then jpeg_quality and one on/off button per topic
//     (the node's enable_* parameters through params/set; the state comes back in the same status).
// Module URL options: ?status=<diagnostics name> · ?node=<PicamNode> · ?image=<jpeg topic> (the raw one: without /compressed)
import { t } from 'srf-viz/i18n';
import { numberDialog } from 'srf-viz/util';
import definePicam, { STREAMS, type Picam } from './Picam.ts';
import definePicamView, { type PicamView } from './PicamView.ts';

const params = new URL(import.meta.url).searchParams;
const NAME = params.get('status') || 'Picam';
const NODE = params.get('node') || 'picam';
const IMAGE_TOPIC = params.get('image') || 'camera/image_raw/compressed';
const KIND_IMAGE = 17;
const NO_DATA = 3000;  // ms

type Diagnostics = SrfViz.Messages[10];
type Image = SrfViz.Messages[17];
type Results = { results?: { successful: boolean; reason?: string }[] };
type PicamHost = {
  onTopic(name: 'diagnostics', callback: (message: Diagnostics) => void): () => void;
  onTopic(name: string, callback: (image: Image) => void): () => void;
  rpc(method: 'params/set', params: { node: string; parameters: Record<string, unknown> }): Promise<Results>;
  getParameters(node: string, names: string[]): Promise<{ values?: Record<string, number> }>;
} & Parameters<HTMLElementTagNameMap['srf-viz-topic-picker']['start']>[0];

function picam(host: PicamHost) {
  // ---- the camera's last status: the panel, the tab and its notice all read it here ----
  let latest: Diagnostics['status'][number] | null = null;
  let at = 0;
  const fresh = () => !!latest && performance.now() - at <= NO_DATA;
  const get = (key: string) => (latest?.values || []).find((entry) => entry.key === key)?.value ?? '-';
  const set = async (parameter: string, value: unknown, label: SrfViz.Said, said: SrfViz.Said) => {
    const r = await host.rpc('params/set', { node: NODE, parameters: { [parameter]: value } })
      .catch((error): Results => ({ results: [{ successful: false, reason: error.message }] }));
    const result: Partial<NonNullable<Results['results']>[number]> = (r.results || [])[0] || {};
    host.toast?.(t((tr) => `${tr(label)}: ${result.successful ? tr(said) : result.reason || tr('picam-srf.picam.failed_2')}`));
    return !!result.successful;
  };

  // ---- right panel: status, then the settings ----
  const body = host.addPanel('Picam');
  const ask = numberDialog(body);
  const panel = document.createElement(definePicam(window)) as Picam;
  panel.about = NAME;
  panel.node = NODE;
  panel.toggle = (stream) => {
    const [key, param, label] = STREAMS[stream], next = get(key) === 'off';
    return set(param, next, label, next ? t('picam-srf.picam.on') : t('picam-srf.picam.off'));
  };
  panel.quality = async () => {
    const now = await host.getParameters(NODE, ['jpeg_quality']).catch(() => null);
    const value = await ask('jpeg_quality (1 – 100)', now?.values?.jpeg_quality ?? '-');
    if (value !== null) await set('jpeg_quality', Math.round(value), t('picam-srf.picam.jpeg_quality'), String(Math.round(value)));
  };

  // ---- main tab: the picture and the graphs ----
  const view = host.addView({ id: 'picam', title: 'Picam' });
  const tab = document.createElement(definePicamView(window)) as PicamView;
  const chart = document.createElement('srf-viz-time-chart');
  tab.chart = chart;
  view.panel.append(tab);
  const cells = {
    fps: chart.cell({ title: t('picam-srf.picam.images_per_second'), unit: 'fps', lines: [{ name: t('picam-srf.common.camera'), color: '#cdd6e4' }, { name: t('picam-srf.common.sent'), color: '#f0b35a' }, { name: t('picam-srf.picam.received_here'), color: '#2fa8b5' }], gap: 3, minRange: 10, floor: 0, digits: 1 }),
    age: chart.cell({ title: t('picam-srf.picam.image_age_on_the_robot'), unit: 'ms', lines: [{ name: '', color: '#cdd6e4' }], gap: 3, minRange: 50, floor: 0, digits: 0 }),
    size: chart.cell({ title: t('picam-srf.picam.size_of_one_image'), unit: 'KB', lines: [{ name: '', color: '#cdd6e4' }], gap: 1, minRange: 10, floor: 0, digits: 1 }),
    exposure: chart.cell({ title: t('picam-srf.common.exposure'), unit: 'ms', lines: [{ name: '', color: '#cdd6e4' }], gap: 3, minRange: 5, floor: 0, digits: 1, optional: true }),
  };

  // Pictures are heavy on Wi-Fi: received only while this tab is to be seen, the jpeg first
  type Kind = 'compressed' | 'raw';
  let topics = {} as Record<Kind, string>;
  let receiving: Kind | null = null;
  let imageAt = 0, images = 0, countedAt: number | null = null, size = '', drawing = false;
  const receive = () => {
    const on = (key: string) => !['off', '-'].includes(get(key));
    const wanted = !view.panel.classList.contains('active') || !fresh() ? null : on('compressed_rate') ? 'compressed' : on('raw_rate') ? 'raw' : null;
    if (wanted) {  // the RealSense Camera tab (realsense_srf) unsubscribes what it does not show itself: say again what this tab needs
      if (wanted !== receiving || performance.now() - imageAt > 2000) {
        const app = host.apps().find((app) => app.origin === host.reference())?.name;
        host.rpc('topic/subscribe', { name: topics[wanted], ...(app && { app }) }).catch(() => {});
      }
    }
    if (receiving && receiving !== wanted && !host.view('camera')?.panel.classList.contains('active')) {  // … and shows the same topic
      host.rpc('topic/unsubscribe', { name: topics[receiving] }).catch(() => {});
    }
    receiving = wanted;
  };
  new MutationObserver(receive).observe(view.panel, { attributes: true, attributeFilter: ['class'] });
  async function draw(image: Image) {
    if (image.encoding === 'jpeg') {
      const bitmap = await createImageBitmap(new Blob([image.data], { type: 'image/jpeg' }));
      tab.draw(bitmap);
      bitmap.close();
    } else if (image.encoding === 'rgb8') {
      const { width, height, data, step } = image, pixels = new ImageData(width, height);
      for (let y = 0, to = 0; y < height; ++y) for (let x = 0, from = y * step; x < width; ++x, to += 4) {
        pixels.data[to] = data[from++]; pixels.data[to + 1] = data[from++]; pixels.data[to + 2] = data[from++]; pixels.data[to + 3] = 255;
      }
      tab.draw(pixels);
    }
  }
  const onImage = (image: Image) => {
    ++images;
    imageAt = performance.now();
    size = `${image.width}×${image.height}`;
    cells.size.push(image.header.stamp, [image.data.length / 1024]);
    if (drawing) return;  // the next one is newer anyway
    drawing = true;
    draw(image).catch(() => {}).finally(() => { drawing = false; });
  };
  let stops: (() => void)[] = [];
  const listen = (compressed: string) => {
    if (receiving) host.rpc('topic/unsubscribe', { name: topics[receiving] }).catch(() => {});
    receiving = null;
    for (const stop of stops) stop();
    topics = { compressed, raw: compressed.replace(/\/compressed$/, '') };
    stops = Object.entries(topics).map(([kind, name]) => {
      host.registerTopic({ name, kind: KIND_IMAGE, qos: 'sensor', subscribe: false }).catch(() => {});
      return host.onTopic(name, (image) => { if (kind === receiving) onImage(image); });
    });
  };
  const picker = document.createElement('srf-viz-topic-picker');
  picker.start(host, { label: t('picam-srf.picam.image_topic'), type: 'sensor_msgs/Image', kind: KIND_IMAGE, topic: IMAGE_TOPIC, key: 'picam.image', qos: 'sensor',
    onChange: (topic) => { chart.clear(); listen(topic); } });
  panel.picker = picker;
  body.append(panel);
  listen(picker.topic);

  // Why there is no picture, and what to do about it ('' = all is well)
  const trouble = () => {
    if (!fresh()) return t('picam-srf.common.sends_no_values_check_that', NAME, NODE);
    if (get('connected') !== 'true') return t('picam-srf.common.is_not_connected', NAME, latest!.message);
    if (STREAMS.every(([key]) => get(key) === 'off')) return t('picam-srf.common.the_picture_is_off_turn');
    if (performance.now() - imageAt <= NO_DATA) return '';
    if (picker.available === false && receiving === 'compressed') return t('picam-srf.picam.nobody_publishes_now_choose_another', picker.topic, 'Picam');
    return latest!.level > 0 ? latest!.message : t('picam-srf.picam.waiting_for_a_picture');
  };
  const show = () => {
    receive();
    const reason = trouble(), live = fresh();
    panel.show(live ? latest : null);
    tab.show(reason, live ? [latest!.message, reason ? '' : size, receiving === 'raw' ? 'raw' : ''].filter(Boolean).join(' · ') : '');
  };
  host.onTopic('diagnostics', (message) => {
    for (const item of (message.status || [])) {
      if (item.name !== NAME) continue;
      latest = item;
      at = performance.now();
      const { stamp } = message.header, sent = STREAMS.map(([key]) => Number(get(key))).find(Number.isFinite);
      const got = receiving && countedAt !== null && stamp > countedAt ? images / (stamp - countedAt) : NaN;
      images = 0;
      countedAt = receiving ? stamp : null;
      cells.fps.push(stamp, [Number(get('camera_fps')), sent!, got]);
      cells.age.push(stamp, [Number(get('image_age')) * 1000]);
      cells.exposure.push(stamp, [Number(get('exposure_ms'))]);
      show();
    }
  });
  window.addEventListener('app-reference', () => { latest = null; countedAt = null; imageAt = 0; chart.clear(); show(); });  // several robots: show the one in focus
  setInterval(show, 1000);
  show();
}

export const plugins = { picam };
