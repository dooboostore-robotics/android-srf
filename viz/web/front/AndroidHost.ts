export type Imu = SrfViz.Messages[5];
export type Fix = SrfViz.Messages[22];

export type AndroidHost = {
  subscribe(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void;
  callService(name: 'params/set', request: { node: string; parameters: Record<string, unknown> }): Promise<{ results?: SrfViz.ParameterResult[] }>;
} & Parameters<HTMLElementTagNameMap['srf-viz-topic-picker']['start']>[0];
