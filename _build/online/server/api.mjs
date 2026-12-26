// Harmonix's web service for Rock Band 4 ("dingo"), the part that is understood (docs/PROTOCOL.md).
//
//     POST /1/<platform>/<endpoint>/      params=<URL-encoded JSON>
//     {"result": 1, "response": {...}, "version": 1, "env": "rb4pc"}
//
// The game refuses a sign-in whose `version` is not 1.
// `result` 1 is success. An endpoint that is not implemented answers with a failure, never with an
// invented success, and its parameter names are logged: that is how the next ones get traced.
import { randomUUID } from 'node:crypto';
import { existsSync, readFileSync } from 'node:fs';
import { HOST } from './config.mjs';
import { serveHttp } from './http.mjs';

const Result = { Success: 1, Failed: -1, SignInAgain: -3 }; // -3: the game signs in again and retries
const VERSION = 1;
const SESSION_SECONDS = 12 * 3600;
// The game refreshes its session when this has passed, which must be before the session ends here.
const REFRESH_SECONDS = SESSION_SECONDS - 3600;
const MAX_PLAYERS = 4;
const PAGE_SIZE = 50;
const SETTINGS = [
  'session_privacy', 'objective', 'setlist_type', 'setlist_order', 'setlist_length', 'song_picks', 'min_skill',
  'min_shared_dlc',
];
const REDIRECT_URI = 'orbis://games';

// What a player can choose when creating a session: only what this server acts on.
const Privacy = { Public: 0, FriendsOnly: 1, CrewOnly: 2, FriendsAndCrew: 3, InviteOnly: 4 };
const choice = (value, title, description) => ({ value, title, long_title: title, description, threshold: 0 });
const SETTINGS_INFO = [{
  setting_name: 'session_privacy',
  title: 'Privacy',
  description: 'Who can find this session',
  has_threshold: false,
  values: [
    choice(Privacy.Public, 'Public', 'Anyone on this server'),
    choice(Privacy.InviteOnly, 'Invite only', 'Only players you invite'),
  ],
}, {
  // Without these six the game shows their rows without a text. They offer what this server does, and nothing
  // else: it does not act on a choice here. A value of 0 is what the game sends unless the player chooses.
  setting_name: 'objective',
  title: 'Objective',
  description: 'What the band plays for',
  has_threshold: false,
  values: [choice(0, 'Just play', 'Play songs together')],
}, {
  setting_name: 'setlist_type',
  title: 'Who picks',
  description: 'Who picks the songs',
  has_threshold: false,
  values: [choice(0, 'Everyone', 'Every player picks a song')],
}, {
  setting_name: 'setlist_order',
  title: 'Song order',
  description: 'The order in which the songs are played',
  has_threshold: false,
  values: [choice(0, 'As picked', 'In the order in which they were picked')],
}, {
  setting_name: 'setlist_length',
  title: 'Setlist length',
  description: 'How many songs are in a setlist',
  has_threshold: false,
  values: [choice(0, 'One each', 'One song for each player')],
}, {
  setting_name: 'gameplay_mods', // the row with the checkbox. The games act on it themselves
  title: 'Modifiers',
  description: 'Changes to how songs are played',
  has_threshold: false,
  values: [choice(0, 'No fail', 'Nobody can fail a song')],
}, {
  setting_name: 'song_picks',
  title: 'Songs',
  description: 'Which songs can be picked',
  has_threshold: false,
  values: [choice(0, 'Shared songs', 'Songs that every player has')],
}, {
  // The game joins a listed session only if it finds that session's values of the next two here.
  setting_name: 'min_skill',
  title: 'Skill',
  description: 'The skill a player needs to join',
  has_threshold: false,
  values: [choice(0, 'Any', 'Players of any skill')],
}, {
  setting_name: 'min_shared_dlc',
  title: 'Shared songs',
  description: 'How many songs a player must have in common to join',
  has_threshold: false,
  values: [choice(0, 'Any', 'Any number of songs')],
}];
// A session's settings as the lists show them: a value that is not offered above becomes the first that is.
const listedSettings = (settings) => ({
  ...settings,
  ...Object.fromEntries(['min_skill', 'min_shared_dlc'].map((name) => {
    const { values } = SETTINGS_INFO.find((s) => s.setting_name === name);
    return [name, (values.find((v) => v.value === settings[name]) ?? values[0]).value];
  })),
});

