// The players of this PC: their accounts and folders. What is in a folder is made by play.ps1.
import { execFileSync, spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, renameSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { HOST, ONLINE_DATA } from '../server/config.mjs';
import { Database } from '../server/db.mjs';

export const GAME_FOLDER = resolve(fileURLToPath(new URL('../..', import.meta.url)));
export const PLAYERS = join(ONLINE_DATA, 'players');
const SCRIPT = fileURLToPath(new URL('play.ps1', import.meta.url));
const MESSAGES = {
  'invalid-name': 'A name has 3 to 16 letters, digits, "-" or "_", and starts with a letter.',
  exists: 'That name is taken.',
};

const file = (folder) => join(folder, 'player.json');

export function readPlayer(folder) {
  return existsSync(file(folder)) ? JSON.parse(readFileSync(file(folder), 'utf8')) : null;
}

export function writePlayer(folder, player) {
  mkdirSync(folder, { recursive: true });
  writeFileSync(file(folder), `${JSON.stringify(player, null, 4)}\n`);
}

// A name from the launcher as an online ID, or the one for a player without a usable name.
export function toOnlineId(name) {
  const id = name.normalize('NFKD').replace(/[^A-Za-z0-9_-]/g, '').replace(/^[^A-Za-z]+/, '').slice(0, 16);
  return id.length >= 3 ? id : 'RB4Host';
}

// The launcher's profile name: from its options, or else what the game kept of it, or ''.
function profileName() {
  const options = join(GAME_FOLDER, 'rb4_options.toml');
  const name = existsSync(options) && /^rb4_profile_name\s*=\s*"(.*)"/m.exec(readFileSync(options, 'utf8'))?.[1];
  if (name) {
    return name;
  }
  try {
    const users = JSON.parse(readFileSync(join(GAME_FOLDER, 'user', 'users.json'), 'utf8')).Users.user;
    return users.find((user) => user.player_index === 1)?.user_name ?? '';
  } catch { // the game has not run in this folder yet
    return '';
  }
}

// The host's own online ID: the launcher's profile name. When that has changed, the account and its folder
// are renamed, so its friends and saves stay. A name that somebody has already is not taken.
export function hostId({ database }) {
  const name = profileName();
  const before = existsSync(HOST) ? readFileSync(HOST, 'utf8').trim() : toOnlineId(name);
  const wanted = name ? toOnlineId(name) : before;
  const player = readPlayer(join(PLAYERS, before));
  if (player && before !== wanted) {
    const db = new Database(database);
    try {
      if (!db.renameAccount(before, wanted)) {
        return before;
      }
      try {
        renameSync(join(PLAYERS, before), join(PLAYERS, wanted));
      } catch { // the game or a log in it is still open
        db.renameAccount(wanted, before);
        return before;
      }
      writePlayer(join(PLAYERS, wanted), { ...player, online_id: wanted });
    } finally {
      db.close();
    }
  }
  mkdirSync(ONLINE_DATA, { recursive: true });
  writeFileSync(HOST, wanted);
  return wanted;
}

// The player's account and folder, made when there are none. Their password is random. The server keeps a
// hash of it only, so it is in the folder too. `friendOf`: an account to be friends with. `own`: this PC's own player,
// whose name is theirs on this PC's server even when an account has it (a friend's from before, a deleted folder's).
export async function ensurePlayer(onlineId, { database, players = PLAYERS, friendOf = null, own = false }) {
  const known = readPlayer(join(players, onlineId));
  if (known && !own) {
    return known;
  }
  const db = new Database(database);
  try {
    const password = known?.password ?? randomBytes(18).toString('base64url');
    const before = own && db.account(onlineId);
    if (before && !await db.checkPassword(onlineId, password)) {
      await db.setPassword(before.id, password);
    }
    const { account, error } = before ? { account: before } : await db.createAccount(onlineId, password);
    if (error) {
      throw new Error(`${onlineId}: ${MESSAGES[error] ?? error}`);
    }
    const friend = friendOf && db.account(friendOf);
    if (friend) {
      db.addFriend(friend.id, account.id);
      db.addFriend(account.id, friend.id);
    }
    const player = { online_id: account.online_id, password };
    writePlayer(join(players, onlineId), player);
    return player;
  } finally {
    db.close();
  }
}

const playArguments = (folder, server) =>
  ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', SCRIPT, '-Folder', folder, '-Server', server];
export const play = (folder, server) => execFileSync('powershell', playArguments(folder, server), { stdio: 'inherit' });
// The same without a window (RB4_ONLINE_HIDDEN), where play.ps1 stays until the game ends: its exit code, then.
export const playHidden = (folder, server) => new Promise((resolve) => {
  const game = spawn('powershell', playArguments(folder, server), { stdio: 'inherit', windowsHide: true });
  game.once('error', () => resolve(1));
  game.once('exit', (code) => resolve(code ?? 1));
});
