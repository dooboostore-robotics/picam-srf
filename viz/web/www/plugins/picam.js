import { button, buttonRow, row, setLevel } from './util.js';

// Raspberry Pi camera panel (picam_srf): the camera's diagnostics status from PicamNode — level, message, camera and fps, images
// per second of each topic, dropped images, exposure, image age — and one on/off button per topic (the node's enable_*
// parameters through params/set; the state comes back in the same status). The picture is on the Camera tab (realsense.js).
// Module URL options: ?status=<diagnostics name> · ?node=<PicamNode>
const params = new URL(import.meta.url).searchParams;
const NAME = params.get('status') || 'Picam';
const NODE = params.get('node') || 'picam';
const LEVELS = ['ok', 'warn', 'bad'];
const STREAMS = [  // [diagnostics key ("off" when switched off), parameter, label]
  ['compressed_rate', 'enable_compressed', 'jpeg'],
  ['raw_rate', 'enable_raw', 'raw'],
];

export function init(host) {
  const body = host.addPanel('Picam');
  const status = row(body, 'status');
  const camera = row(body, 'camera');
  const rates = STREAMS.map(([, , label]) => row(body, label));
  const dropped = row(body, 'dropped');
  const exposure = row(body, 'exposure');
  const age = row(body, 'image age');
  for (const node of [camera, ...rates]) node.style.fontWeight = '600';

  let latest = null;
  let at = 0;
  const buttons = buttonRow(body);
  const toggles = STREAMS.map(([key, param, label]) => {
    const b = button(buttons, label, async () => {
      const next = ((latest && latest.values) || []).some((entry) => entry.key === key && entry.value === 'off');
      b.disabled = true;
      const r = await host.rpc('params/set', { node: NODE, parameters: { [param]: next } })
        .catch((error) => ({ results: [{ successful: false, reason: error.message }] }));
      b.disabled = false;
      const result = (r.results || [])[0] || {};
      host.toast?.(result.successful ? `${label}: ${next ? 'on' : 'off'}` : `${label}: ${result.reason || 'failed'}`);
    });
    b.title = `${NODE} parameter ${param}`;
    return b;
  });
  const show = () => {
    if (!latest || performance.now() - at > 3000) {
      setLevel(status, `no data (${NAME})`);
      for (const node of [camera, ...rates, dropped, exposure, age]) setLevel(node, '-');
      return;
    }
    const values = new Map((latest.values || []).map((entry) => [entry.key, entry.value]));
    const get = (key) => values.get(key) ?? '-';
    setLevel(status, latest.message || '-', LEVELS[Math.min(latest.level, 2)]);
    STREAMS.forEach(([key, , label], i) => {
      const off = get(key) === 'off';
      setLevel(rates[i], off ? 'off' : `${get(key)} Hz`);
      toggles[i].textContent = `${label} ${off ? 'on' : 'off'}`;
    });
    setLevel(camera, `${get('camera')} · ${get('camera_fps')} fps`);
    setLevel(dropped, `${get('dropped_frames')} · late ${get('late_frames')}`);
    setLevel(exposure, `${get('exposure_ms')} ms · gain ${get('analogue_gain')}`);
    setLevel(age, `${get('image_age')} s · connected ${get('connected')}`);
  };
  host.onTopic('diagnostics', (message) => {
    for (const item of (message.status || [])) {
      if (item.name !== NAME) continue;
      latest = item;
      at = performance.now();
    }
    show();
  });
  window.addEventListener('robot-focus', () => { latest = null; show(); });  // several robots: show the one in focus
  setInterval(show, 1000);
  show();
}
