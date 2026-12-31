import { t } from 'srf-viz/i18n';
import type { Image } from './PicamHost.ts';

const GRAY = '#cdd6e4';

/** Images per second, their age and size, and the exposure of the last minute. They go on while the tab is not seen */
export class PicamGraphs {
  readonly chart: HTMLElementTagNameMap['srf-viz-time-chart'];
  private readonly cells;

  constructor(document: Document) {
    const chart = this.chart = document.createElement('srf-viz-time-chart');
    this.cells = {
      fps: chart.cell({ title: t('picam-srf.picam.images_per_second'), unit: 'fps', lines: [{ name: t('picam-srf.common.camera'), color: GRAY }, { name: t('picam-srf.common.sent'), color: '#f0b35a' }, { name: t('picam-srf.picam.received_here'), color: '#2fa8b5' }], gap: 3, minRange: 10, floor: 0, digits: 1 }),
      age: chart.cell({ title: t('picam-srf.picam.image_age_on_the_robot'), unit: 'ms', lines: [{ name: '', color: GRAY }], gap: 3, minRange: 50, floor: 0, digits: 0 }),
      size: chart.cell({ title: t('picam-srf.picam.size_of_one_image'), unit: 'KB', lines: [{ name: '', color: GRAY }], gap: 1, minRange: 10, floor: 0, digits: 1 }),
      exposure: chart.cell({ title: t('picam-srf.common.exposure'), unit: 'ms', lines: [{ name: '', color: GRAY }], gap: 3, minRange: 5, floor: 0, digits: 1, optional: true }),
    };
  }

  image({ header, data }: Image) { this.cells.size.push(header.stamp, [data.length / 1024]); }

  /** what the camera node says once a second. NaN: a gap */
  status(stamp: number, { camera, sent, received, age, exposure }: Record<'camera' | 'sent' | 'received' | 'age' | 'exposure', number>) {
    this.cells.fps.push(stamp, [camera, sent, received]);
    this.cells.age.push(stamp, [age * 1000]);
    this.cells.exposure.push(stamp, [exposure]);
  }
}
