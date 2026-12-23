// Settings: the defaults below, then config.json beside this file's folder, if there is one.
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('..', import.meta.url));
// Accounts, players' folders and the log: with the launcher's own data, which an update leaves alone.
export const ONLINE_DATA = join(root, '..', 'userdata', 'online');

export const HOST = join(ONLINE_DATA, 'host.txt'); // the online ID of whoever hosts here

export const defaults = {
  // Only this PC. The sign-in protocol sends passwords unencrypted (docs/SERVICES.md), so do not
  // open it to a network without a VPN or a TLS tunnel in front. `main.mjs --address=<VPN address>`
  // sets this and the next one.
  bind: '127.0.0.1',
  // The address players' games are told to connect to.
  publicAddress: '127.0.0.1',
  identityPort: 31313,
  webApiPort: 31315,
  apiPort: 8460,
  sompPorts: [8500, 8599],
  sompServer: `${root}somp/build/somp_server${process.platform === 'win32' ? '.exe' : ''}`,
  database: join(ONLINE_DATA, 'rb4online.db'),
  log: join(ONLINE_DATA, 'server.log'),
  // Where authorization codes are redeemed: this service, or a self-hosted shadNet's Web API.
  oauthUrl: null,
  // Rock Band 4's own client ID (SCEA), from the game's net.dta.
  clientId: '3523519d-7473-44d3-a42f-8f2c69c809fe',
  clientSecret: 'unused',
  // Let the sign-in protocol create accounts. Off: only an invitation does (client/package.mjs).
  openRegistration: false,
  emptyRoomSeconds: 60,
  unusedRoomSeconds: 300,
};

export function loadConfig(overrides = {}) {
  const path = join(ONLINE_DATA, 'config.json');
  const file = existsSync(path) ? JSON.parse(readFileSync(path, 'utf8')) : {};
  const config = { ...defaults, ...file, ...overrides };
  config.oauthUrl ??= `http://${config.bind}:${config.webApiPort}`;
  return config;
}
