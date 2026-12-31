export type Imu = SrfViz.Messages[5];
export type Fix = SrfViz.Messages[22];

export type AndroidHost = {
  onTopic(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void;
  rpc(method: 'params/set', params: { node: string; parameters: Record<string, unknown> }): Promise<{ results?: SrfViz.ParameterResult[] }>;
} & Parameters<HTMLElementTagNameMap['srf-viz-topic-picker']['start']>[0];
