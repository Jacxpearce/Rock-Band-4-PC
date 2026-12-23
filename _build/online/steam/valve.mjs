// Valve's steam_api64.dll, which the two programs here load. It is not part of this project: whoever hosts
// gets it from Valve, who ask for their agreement first. It is taken from the SDK's zip, wherever people
// keep one, and only if Valve signed it.
import { execFileSync, spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import { join, parse } from 'node:path';
import { fileURLToPath } from 'node:url';

export const STEAM_FOLDER = fileURLToPath(new URL('build', import.meta.url));
const FROM_GAMES = fileURLToPath(new URL('../client/steamdll.ps1', import.meta.url));
const NAME = 'steam_api64.dll';
const IN_ZIP = `sdk/redistributable_bin/win64/${NAME}`;

export const HOW_TO_GET_IT = `None of your Steam games has a new enough steam_api64.dll, a file of Valve's that playing through Steam needs.
Install a newer game (a free one will do), or take it from Valve, who want you to agree to their terms first:
  1. Open https://partner.steamgames.com/downloads/list and sign in with your Steam account.
  2. Read their agreement, and accept it if you agree.
  3. Download the newest Steamworks SDK, as a zip.
Then start this again. It looks in Downloads, on the Desktop, in the main folder of this drive and in your
Rock Band 4 folder. If the zip is somewhere else, drag it onto online\\invite-friend-steam.cmd.`;

const GAME_FOLDER = fileURLToPath(new URL('../..', import.meta.url));
const PLACES = [...new Set([
  ...['Downloads', 'Desktop', 'OneDrive/Desktop', 'Documents'].map((name) => join(homedir(), name)),
  ...[GAME_FOLDER, homedir()].map((path) => parse(path).root).flatMap((root) => [root, join(root, 'Downloads')]),
  GAME_FOLDER,
])];

// 64-bit code with the functions for connecting two players.
export function isSteamDll(path) {
  const data = readFileSync(path);
  return data.length > 0x100 && data.toString('latin1', 0, 2) === 'MZ' && data.readUInt16LE(data.readUInt32LE(0x3c) + 4) === 0x8664
    && data.includes('SteamAPI_ISteamNetworkingSockets_ConnectP2P') && data.includes('SteamAPI_ManualDispatch_Init');
}

function signedByValve(path) {
  const signature = execFileSync('powershell', ['-NoProfile', '-Command',
    '$s = Get-AuthenticodeSignature -LiteralPath $env:RB4_FILE; "$($s.Status) $($s.SignerCertificate.Subject)"'],
  { encoding: 'utf8', env: { ...process.env, RB4_FILE: path } });
  return /^Valid .*O=Valve Corp/.test(signature);
}

function sdksIn(place) {
  try {
    return readdirSync(place).filter((name) => /^steamworks_sdk.*\.zip$/i.test(name)).map((name) => join(place, name));
  } catch {
    return []; // not there, or not ours to read
  }
}

// Where it is, after taking it from this SDK or the newest one there is. Null when there is none.
export function findSteamDll({ sdk = null, folder = STEAM_FOLDER, places = PLACES, isGenuine = signedByValve } = {}) {
  const dll = join(folder, NAME);
  if (existsSync(dll)) {
    return dll;
  }
  const zips = sdk ? [sdk] : places.flatMap(sdksIn).sort((a, b) => statSync(b).mtimeMs - statSync(a).mtimeMs);
  for (const zip of zips) {
    const work = mkdtempSync(join(tmpdir(), 'rb4valve-'));
    try {
      execFileSync(join(process.env.SystemRoot, 'System32', 'tar.exe'), ['-x', '-f', zip, '-C', work, IN_ZIP], { stdio: 'ignore' });
      if (isSteamDll(join(work, IN_ZIP)) && isGenuine(join(work, IN_ZIP))) {
        console.log(`Using Valve's file from ${zip}`);
        copyFileSync(join(work, IN_ZIP), dll);
        return dll;
      }
    } catch {
      // Not a whole SDK. The next one may be.
    } finally {
      rmSync(work, { recursive: true });
    }
  }
  if (!sdk && places === PLACES) { // no SDK: a Steam game's own
    spawnSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', FROM_GAMES, '-To', dll], { stdio: 'inherit' });
  }
  return existsSync(dll) ? dll : null;
}
