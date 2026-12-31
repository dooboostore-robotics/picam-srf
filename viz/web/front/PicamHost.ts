export type Image = SrfViz.Messages[17];

export type PicamHost = {
  onTopic(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void;
  onTopic(name: string, callback: (image: Image) => void): () => void;
  rpc(method: 'params/set', params: { node: string; parameters: Record<string, unknown> }): Promise<{ results?: SrfViz.ParameterResult[] }>;
  getParameters(node: string, names: string[]): Promise<{ values?: Record<string, number> }>;
} & Parameters<HTMLElementTagNameMap['srf-viz-topic-picker']['start']>[0];
