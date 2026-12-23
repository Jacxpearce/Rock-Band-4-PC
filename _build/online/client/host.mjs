// Hosts: the server if it is not running yet, then the game from the player's folder. Says whether the game
// signed in. A player who does not exist yet is made.
//     node client/host.mjs [another player's name] [--host[=address] | --steam]
// With --host the server is for friends too, on this PC's VPN address. With --steam, for Steam friends.
// Without either, only this PC's games reach it (play-online.cmd, to try it with two games).
// With RB4_ONLINE_HIDDEN=1 (the launcher) nothing has a window: the server and Steam's program say everything here, and
// both end with the game.
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, readFileSync, statSync } from 'node:fs';
import { connect } from 'node:net';
import { join } from 'node:path';
import { createInterface } from 'node:readline/promises';
import { fileURLToPath } from 'node:url';
import { PLAYERS, ensurePlayer, hostId, play, playHidden } from './player.mjs';
import { loadConfig } from '../server/config.mjs';
import { findVpn, firewallIsOpen, openFirewall } from '../server/network.mjs';
import { HOW_TO_GET_IT, STEAM_FOLDER, findSteamDll } from '../steam/valve.mjs';

const SERVER_SECONDS = 20;
const SIGN_IN_SECONDS = 120;
const GAME_SIGN_IN_SECONDS = 30;

const root = fileURLToPath(new URL('..', import.meta.url));
const args = process.argv.slice(2);
const config = loadConfig();
const name = args.find((a) => !a.startsWith('--')) ?? hostId(config);
const host = args.find((a) => /^--host(=|$)/.test(a));
const steam = args.includes('--steam'); // host for Steam friends instead of a VPN
const folder = join(PLAYERS, name);
const hidden = process.env.RB4_ONLINE_HIDDEN === '1';
let server = null;
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

// The server greets every connection. Another program on the port would not.
function serverAnswers(address) {
  return new Promise((resolve) => {
    const socket = connect(config.identityPort, address);
    const done = (answer) => {
      socket.destroy();
      resolve(answer);
    };
    socket.setTimeout(1000, () => done(false));
    socket.once('error', () => done(false));
    socket.once('data', (data) => done(data[0] === 3));
  });
}

async function until(seconds, check) {
  for (const end = Date.now() + seconds * 1000; Date.now() < end; await wait(500)) {
    if (await check()) {
      return true;
    }
  }
  return false;
}

function fail(message) {
  console.log(`\n${message}`);
  process.exit(1);
}

async function confirm(question) {
  if (hidden) {
    return spawnSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', join(root, 'client', 'ask.ps1'),
      '-Question', question], { windowsHide: true }).status === 0;
  }
  const input = createInterface({ input: process.stdin, output: process.stdout });
  const answer = await input.question(`${question} (y/n) `);
  input.close();
  return /^y/i.test(answer.trim());
}

// The address to host on, with the way through this PC's firewall open.
async function hostAddress() {
  const vpn = host.includes('=') ? { name: 'the address given', address: host.split('=')[1] } : findVpn();
  if (!vpn) {
    fail('No VPN is connected. Connect the one you share with your friend (Radmin VPN, Tailscale...), then try again.');
  }
  console.log(`Hosting on ${vpn.address} (${vpn.name}). Only people on that network can reach the server.`);
  if (!firewallIsOpen(vpn.address)) {
    console.log('\nWindows Firewall keeps your friend out until it has a rule for this server. The rule opens the\n'
      + `server's own ports, on ${vpn.address} only. Windows will ask for your permission. To remove it later:\n`
      + '    netsh advfirewall firewall delete rule name="RB4PC Online"');
    if (await confirm(hidden ? 'Let your friend through Windows Firewall? This adds a rule for the server\'s own ports, on '
      + `${vpn.address} only. Windows will ask for your permission too.` : 'Add the rule?')) {
      try {
        openFirewall(vpn.address, config);
      } catch {
        // Refused in Windows' own question. Said below.
      }
    }
    console.log(firewallIsOpen(vpn.address) ? 'The rule is there.'
      : 'There is no rule. You can play on this PC, but your friend may not be able to connect.');
  }
  return vpn.address;
}

