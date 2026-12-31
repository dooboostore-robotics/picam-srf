import type { Image, PicamHost } from './PicamHost.ts';

const KIND_IMAGE = 17;

export type PictureKind = 'compressed' | 'raw';

/** The pictures of the camera, jpeg or raw. They are heavy on Wi-Fi: received only while they are wanted */
export class PicamPictures {
  receiving: PictureKind | null = null;
  /** of the last picture */
  size = '';
  private topics: Record<PictureKind, string> = { compressed: '', raw: '' };
  private stops: (() => void)[] = [];
  private at = 0;
  private drawing = false;
  private count = 0;
  private countedAt: number | null = null;

  constructor(private readonly host: PicamHost, private readonly heard: (image: Image) => void, private readonly draw: (picture: ImageBitmap | ImageData) => void) {}

  /** from another topic from now on. The raw one: without /compressed */
  listen(compressed: string) {
    const { host } = this;
    if (this.receiving) this.switch('topic/unsubscribe', this.receiving);
    this.receiving = null;
    for (const stop of this.stops) stop();
    this.topics = { compressed, raw: compressed.replace(/\/compressed$/, '') };
    this.stops = (['compressed', 'raw'] as const).map((kind) => {
      const name = this.topics[kind];
      host.registerTopic({ name, kind: KIND_IMAGE, qos: 'sensor', subscribe: false }).catch(() => {});
      return host.subscribe(name, (image) => { if (kind === this.receiving) this.take(image); });
    });
  }

  /** null: none. Called again and again while they are wanted */
  receive(wanted: PictureKind | null) {
    const { host, receiving } = this;
    if (wanted && (wanted !== receiving || !this.fresh(2000))) {  // the RealSense Camera tab (realsense_srf) unsubscribes what it does not show itself: say again what this tab needs
      this.switch('topic/subscribe', wanted, host.apps().find((app) => app.origin === host.reference())?.name);
    }
    if (receiving && receiving !== wanted && !host.view('camera')?.panel.classList.contains('active')) this.switch('topic/unsubscribe', receiving);  // … and shows the same topic
    this.receiving = wanted;
  }

  /** did one come within this time (ms)? */
  fresh(within: number) { return performance.now() - this.at <= within; }

  /** how many came each second since it was asked the last time, NaN: not received all the time. stamp: s */
  rate(stamp: number) {
    const rate = this.receiving && this.countedAt !== null && stamp > this.countedAt ? this.count / (stamp - this.countedAt) : NaN;
    this.count = 0;
    this.countedAt = this.receiving ? stamp : null;
    return rate;
  }

  /** another App is the reference now */
  forget() {
    this.countedAt = null;
    this.at = 0;
  }

  private switch(method: 'topic/subscribe' | 'topic/unsubscribe', kind: PictureKind, app?: string) {
    this.host.callService(method, { name: this.topics[kind], ...(app && { app }) }).catch(() => {});
  }

  private take(image: Image) {
    ++this.count;
    this.at = performance.now();
    this.size = `${image.width}×${image.height}`;
    this.heard(image);
    if (this.drawing) return;  // the next one is newer anyway
    this.drawing = true;
    this.show(image).catch(() => {}).finally(() => { this.drawing = false; });
  }

  private async show({ encoding, data, width, height, step }: Image) {
    if (encoding === 'jpeg') {
      const bitmap = await createImageBitmap(new Blob([data], { type: 'image/jpeg' }));
      this.draw(bitmap);
      bitmap.close();
    } else if (encoding === 'rgb8') {
      const pixels = new ImageData(width, height);
      for (let y = 0, to = 0; y < height; ++y) for (let x = 0, from = y * step; x < width; ++x, to += 4) {
        pixels.data[to] = data[from++]; pixels.data[to + 1] = data[from++]; pixels.data[to + 2] = data[from++]; pixels.data[to + 3] = 255;
      }
      this.draw(pixels);
    }
  }
}