// The messages of the pause menu. The numbers go from game to game over the game server.
const MESSAGES = {
  Hello: ['Hi everyone!', 'Ready when you are', 'Give me a moment', 'Thanks for playing', 'Last one for me'],
  Cheers: ['Nice one!', 'Great solo!', 'What a band!', 'So close!', 'You saved us!'],
  Songs: ['Great pick!', 'I love this song', 'One more time?', 'Something harder?', 'Something easier?'],
  Band: ['Use overdrive!', 'Save me!', 'I need a break', 'My mistake', 'Swap instruments?'],
};
const message = (id, parent_id, text) => ({ id, parent_id, text, long_text: text, action_id: 0 });
const EMOTE_INFO = {
  categories: Object.keys(MESSAGES).map((name, i) => message(i + 1, -1, name)),
  messages: Object.values(MESSAGES).flatMap((texts, i) =>
    texts.map((text, j) => message((i + 1) * 100 + j, i + 1, text))),
};

const success = (response = {}, note = {}) => ({ result: Result.Success, response, note });
const failure = (reason, result = Result.Failed) => ({ result, response: {}, note: { reason } });

const isPublic = (session) => session.settings.session_privacy === Privacy.Public;
const isMember = (session, accountId) => [...session.room.members.values()].some((m) => m.account === String(accountId));

const whole = (value, otherwise) => (Number.isInteger(value) ? value : otherwise);
const readSettings = (params, otherwise = {}) =>
  Object.fromEntries(SETTINGS.map((name) => [name, whole(params[name], otherwise[name] ?? 0)]));

