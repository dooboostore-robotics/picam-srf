import { t } from 'srf-viz/i18n';
import type { PicamHost } from './PicamHost.ts';

/** The parameters of the camera node (params/set). What became of it is told in a toast, the state comes back with the status */
export class PicamSettings {
  constructor(private readonly host: PicamHost, private readonly node: string) {}

  async set(parameter: string, value: unknown, label: SrfViz.Said, said: SrfViz.Said) {
    const { results } = await this.host.callService('params/set', { node: this.node, parameters: { [parameter]: value } })
      .catch((error: Error) => ({ results: [{ successful: false, reason: error.message }] }));
    const result: Partial<SrfViz.ParameterResult> = results?.[0] ?? {};
    this.host.toast(t((tr) => `${tr(label)}: ${result.successful ? tr(said) : result.reason || tr('picam-srf.picam.failed_2')}`));
  }

  /** ask: a dialog for a number, null = given up */
  async quality(ask: (caption: string, value: number | string) => Promise<number | null>) {
    const now = await this.host.getParameters(this.node, ['jpeg_quality']).catch(() => null);
    const value = await ask('jpeg_quality (1 – 100)', now?.values?.jpeg_quality ?? '-');
    if (value !== null) await this.set('jpeg_quality', Math.round(value), t('picam-srf.picam.jpeg_quality'), String(Math.round(value)));
  }
}
