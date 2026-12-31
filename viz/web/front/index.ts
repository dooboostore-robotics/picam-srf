// Module URL options: ?status=<diagnostics name> · ?node=<PicamNode> · ?image=<jpeg topic> (the raw one: without /compressed)
import type { PicamHost } from './PicamHost.ts';
import { PicamPlugin } from './PicamPlugin.ts';

const params = new URL(import.meta.url).searchParams;
const names = { status: params.get('status') || 'Picam', node: params.get('node') || 'picam', image: params.get('image') || 'camera/image_raw/compressed' };

export default { picam: (host: PicamHost) => new PicamPlugin(host, names) };