export class Api {
  constructor({ db, log, config, somp, identity }) {
    Object.assign(this, { db, log, config, somp, identity });
    this.sessions = new Map(); // session guid -> band session
    somp.onClosed = (guid) => this.#closed(guid);
    this.endpoints = new Map([
      ['auth/authenticate_by_auth_code', { open: true, run: (p) => this.#authenticate(p) }],
      ['auth/refresh_auth', { open: true, run: (p) => this.#refresh(p) }],
      ['somp/somp_hub', { run: (p, me) => this.#hub(me) }],
      ['somp/browse_sessions', { run: (p, me) => this.#browse(p, me) }],
      ['somp/get_settings_info', { run: () => success({ settings: SETTINGS_INFO }) }],
      ['somp/get_emote_info', { run: () => success(EMOTE_INFO) }],
      ['somp/create_session', { run: (p, me) => this.#createSession(p, me) }],
      ['somp/join_by_session', { run: (p) => this.#joinBySession(p) }],
      ['somp/quick_join', { run: (p, me) => this.#quickJoin(p, me) }],
      ['somp/update_session', { run: (p, me) => this.#updateSession(p, me) }],
      ['somp/get_eligible_invitee_count', { run: (p, me) => this.#countInvitees(me) }],
      ['somp/find_players_to_invite', { run: (p, me) => this.#findInvitees(p, me) }],
      ['somp/invite_players', { run: (p, me) => this.#invite(p, me) }],
      ['somp/cancel_invites', { run: (p, me) => this.#cancelInvites(p, me) }],
      ['somp/get_invite_status', { run: (p, me) => this.#inviteStatus(me) }],
      // The songs that a player has. Nothing here uses them, but the game makes the whole list again and sends it every
      // 10 seconds until it is taken, and stands still for a third of a second each time.
      ['leaderboards/player/update_songs', { run: () => success() }],
    ]);
    this.http = serveHttp({
      area: 'api', log, host: config.bind, port: config.apiPort, maxBody: 4 * 1024 * 1024,
      handle: (request) => this.#handle(request),
    });
  }

  async listen() {
    this.port = await this.http.listen();
  }

  close() {
    return this.http.close();
  }

  // A player who joins through Steam brings their own name and password (client/join-steam.ps1). steam_host lets
  // in only Steam friends of whoever hosts, so the account is made here, as a friend of the host's. A name from before
  // with another password (their game installed again, an old invitation) is theirs too, unless it is the host's own or
  // is playing now: among friends, a name to keep matters more than who had it first.
  async #join(body) {
    let wanted = null;
    try {
      wanted = JSON.parse(body.toString('utf8'));
    } catch { /* said below */ }
    const { online_id: name, password } = wanted ?? {};
    if (typeof name !== 'string' || typeof password !== 'string' || password.length < 16 || password.length > 100) {
      return { status: 400, json: {} };
    }
    const host = existsSync(HOST) && this.db.account(readFileSync(HOST, 'utf8').trim());
    let account = this.db.account(name);
    const known = Boolean(account);
    if (known && !await this.db.checkPassword(name, password)) {
      if (account.id === host?.id || this.identity.isOnline(account.id)) {
        return { json: { result: 'taken' }, note: { online_id: name } };
      }
      await this.db.setPassword(account.id, password);
    } else if (!known) {
      const made = await this.db.createAccount(name, password);
      if (made.error) {
        return { json: { result: made.error }, note: { reason: made.error } };
      }
      account = made.account;
    }
    if (host && host.id !== account.id) {
      this.db.addFriend(host.id, account.id);
      this.db.addFriend(account.id, host.id);
    }
    return { json: { result: 'ok' }, note: { online_id: name, made: !known } };
  }

  async #handle({ method, path, body, fromSteam }) {
    if (method === 'POST' && path === '/rb4pc/join' && fromSteam) {
      return this.#join(body);
    }
    const match = /^\/1\/([a-z0-9]{1,8})\/(.+?)\/?$/.exec(path);
    if (!match || method !== 'POST') {
      return { status: 404, json: {} };
    }
    const endpoint = match[2];
    let params;
    try {
      params = JSON.parse(new URLSearchParams(body.toString('utf8')).get('params'));
    } catch {
      params = null;
    }
    if (!params || typeof params !== 'object') {
      return { status: 400, json: {}, note: { reason: 'no readable params' } };
    }

    const known = this.endpoints.get(endpoint);
    let me = null;
    let answer;
    if (!known?.open) {
      const grant = this.db.findToken('api', params['hmx.sid'] ?? params.hmx?.sid);
      me = grant && this.db.accountById(grant.accountId);
    }
    if (!known?.open && !me) {
      answer = failure('not signed in', Result.SignInAgain);
    } else if (!known) {
      answer = failure('not implemented');
      answer.note.parameters = Object.entries(params).map(([name, value]) => `${name}: ${typeof value}`);
    } else {
      answer = await known.run(params, me);
    }
    return {
      json: { result: answer.result, response: answer.response, version: VERSION, env: 'rb4pc' },
      note: { online_id: me?.online_id, result: answer.result, ...answer.note },
    };
  }

  #session(accountId) {
    return this.db.issueToken('api', accountId, SESSION_SECONDS);
  }

  // The code goes back to whoever issued it, over HTTP: this service's identity module, or a
  // self-hosted shadNet (config.oauthUrl).
  async #authenticate({ auth_code: code }) {
    if (typeof code !== 'string' || !code) {
      return failure('no authorization code');
    }
    const { oauthUrl, clientId, clientSecret } = this.config;
    const authorization = `Basic ${Buffer.from(`${clientId}:${clientSecret}`).toString('base64')}`;
    const ask = async (path, options = {}) => {
      const response = await fetch(`${oauthUrl}${path}`, {
        ...options, headers: { authorization, ...options.headers }, signal: AbortSignal.timeout(10_000),
      });
      return response.ok ? response.json() : null;
    };
    let token;
    let info;
    try {
      token = await ask('/2.0/oauth/token', {
        method: 'POST',
        headers: { 'content-type': 'application/x-www-form-urlencoded' },
        body: new URLSearchParams({ grant_type: 'authorization_code', code, redirect_uri: REDIRECT_URI }).toString(),
      });
      info = token && (await ask(`/2.0/oauth/token/${encodeURIComponent(token.access_token)}`));
    } catch {
      return failure('the identity service did not answer');
    }
    const account = info && this.db.account(info.online_id);
    if (!account) {
      return failure('authorization code refused');
    }
    return success({ session_id: this.#session(account.id), seconds_until_expiration: REFRESH_SECONDS },
      { online_id: account.online_id });
  }

  // The same session for longer: the game goes on using the ID it has.
  #refresh({ session_id: sid }) {
    return this.db.extendToken('api', sid, SESSION_SECONDS)
      ? success({ seconds_until_expiration: REFRESH_SECONDS })
      : failure('unknown session', Result.SignInAgain);
  }

  // The online menu.
  #hub(me) {
    const invited = (session) => session.invites.has(me.id);
    const sessions = this.#joinable(me).sort((a, b) => invited(b) - invited(a)).map((s) => this.#listed(s, me));
    return success({ instrument_skill: { 0: 0, 1: 0, 2: 0, 3: 0 }, sessions }, { sessions: sessions.length });
  }

  // The list has two pages: public sessions, and the others that this player may join.
  #browse(params, me) {
    const joinable = this.#joinable(me);
    const hidden = joinable.filter((s) => !isPublic(s));
    const sessions = whole(params.session_privacy, 0) === 0 ? joinable.filter(isPublic) : hidden;
    return success({
      num_pages: 1,
      total_entries: sessions.length,
      page_size: PAGE_SIZE,
      private_session_count: hidden.length,
      sessions: sessions.slice(0, PAGE_SIZE).map((s) => this.#listed(s, me)),
    }, { sessions: sessions.length, asked: { privacy: whole(params.session_privacy, null), page: whole(params.page, null) } });
  }

  // The sessions that this player can join now: someone is in them, there is a place, and they may.
  #joinable(me) {
    return [...this.sessions.values()].filter((session) => {
      const { members } = session.room;
      return members.size > 0 && members.size < MAX_PLAYERS && !isMember(session, me.id) && this.#mayJoin(session, me);
    });
  }

  // One session of a list. The game stops when a value has another type than here (40347280 and
  // 40347c70), so a text is always a text and a number a whole one. It leaves the session out, without a
  // word, when one of these is missing or when the name is empty. The name on screen is the last there is
  // of leader_name, invitor_username and invitee_username; has_accepted would replace in_progress.
  #listed({ platformGuid, settings, song, stage, opened, room, invites }, me) {
    const members = [...room.members.values()];
    const invitor = invites.get(me.id);
    return {
      platform_session_guid: platformGuid,
      leader_name: members[0].name,
      ...(invitor && { invitor_username: invitor }),
      in_progress: stage !== 0,
      has_invite: Boolean(invitor),
      has_friends: members.some((m) => this.#areFriends(me, m)),
      has_clanmates: false,
      current_shared_dlc: 0,
      band_state: stage,
      current_song_name: song.name,
      current_song_artist: song.artist,
      status_icon_url: '',
      objective_icon_url: '',
      ...listedSettings(settings),
      gameplay_mods: [],
      duration: Math.floor((Date.now() - opened) / 1000),
      players: members.map((m, index) => ({
        name: m.name,
        platform_uid: m.account,
        slot: m.slot,
        is_leader: index === 0,
        is_friend: this.#areFriends(me, m),
        is_clanmate: false,
      })),
    };
  }

  #areFriends(me, member) {
    return this.db.areFriends(me.id, Number(member.account));
  }

  // Band sessions: each is a room of the game server.

  async #createSession(params, me) {
    const platformGuid = params.platform_session_guid;
    if (typeof platformGuid !== 'string' || !platformGuid || platformGuid.length > 128) {
      return failure('no platform_session_guid');
    }
    if (this.#byPlatformGuid(platformGuid)) {
      return failure('the platform session already has a band session');
    }
    const settings = readSettings(params);
    const guid = randomUUID();
    let room;
    try {
      room = await this.somp.open(guid);
    } catch (error) {
      return failure(error.message);
    }
    const session = {
      guid, platformGuid, settings, owner: me.id, room, opened: Date.now(), stage: 0, song: { name: '', artist: '' },
      invites: new Map(), // account id -> who invited them
    };
    this.sessions.set(guid, session);
    this.db.addSompSession(guid, platformGuid, me.id, settings);
    return this.#address(session);
  }

  #byPlatformGuid(platformGuid) {
    return [...this.sessions.values()].find((s) => s.platformGuid === platformGuid);
  }

  admits(platformGuid, me) {
    const session = this.#byPlatformGuid(platformGuid);
    return Boolean(session) && this.#mayJoin(session, me);
  }

  // Whether the player was invited, or may join without that, as the session's leader chose.
  #mayJoin({ settings, room, invites }, me) {
    if (invites.has(me.id)) {
      return true;
    }
    const [leader] = room.members.values();
    switch (settings.session_privacy) {
      case Privacy.Public:
        return true;
      case Privacy.FriendsOnly:
      case Privacy.FriendsAndCrew:
        return Boolean(leader) && this.#areFriends(me, leader);
      default:
        return false;
    }
  }

  #joinBySession({ platform_session_guid: platformGuid }) {
    const session = this.#byPlatformGuid(platformGuid);
    if (!session) {
      return failure('no such session');
    }
    return session.room.members.size >= MAX_PLAYERS ? failure('full') : this.#address(session);
  }

  // The answer names the PSN session: the game joins that, then asks for the address (join_by_session).
  #quickJoin(params, me) {
    // A setting that is not asked for, or that the session's leader left open, does not matter.
    const session = this.#joinable(me).filter(isPublic).find((s) => SETTINGS.every((name) =>
      [undefined, null, -1].includes(params[name]) || s.settings[name] === -1 || s.settings[name] === Number(params[name])));
    return session
      ? success({ platform_session_guid: session.platformGuid }, { session: session.guid })
      : failure('no matching session');
  }

  // Invitations: from someone in a session, to a player of this server. They are in the invited player's
  // online menu, and last as long as the session.

  // Friends, and everyone else who is signed in now.
  #invitees(me) {
    const session = this.#sessionOf(me);
    const { friends } = this.db.relations(me.id);
    const known = new Set(friends.map((f) => f.id));
    const others = [...this.identity.online.keys()].filter((id) => id !== me.id && !known.has(id))
      .map((id) => this.db.accountById(id));
    return [...friends, ...others].filter((p) => p && !(session && isMember(session, p.id)))
      .map((p) => ({ ...p, friend: known.has(p.id), online: this.identity.isOnline(p.id) }))
      .sort((a, b) => b.online - a.online || a.online_id.localeCompare(b.online_id));
  }

  #countInvitees(me) {
    const players = this.#invitees(me);
    return success({ online_cnt: players.filter((p) => p.online).length, total_cnt: players.length },
      { players: players.length });
  }

  #findInvitees({ player_type: type, search, page, pagesize }, me) {
    const wanted = typeof search === 'string' ? search.trim().toLowerCase() : '';
    const found = this.#invitees(me).filter((p) =>
      (type === 'all' || (type === 'friends' && p.friend)) && p.online_id.toLowerCase().includes(wanted));
    const size = Math.min(Math.max(whole(pagesize, PAGE_SIZE), 1), PAGE_SIZE);
    const pages = Math.max(Math.ceil(found.length / size), 1);
    const at = Math.min(Math.max(whole(page, 1), 1), pages);
    const invites = this.#sessionOf(me)?.invites;
    return success({
      current_page: at,
      num_pages: pages,
      total_entries: found.length,
      players: found.slice((at - 1) * size, at * size).map((p) => ({
        player_name: p.online_id,
        platform_uid: String(p.id),
        source: p.friend ? 'friend' : 'server', // the game has a text for a friend, and none for the other
        online: p.online,
        // Not known here before the player is in a session.
        num_songs: 0,
        songs_in_common: 0,
        skill: 0,
        favorite_instrument: 0,
        already_invited: Boolean(invites?.has(p.id)),
      })),
    }, { players: found.length });
  }

  // The accounts that `players` names, or null if one of them does not exist.
  #named(players) {
    const accounts = Array.isArray(players) && players.length <= PAGE_SIZE
      ? players.map((p) => this.db.account(String(p)) ?? this.db.accountById(Number(p) || 0)) : [];
    return accounts.length && accounts.every(Boolean) ? accounts : null;
  }

  #invite({ players }, me) {
    const session = this.#sessionOf(me);
    if (!session) {
      return failure('not in a session');
    }
    const accounts = this.#named(players);
    if (!accounts) {
      return failure('unknown player');
    }
    const invited = accounts.filter((a) => !isMember(session, a.id));
    if (!invited.length) {
      return failure('already in the session');
    }
    for (const { id, online_id: name } of invited) {
      session.invites.set(id, me.online_id);
      this.log.say(this.identity.isOnline(id)
        ? `${me.online_id} invited ${name}. ${name} finds the invitation in the online menu.`
        : `${me.online_id} invited ${name}, who is not signed in now.`);
    }
    return success({}, { session: session.guid, invited: invited.map((a) => a.online_id) });
  }

  #cancelInvites({ players }, me) {
    const session = this.#sessionOf(me);
    const cancelled = (session && this.#named(players)?.filter((a) => session.invites.delete(a.id))) ?? [];
    return cancelled.length
      ? success({}, { session: session.guid, cancelled: cancelled.map((a) => a.online_id) })
      : failure('no such invitation');
  }

  // Who was invited to the player's session, and who of them came. The answer is the list itself.
  #inviteStatus(me) {
    const session = this.#sessionOf(me);
    return success([...(session?.invites ?? [])].map(([id]) => ({
      platform_session_guid: session.platformGuid,
      invitee_username: this.db.accountById(id).online_id,
      has_invite: true,
      has_accepted: isMember(session, id),
    })), { invited: session?.invites.size ?? 0 });
  }

  #sessionOf(me) {
    return [...this.sessions.values()].find((s) => isMember(s, me.id));
  }

  // What the leader's game says about its session, for the lists.
  #updateSession(params, me) {
    const session = this.sessions.get(params.session_guid);
    if (!session) {
      return failure('no such session');
    }
    const [leader] = session.room.members.values();
    if (leader?.account !== String(me.id)) {
      return failure('not the leader');
    }
    session.settings = { ...session.settings, ...readSettings(params, session.settings) };
    session.stage = whole(params.band_state, session.stage);
    session.song = { name: String(params.current_song_name ?? ''), artist: String(params.current_song_artist ?? '') };
    return success({}, { session: session.guid });
  }

  #address(session) {
    return success({
      session_guid: session.guid,
      instance_ip: this.config.publicAddress,
      instance_port: session.room.port,
      instance_public_key: session.room.publicKey,
    }, { session: session.guid, port: session.room.port });
  }

  #closed(guid) {
    if (this.sessions.delete(guid)) {
      this.db.closeSompSession(guid);
    }
  }
}
