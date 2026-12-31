// Module URL options: ?status=<diagnostics name> · ?node=<SensorServerNode> · ?imu=<imu topic> · ?gps=<gps topic>
import type { AndroidHost } from './AndroidHost.ts';
import { AndroidPlugin } from './AndroidPlugin.ts';

const params = new URL(import.meta.url).searchParams;
const names = { status: params.get('status') || 'Android', node: params.get('node') || 'sensor_server', imu: params.get('imu') || 'imu/data', gps: params.get('gps') || 'gps/fix' };

export default { android: (host: AndroidHost) => new AndroidPlugin(host, names) };
