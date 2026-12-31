export type Image = SrfViz.Messages[17];

export type PicamHost = {
  subscribe(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void;
  subscribe(name: string, callback: (image: Image) => void): () => void;
  callService(name: 'params/set', request: { node: string; parameters: Record<string, unknown> }): Promise<{ results?: SrfViz.ParameterResult[] }>;
  getParameters(node: string, names: string[]): Promise<{ values?: Record<string, number> }>;
} & Parameters<HTMLElementTagNameMap['srf-viz-topic-picker']['start']>[0];
