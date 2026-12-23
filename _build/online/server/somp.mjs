// Runs the game server (somp/) and opens and closes its rooms.
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';

const OPEN_TIMEOUT = 5000;
const REMIND_AFTER = 15000;
// The game's "ready up" is its PageDown action. Which button that is, is in its joypad.dta; the green one
// does nothing before that. See docs/PROTOCOL.md.
export const READY_BUTTON = 'the ORANGE fret on a guitar, the kick pedal on drums, R1 (RB) on a controller';
const PLACES = ['left guitar', 'drums', 'vocals', 'right guitar']; // the four slots on screen
const PARTS = ['guitar', 'bass', 'drums', 'pro drums', 'vocals', 'harmonies'];
const DIFFICULTIES = ['easy', 'medium', 'hard', 'expert'];
const WHY_BACK = { 0: 'the leader went back', 2: 'fewer than two players are left', 3: 'a game did not finish loading the song' };
const NO_SLOT = -1; // what the game itself reports for a member who is not ready (40f02310)

export class SompHost {
  constructor({ log, config, onClosed = () => {} }) {
    Object.assign(this, { log, config, onClosed });
    this.rooms = new Map(); // session guid -> { port, publicKey, players, members, idleSince, used }
    this.waiting = new Map(); // session guid -> { resolve, reject }
  }

