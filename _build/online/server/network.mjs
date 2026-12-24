// How friends on other PCs reach this server: over a VPN. The sign-in protocol sends passwords
// unencrypted (docs/SERVICES.md), so the server listens on the VPN's address and on no other.
import { execFileSync, spawnSync } from 'node:child_process';
import { networkInterfaces } from 'node:os';
import { normalize } from 'node:path';

const VPN = /radmin|tailscale|zerotier|hamachi|wireguard/i;
const RULE = 'RB4PC Online';
// Friends who play through Steam arrive from here (steam/src/host.cpp), so they do not pass for this PC.
const STEAM_FRIENDS = /^(::ffff:)?127\.0\.0\.4$/;

// The first connected VPN: { name, address }, or undefined.
export function findVpn(interfaces = networkInterfaces()) {
  return Object.entries(interfaces).filter(([name]) => VPN.test(name)).flatMap(([name, addresses]) =>
    addresses.filter((a) => a.family === 'IPv4' && !a.address.startsWith('169.254.')).map(({ address }) => ({ name, address })))[0];
}

// Whether a connection comes from this PC. One to the VPN address comes from that same address, not
// from 127.0.0.1, and no other PC can have it.
export const isSteamFriend = ({ remoteAddress }) => STEAM_FRIENDS.test(remoteAddress ?? '');

export function isThisPc({ remoteAddress, localAddress }) {
  if (STEAM_FRIENDS.test(remoteAddress ?? '')) {
    return false;
  }
  return remoteAddress === localAddress || /^(::ffff:)?127\.|^::1$/.test(remoteAddress ?? '');
}

// Whether this project's own rule is there, for this address and this Node.js.
export function firewallIsOpen(address) {
  const { status, stdout } = spawnSync('netsh', ['advfirewall', 'firewall', 'show', 'rule', `name=${RULE}`, 'verbose'], { encoding: 'utf8' });
  return status === 0 && stdout.includes(`${address}/32`) && stdout.toLowerCase().includes(process.execPath.toLowerCase());
}

// Two rules that let others reach the server's ports on this address only.
export function firewallCommands(address, { identityPort, webApiPort, apiPort, sompPorts, sompServer }) {
  const rule = (program, protocol, ports) => `netsh advfirewall firewall add rule name="${RULE}" dir=in action=allow `
    + `program="${program}" protocol=${protocol} localport=${ports} localip=${address}`;
  return [
    `netsh advfirewall firewall delete rule name="${RULE}"`,
    rule(process.execPath, 'TCP', [identityPort, webApiPort, apiPort].join(',')),
    rule(normalize(sompServer), 'UDP', sompPorts.join('-')),
  ];
}

// Windows asks for permission, as this needs an administrator. Refusing it throws.
export function openFirewall(address, config) {
  const all = `/c ${firewallCommands(address, config).join(' & ')}`.replaceAll("'", "''");
  execFileSync('powershell',
    ['-NoProfile', '-Command', `Start-Process cmd -Verb RunAs -Wait -WindowStyle Hidden -ArgumentList '${all}'`], { stdio: 'ignore' });
}
