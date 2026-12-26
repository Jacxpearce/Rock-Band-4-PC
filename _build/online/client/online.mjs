// The launcher's Online switch: while it is on, this PC is online with its Steam friends. A friend who is online already
// has the server: this PC joins them. With nobody, this PC has the server, and friends who go online later join it.
// The launcher starts the game itself (Play), with the folder that userdata\online\ready names, while that is there.
import { spawn } from 'node:child_process';
import { rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { PLAYERS, ensurePlayer, hostId } from './player.mjs';
import { endWithLauncher, serverAnswers, until, wait } from './watch.mjs';
import { ONLINE_DATA, loadConfig } from '../server/config.mjs';
import { HOW_TO_GET_IT, STEAM_FOLDER, findSteamDll } from '../steam/valve.mjs';

// What steam_join and steam_host end with (steam/src/tunnel.h).
const FAILED = 1; // it said why
const GO_ON = 3; // join: nobody is online, or the friend is not any more. host: a friend has the server
const NOT_THEM = 4; // join: none of the friends found was wanted, or theirs is another version
const LOOK_SECONDS = 6;
const RETRY_MS = 10000;
const AGAIN_SECONDS = 60; // before the friend who could not be joined is tried again

const root = fileURLToPath(new URL('..', import.meta.url));
const READY = join(ONLINE_DATA, 'ready');
const config = loadConfig();

let last = '';
function say(line) {
  const text = line.replace(/^\d\d:\d\d:\d\d {2}/, '').trim();
  if (text && text !== last) {
    last = text;
    console.log(text);
  }
}

// One of Steam's two programs, which ends when its input closes, so with this one too. Its exit code.
function program(name, args, onLine) {
  return new Promise((resolve) => {
    const child = spawn(join(STEAM_FOLDER, name), [...args, '--until-input-closes'],
      { cwd: STEAM_FOLDER, stdio: ['pipe', 'pipe', 'inherit'], windowsHide: true });
    child.stdin.on('error', () => {});
    let rest = '';
    child.stdout.setEncoding('utf8').on('data', (data) => {
      const lines = (rest + data).split('\n');
      rest = lines.pop();
      lines.forEach((line) => {
        say(line);
        onLine(line, child);
      });
    });
    child.once('error', (error) => {
      say(`${name} did not start: ${error.message}`);
      resolve(FAILED);
    });
    child.once('close', (code) => resolve(code ?? FAILED));
  });
}

// The game's folder made ready to sign in here with this name.
let prepared = null;
async function prepare(folder, onlineId) {
  if (prepared === onlineId) {
    return;
  }
  const code = await new Promise((resolve) => {
    const script = spawn('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', join(root, 'client', 'play.ps1'),
      '-Folder', folder, '-Server', config.bind, '-OnlineId', onlineId, '-NoStart'], { stdio: ['ignore', 'inherit', 'inherit'], windowsHide: true });
    script.once('error', () => resolve(1));
    script.once('exit', resolve);
  });
  if (code !== 0) {
    process.exit(1); // it said why
  }
  prepared = onlineId;
}

// The player's name on the friend's server: their own, or with a number where the friend has the same.
async function register({ online_id: name, password }) {
  for (let number = 1; number <= 9; ++number) {
    const id = number === 1 ? name : `${name.slice(0, 15)}${number}`;
    const answer = await fetch(`http://${config.bind}:${config.apiPort}/rb4pc/join`, {
      method: 'POST', body: JSON.stringify({ online_id: id, password }), signal: AbortSignal.timeout(15000),
    }).then((response) => response.json()).catch(() => null);
    if (answer?.result !== 'taken') {
      return id;
    }
  }
  return name;
}

let turn = 0; // a new one each time what this PC is connected to changes
function notReady() {
  ++turn;
  rmSync(READY, { force: true });
}
async function ready(folder, name, message) {
  const mine = turn;
  await prepare(folder, await name());
  if (mine === turn) {
    writeFileSync(READY, join(folder, 'user'));
    say(message);
  }
}

// The server here, for this PC and its friends, until a friend's is the one to use.
async function host(player, folder, mayJoin) {
  const server = spawn(process.execPath, [join(root, 'server', 'main.mjs'), `--address=${config.bind}`],
    { cwd: root, stdio: ['ignore', 'ignore', 'inherit', 'ipc'], windowsHide: true });
  let ended = false;
  const end = new Promise((resolve) => server.once('exit', () => resolve(ended = true)));
  if (!await until(20, () => ended || serverAnswers(config.bind, config.identityPort)) || ended) {
    server.kill();
    return FAILED;
  }
  const code = await program('steam_host.exe', mayJoin ? [`--yield=${yielded ? AGAIN_SECONDS : 0}`] : [], (line, child) => {
    better = /Joining them \((\d+)\)/.exec(line)?.[1] ?? better;
    if (line.includes('Hosting through Steam')) {
      end.then(() => child.stdin.end());
      // Not at once: a friend who went online at the same moment may have the server instead.
      ready(folder, () => wait(3000).then(() => player.online_id), 'You are online. Friends who turn on online join you. Press Play on Home.');
    }
  });
  notReady();
  if (server.connected) {
    server.disconnect();
  }
  await Promise.race([end, wait(5000)]);
  server.kill();
  return ended && code === 0 ? FAILED : code;
}

notReady();
process.on('exit', notReady);
if (process.env.RB4_LAUNCHER_PID) {
  endWithLauncher(0, 'Online is off.');
}
if (!findSteamDll()) {
  console.log(HOW_TO_GET_IT);
  process.exit(1);
}
const name = hostId(config);
const folder = join(PLAYERS, name);
const player = await ensurePlayer(name, { ...config, own: true });

let mayJoin = true; // a friend who goes online while nobody uses this PC's server
let yielded = false; // this PC's server ended for a friend's
let better = ''; // that friend's SteamID
for (;;) {
  let connected = false;
  // Not the same for everyone: two who go online together would both find nobody.
  const seconds = LOOK_SECONDS + Math.floor(Math.random() * 4);
  const joined = await program('steam_join.exe', [`--find=${seconds}`, ...(better ? [better] : [])], (line) => {
    const friend = /Connected to (.*) through Steam/.exec(line)?.[1];
    if (friend) {
      connected = true;
      ready(folder, () => register(player), `You are online with ${friend}. Press Play on Home.`);
    }
  });
  notReady();
  if (joined === FAILED) {
    await wait(RETRY_MS);
    continue;
  }
  if (connected) {
    yielded = false;
    continue;
  }
  // Theirs is another version, or the player wanted none of them: not again and again.
  mayJoin &&= joined !== NOT_THEM;
  better = '';
  const hosted = await host(player, folder, mayJoin);
  yielded = hosted === GO_ON;
  if (hosted === FAILED) {
    await wait(RETRY_MS);
  }
}
