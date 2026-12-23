// Makes an invitation for a friend: the account they play with on this server, and how to reach it.
//     node client/package.mjs [their name] [--steam [steamworks_sdk.zip] | --address=<this PC's VPN address>] [--to=<folder>]
// The account has a random password, so an invitation is for that one friend only. They open it with their own
// launcher (Online > Join), which has everything else.
import { execFileSync, spawn } from 'node:child_process';
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { createInterface } from 'node:readline/promises';
import { fileURLToPath } from 'node:url';
import { loadConfig } from '../server/config.mjs';
import { findVpn } from '../server/network.mjs';
import { HOW_TO_GET_IT, findSteamDll } from '../steam/valve.mjs';
import { GAME_FOLDER, PLAYERS, ensurePlayer, hostId, writePlayer } from './player.mjs';

const STEAM_ADDRESS = '127.0.0.1'; // steam_join has the server's ports there, on the friend's own PC

const CONNECT = {
  vpn: 'Join the same VPN network as your friend (they tell you which one) and check that it is connected.',
  steam: `Start Steam and sign in. You and your friend must be friends in Steam.
   Steam shows both of you playing "Spacewar". That is Valve's example game, whose number this borrows.`,
};

export async function makeInvitation({ onlineId, address, to, host, config = loadConfig(), players = PLAYERS, steamDll = null }) {
  if (onlineId.toLowerCase() === host.toLowerCase()) {
    throw new Error('That is your own name. An invitation needs your friend\'s.');
  }
  const player = await ensurePlayer(onlineId, { database: config.database, players, friendOf: host });
  const work = mkdtempSync(join(tmpdir(), 'rb4invite-'));
  try {
    writePlayer(work, { online_id: player.online_id, password: player.password, server: address, ...(steamDll && { steam: true }) });
    if (steamDll) {
      copyFileSync(steamDll, join(work, 'steam_api64.dll'));
    }
    writeFileSync(join(work, 'README.txt'), readFileSync(fileURLToPath(new URL('README.txt', import.meta.url)), 'utf8')
      .replaceAll('@ONLINE_ID@', player.online_id).replace('@CONNECT@', steamDll ? CONNECT.steam : CONNECT.vpn)
      .replace(/\r?\n/g, '\r\n'));
    mkdirSync(to, { recursive: true });
    const zip = join(resolve(to), `RB4PC Online - ${player.online_id}${steamDll ? ' (Steam)' : ''}.zip`);
    rmSync(zip, { force: true });
    execFileSync(join(process.env.SystemRoot, 'System32', 'tar.exe'), ['-a', '-c', '-f', zip, '-C', work, '.']);
    return zip;
  } finally {
    rmSync(work, { recursive: true });
  }
}

async function askName() {
  const input = createInterface({ input: process.stdin, output: process.stdout });
  const name = await input.question('Your friend\'s name in the game (3 to 16 letters or digits): ');
  input.close();
  return name.trim();
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const args = process.argv.slice(2);
  const option = (name) => args.find((a) => a.startsWith(`--${name}=`))?.slice(name.length + 3);
  const isZip = (a) => /\.zip$/i.test(a);
  const steamDll = args.includes('--steam') ? findSteamDll({ sdk: args.find(isZip) }) : null;
  if (args.includes('--steam') && !steamDll) {
    console.log(HOW_TO_GET_IT);
    process.exit(1);
  }
  const address = steamDll ? STEAM_ADDRESS : option('address') ?? findVpn()?.address;
  if (!address) {
    console.log('No VPN is connected. Connect the one you share with your friend, then try again.');
    process.exit(1);
  }
  try {
    const config = loadConfig();
    const host = hostId(config);
    await ensurePlayer(host, config);
    const onlineId = args.find((a) => !a.startsWith('--') && !isZip(a)) ?? await askName();
    const zip = await makeInvitation({ onlineId, address, steamDll, host, config, to: option('to') ?? join(GAME_FOLDER, 'For a friend') });
    console.log(`\nSend this to your friend, and to no one else: it signs in as them.\n    ${zip}\nIt connects ${steamDll ? 'through Steam' : `to ${address}`}. They open it in their launcher: Online, "Join a friend".`);
    spawn('explorer.exe', [`/select,"${zip}"`], { windowsVerbatimArguments: true, detached: true, stdio: 'ignore' }).unref();
  } catch (error) {
    console.log(error.message);
    process.exit(1);
  }
}