// Friends come in through Steam, so the server itself is for this PC only.
if (steam) {
  if (!findSteamDll()) {
    fail(HOW_TO_GET_IT);
  }
  if (spawnSync(join(STEAM_FOLDER, 'steam_host.exe'), ['--check'], { stdio: 'inherit' }).status !== 0) {
    fail('You cannot host through Steam yet. The line above says why.');
  }
}

const { online_id: onlineId } = await ensurePlayer(name, config).catch((error) => fail(error.message));
// One server at a time: two would share the accounts, but not who is online. A server for friends
// serves this PC's players too.
const vpnAddress = findVpn()?.address;
const running = (await Promise.all([config.bind, vpnAddress].filter(Boolean).map(async (address) =>
  (await serverAnswers(address) ? address : null)))).find(Boolean);
if (steam && running && running !== config.bind) {
  fail('The server is running for a VPN. Close the game and its "RB4PC Online" window, then try again.');
}
if (host && running === config.bind) {
  fail('The server is running for this PC only. Close the game and its "RB4PC Online" window, then try again.');
}
const address = host ? await hostAddress() : running ?? config.bind;
if (await serverAnswers(address)) {
  console.log('The server is already running.');
} else {
  if (hidden) {
    console.log('Starting the server.');
    // It ends when its channel to here closes, however that happens.
    server = spawn(process.execPath, [join(root, 'server', 'main.mjs'), `--address=${address}`],
      { cwd: root, stdio: ['ignore', 'inherit', 'inherit', 'ipc'], windowsHide: true });
  } else {
    console.log('Starting the server in its own window. Leave that window open.');
    spawn('cmd.exe', ['/c', 'start', 'start-server.cmd', `--address=${address}`], { cwd: root, stdio: 'ignore' });
  }
  if (!await until(SERVER_SECONDS, () => serverAnswers(address))) {
    fail(hidden ? 'The server did not start. The line above says why.' : 'The server did not start. Its window says why.');
  }
}

if (steam && hidden) {
  // It ends when its input closes, so with this program.
  spawn(join(STEAM_FOLDER, 'steam_host.exe'), ['--until-input-closes'],
    { cwd: STEAM_FOLDER, stdio: ['pipe', 'inherit', 'inherit'], windowsHide: true });
} else if (steam) {
  console.log('Letting Steam friends in from another window. Leave that one open too.');
  spawn('cmd.exe', ['/c', 'start', 'RB4PC Online - Steam', 'steam_host.exe'], { cwd: STEAM_FOLDER, stdio: 'ignore' });
}

const logSize = existsSync(config.log) ? statSync(config.log).size : 0;
const logged = (...parts) => readFileSync(config.log).subarray(logSize).toString('utf8').split('\n')
  .some((line) => parts.every((part) => line.includes(part)));
const signedIn = () => logged('"signed_in"', `"${onlineId}"`);
// The game's own sign-in, after the emulator's. Without it the game is offline.
const gameSignedIn = () => logged('auth/authenticate_by_auth_code', '"result":1', `"${onlineId}"`);

// Says whether the game signed in, waits for it to end, and ends the server with it.
async function hostHidden() {
  let over = false;
  const game = playHidden(folder, address).then((code) => {
    over = true;
    return code;
  });
  if (!await until(SIGN_IN_SECONDS, () => over || signedIn()) || !(over || await until(GAME_SIGN_IN_SECONDS, () => over || gameSignedIn()))) {
    console.log(`${onlineId} could not sign in, so the game is offline. The reason is in ${config.log}.`);
  } else if (!over) {
    console.log(`${onlineId} is signed in. You can go online in the game.`);
  }
  const code = await game;
  if (server?.connected) {
    const ended = new Promise((resolve) => server.once('exit', resolve));
    server.disconnect();
    await Promise.race([ended, wait(5000)]);
  }
  process.exit(code);
}
if (hidden) {
  await hostHidden();
}

try {
  play(folder, address);
} catch {
  process.exit(1); // it said why
}
if (!await until(SIGN_IN_SECONDS, signedIn)) {
  fail(`${onlineId} did not sign in. The game's log is in ${join(folder, 'logs')}.`);
}
if (!await until(GAME_SIGN_IN_SECONDS, gameSignedIn)) {
  fail(`${onlineId} reached the server, but the game could not sign in to it. The reason is in ${config.log}.`);
}
console.log(`\n${onlineId} is signed in to the server. You can go online in the game.`);