  async start() {
    const { sompServer, sompPorts, bind } = this.config;
    this.process = spawn(sompServer, [String(sompPorts[0]), String(sompPorts[1]), bind], { windowsHide: true });
    this.process.stdin.on('error', () => {});
    this.process.stderr.on('data', (data) => this.log('somp', 'stderr', { text: data.toString().trim() }));
    const ready = new Promise((resolve, reject) => {
      this.process.once('error', reject);
      this.process.once('exit', (code) => reject(new Error(`the game server stopped (${code})`)));
      this.onReady = resolve;
    });
    this.exited = new Promise((resolve) => this.process.once('exit', resolve));
    this.process.on('exit', (code) => {
      this.log('somp', 'stopped', { exit: code });
      this.running = false;
      this.waiting.forEach(({ reject }) => reject(new Error('the game server stopped')));
      [...this.rooms.keys()].forEach((guid) => this.#forget(guid));
    });
    createInterface({ input: this.process.stdout }).on('line', (line) => this.#event(line));
    await ready;
    this.running = true;
    this.timer = setInterval(() => {
      this.#closeIdle();
      this.#remind();
    }, 5000);
    this.timer.unref();
  }

  async stop() {
    clearInterval(this.timer);
    if (this.running) {
      this.process.stdin.end('quit\n');
    }
    await this.exited;
  }

  open(guid) {
    return new Promise((resolve, reject) => {
      if (!this.running) {
        reject(new Error('the game server is not running'));
        return;
      }
      const timer = setTimeout(() => settle(reject)(new Error('the game server did not answer')), OPEN_TIMEOUT);
      const settle = (then) => (value) => {
        clearTimeout(timer);
        this.waiting.delete(guid);
        then(value);
      };
      this.waiting.set(guid, { resolve: settle(resolve), reject: settle(reject) });
      this.process.stdin.write(`open ${guid}\n`);
    });
  }

  close(guid) {
    if (this.running && this.rooms.has(guid)) {
      this.process.stdin.write(`close ${guid}\n`);
    }
  }

  #event(line) {
    let event;
    try {
      event = JSON.parse(line);
    } catch {
      this.log('somp', 'unreadable', { size: line.length });
      return;
    }
    const { event: name, session, public_key: publicKey, ...fields } = event;
    this.log('somp', name, { session, ...fields });
    const room = this.rooms.get(session);
    const member = room?.members.get(event.player);
    if (name === 'ready' && !session) { // the game server itself. With a session, it is a player
      this.onReady();
    } else if (name === 'opened') {
      const opened = {
        port: event.port,
        publicKey,
        players: new Set(), // connected
        members: new Map(), // in the band, in the order they joined: the first one leads
        idleSince: Date.now(),
        used: false,
      };
      this.rooms.set(session, opened);
      this.waiting.get(session)?.resolve(opened);
    } else if (name === 'open_failed') {
      this.waiting.get(session)?.reject(new Error(event.reason));
    } else if (name === 'connected' && room) {
      room.players.add(event.player);
      room.used = true;
    } else if (name === 'joined' && room) {
      room.members.set(event.player, { name: event.name, account: event.account, slot: NO_SLOT });
      room.remindAt = Date.now() + REMIND_AFTER;
      this.log.say(`${event.name} is in the lobby (${room.members.size} there), not ready yet. To ready up: ${READY_BUTTON}.`);
    } else if ((name === 'ready' || name === 'unready') && member) {
      member.slot = event.slot ?? NO_SLOT;
      const ready = [...room.members.values()].filter(({ slot }) => slot !== NO_SLOT).length;
      const how = name === 'ready' ? `READY on ${PLACES[event.slot]}` : 'no longer ready';
      this.log.say(`${member.name} is ${how} (${ready} of ${room.members.size}).`);
    } else if (name === 'ready_refused' && member) {
      this.log.say(event.stage ? `${member.name} cannot ready up until the band is back in the green room.`
        : !event.leader_ready && [0, 3].includes(event.asked_slot) ? `${member.name} cannot ready up yet: the first guitar is kept for the host. They can try again once the host is ready.`
        : `${member.name} cannot ready up: no place is free for their instrument (${PLACES[event.asked_slot] ?? 'unknown'}). A band has two guitars, one drum kit and one singer.`);
    } else if (name === 'continue_refused' && member) {
      this.log.say(`${member.name} cannot go on to the songs: ${event.reason}.`);
    } else if (name === 'library') {
      this.log.say(`The band is choosing songs. The ${event.players} players have ${event.shared_songs} songs in common, and each picks one.`);
    } else if (name === 'song_picked' && member) {
      this.log.say(`${member.name} picked "${event.song}".`);
    } else if (name === 'song_refused' && member) {
      this.log.say(event.song ? `${member.name} cannot have "${event.song}": ${event.reason}.`
        : `${member.name} cannot take a song back: ${event.reason}.`);
    } else if (name === 'song_removed' && member) {
      this.log.say(`"${event.song}" is out of the setlist: ${event.reason} (${member.name}).`);
    } else if (name === 'loaded' && member) {
      this.log.say(`${member.name}'s game has loaded the setlist.`);
    } else if (name === 'confirmed' && member) {
      this.log.say(`${member.name} ${event.confirmed ? 'confirmed the setlist' : 'wants to change the setlist'}.`);
    } else if (name === 'setlist') {
      this.log.say(`Everyone agreed on ${event.songs.length === 1 ? 'the song' : `${event.songs.length} songs`}. Now each picks an instrument and a difficulty.`);
    } else if (name === 'instrument' && member) {
      this.log.say(`${member.name} plays ${PARTS[event.part]}.`);
    } else if (name === 'difficulty' && member) {
      this.log.say(`${member.name} plays on ${DIFFICULTIES[event.difficulty]}.`);
    } else if (name === 'song_load') {
      this.log.say(`Loading "${event.song}" (song ${event.place} of ${event.of}).`);
    } else if (name === 'song_uploaded') {
      this.log.say(`${event.name}'s game has sent the song to the server, so the others can go on loading.`);
    } else if (name === 'ready_to_play') {
      this.log.say(`${event.name} has loaded it (${Math.round(event.ms / 1000)} seconds).`);
    } else if (name === 'still_loading') {
      this.log.say(`Still waiting for ${event.name}'s game to load the song. Nobody can play before that. It can take up to 3 minutes: do not quit.`);
    } else if (name === 'song_start') {
      this.log.say('The song starts for everyone.');
    } else if (name === 'no_scores') {
      this.log.say(`${event.name}'s game sends no scores, so nobody sees how they do. They need the same version of Rock Band 4 PC as you.`);
    } else if (name === 'failed') {
      this.log.say(`${event.name} failed. Another player's overdrive can bring them back.`);
    } else if (name === 'rescued' && member) {
      this.log.say(`${member.name} brought ${event.name} back.`);
    } else if (name === 'finished') {
      this.log.say(`${event.name} finished the song.`);
    } else if (name === 'performer_left') {
      this.log.say(`${event.name} left during the song. The others play on.`);
    } else if (name === 'song_won') {
      this.log.say(`Song finished together: ${event.scores.map((s) => `${s.name} ${s.score}${s.complete ? '' : ' (left early, or sent no results)'}`).join(', ')}.`);
    } else if (name === 'song_lost') {
      this.log.say('The band failed the song.');
    } else if (name === 'song_restart') {
      this.log.say(`Once more: "${event.song}".`);
    } else if (name === 'green_room') {
      this.log.say(`The band is back in the green room: ${WHY_BACK[event.reason]}.`);
    } else if (name === 'left' && member) {
      room.members.delete(event.player);
      this.log.say(`${member.name} left the lobby (${room.members.size} there).`);
    } else if (name === 'disconnected' && room) {
      room.players.delete(event.player);
      room.idleSince = Date.now();
    } else if (name === 'closed') {
      this.#forget(session);
    }
  }

  #forget(guid) {
    if (this.rooms.delete(guid)) {
      this.onClosed(guid);
    }
  }

  // Whoever is in a lobby and not ready may not know how. The game's own hint is small.
  #remind() {
    for (const room of this.rooms.values()) {
      const waiting = [...room.members.values()].filter(({ slot }) => slot === NO_SLOT).map(({ name }) => name);
      if (waiting.length && Date.now() >= room.remindAt) {
        room.remindAt = Date.now() + REMIND_AFTER;
        this.log.say(`Not ready: ${waiting.join(' and ')}. To ready up: ${READY_BUTTON}.`);
      }
    }
  }

  #closeIdle() {
    for (const [guid, room] of this.rooms) {
      const limit = room.used ? this.config.emptyRoomSeconds : this.config.unusedRoomSeconds;
      if (!room.players.size && Date.now() - room.idleSince > limit * 1000) {
        this.close(guid);
      }
    }
  }
}
