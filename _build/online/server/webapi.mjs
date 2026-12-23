// PSN's Web API as Rock Band 4 uses it: sessions and invitations, plus the exchange of an
// authorization code for the account it belongs to (docs/SERVICES.md). Paths and fields follow
// shadNet's server, so either can be used. Anything else answers "not found", and is logged.
import { randomUUID } from 'node:crypto';
import { HttpError, serveHttp } from './http.mjs';

const OAUTH_SECONDS = 3600;
const REDIRECT_URI = 'orbis://games';
const Code = {
  NotFound: 2113549, InvalidBody: 2113920, NotPermitted: 2114560,
  Full: 2114561, NotOnline: 2114564, AlreadyJoined: 2114565,
};

const fail = (status, code, message, note) =>
  new HttpError(status, { error: { code, message } }, { reason: message, ...note });
const oauthError = (error) => new HttpError(error === 'invalid_client' ? 401 : 400, { error });

// multipart/mixed: each part's Content-Description and bytes.
function parseParts(contentType, body) {
  const boundary = /boundary="?([^";]+)"?/i.exec(contentType ?? '')?.[1];
  if (!boundary) {
    throw fail(400, Code.InvalidBody, 'Expected a multipart body');
  }
  const parts = new Map();
  const mark = Buffer.from(`--${boundary}`);
  for (let at = body.indexOf(mark); at >= 0;) {
    const next = body.indexOf(mark, at + mark.length);
    if (next < 0) {
      break;
    }
    const part = body.subarray(at + mark.length + 2, next - 2);
    const split = part.indexOf('\r\n\r\n');
    const name = /content-description:\s*(\S+)/i.exec(part.subarray(0, Math.max(split, 0)).toString('latin1'))?.[1];
    if (name) {
      parts.set(name, part.subarray(split + 4));
    }
    at = next;
  }
  return parts;
}

function parseJson(bytes) {
  try {
    const value = JSON.parse(bytes?.toString('utf8'));
    if (value && typeof value === 'object') {
      return value;
    }
  } catch {
    // answered below
  }
  throw fail(400, Code.InvalidBody, 'Malformed JSON');
}

// `admits(sessionId, account)`: whether the band session of a PSN session lets this account in.
export class WebApi {
  constructor({ db, log, config, identity, admits }) {
    Object.assign(this, { db, log, config, identity, admits });
    this.sessions = new Map();
    this.invitations = new Map();
    this.http = serveHttp({
      area: 'webapi', log, host: config.bind, port: config.webApiPort, maxBody: 1024 * 1024,
      handle: (request) => this.#handle(request),
    });
  }

  async listen() {
    this.port = await this.http.listen();
  }

  close() {
    return this.http.close();
  }

  #handle(request) {
    const { method, path } = request;
    if (path === '/2.0/oauth/token' && method === 'POST') {
      return this.#redeem(request);
    }
    if (path.startsWith('/2.0/oauth/token/') && method === 'GET') {
      return this.#tokenInfo(request, path.slice('/2.0/oauth/token/'.length));
    }

    const [version, area, id, ...rest] = path.split('/').filter(Boolean);
    const bearer = /^Bearer (.+)$/i.exec(request.headers.authorization ?? '')?.[1];
    const grant = this.db.findToken('webapi', bearer);
    if (!grant) {
      throw fail(401, 0x80920001, 'Invalid token');
    }
    const me = this.db.accountById(grant.accountId);
    if (version === 'v1' && area === 'sessions') {
      const result = this.#session(request, me, id, rest);
      if (result) {
        return result;
      }
    }
    if (version === 'v1' && area === 'users' && rest[0] === 'invitations' && this.#isMe(me, id)) {
      const result = this.#invitation(request, me, rest[1], rest[2]);
      if (result) {
        return result;
      }
    }
    throw fail(404, Code.NotFound, 'Not implemented by this server');
  }

  #isMe(me, id) {
    return id === 'me' || id === String(me.id) || id?.toLowerCase() === me.online_id.toLowerCase();
  }

  // Authorization codes, for the game's backend (api.mjs) only.

  #client(request) {
    const basic = /^Basic (.+)$/i.exec(request.headers.authorization ?? '')?.[1];
    const given = Buffer.from(basic ?? '', 'base64').toString('utf8');
    if (!request.fromThisPc || given !== `${this.config.clientId}:${this.config.clientSecret}`) {
      throw oauthError('invalid_client');
    }
    return this.config.clientId;
  }

  #redeem(request) {
    const clientId = this.#client(request);
    const form = new URLSearchParams(request.body.toString('utf8'));
    if (form.get('grant_type') !== 'authorization_code') {
      throw oauthError('unsupported_grant_type');
    }
    if (form.get('redirect_uri') !== REDIRECT_URI) {
      throw oauthError('redirect_uri_mismatch');
    }
    const grant = this.db.findToken('code', form.get('code'), { consume: true });
    const detail = grant && JSON.parse(grant.detail);
    if (!grant || detail.clientId !== clientId) {
      throw oauthError('invalid_grant');
    }
    return {
      json: {
        access_token: this.db.issueToken('oauth', grant.accountId, OAUTH_SECONDS, grant.detail),
        token_type: 'bearer', expires_in: OAUTH_SECONDS, scope: detail.scope,
      },
    };
  }

  #tokenInfo(request, token) {
    this.#client(request);
    const grant = this.db.findToken('oauth', token);
    if (!grant) {
      throw oauthError('invalid_token');
    }
    const account = this.db.accountById(grant.accountId);
    return {
      json: { user_id: String(account.id), online_id: account.online_id, ...JSON.parse(grant.detail) },
    };
  }

  // Sessions

  #session({ method, headers, body, query }, me, id, [section, member]) {
    if (!id) {
      return method === 'POST' ? this.#create(me, headers, body) : null;
    }
    const session = this.sessions.get(id);
    if (!session) {
      throw fail(404, Code.NotFound, 'Session not found');
    }
    const joined = session.members.some((m) => m.id === me.id);
    const invited = [...this.invitations.values()].some((i) => i.sessionId === id && i.to === me.id && !i.used);
    // Rock Band 4 makes all its sessions private, public lobbies too (40372240). Who may come in is a
    // setting of the band session.
    if (session.privacy === 'private' && !joined && !invited && !this.admits(id, me)) {
      throw fail(403, Code.NotPermitted, 'The session is private', { online_id: me.online_id, session: id });
    }
    if (!section && method === 'GET') {
      return {
        json: {
          sessionId: id, sessionName: session.name, sessionStatus: session.status, sessionType: session.type,
          sessionPrivacy: session.privacy, sessionMaxUser: session.maxUsers, sessionLockFlag: session.locked,
          availablePlatforms: session.platforms, sessionCreateTimestamp: session.createdAt,
          sessionCreator: { onlineId: session.owner.online_id, accountId: String(session.owner.id) },
          members: this.#members(session),
        },
      };
    }
    if (!section && method === 'PUT' && session.owner.id === me.id) {
      const change = parseJson(body);
      session.name = String(change.sessionName ?? session.name);
      session.status = String(change.sessionStatus ?? session.status);
      session.privacy = String(change.sessionPrivacy ?? session.privacy);
      session.locked = Boolean(change.sessionLockFlag ?? session.locked);
      return { status: 204 };
    }
    if (!section && method === 'DELETE' && session.owner.id === me.id) {
      this.sessions.delete(id);
      return { status: 204 };
    }
    if (section === 'members' && method === 'GET') {
      return { json: { members: this.#members(session) } };
    }
    if (section === 'members' && method === 'POST') {
      return this.#join(session, me, Number(query.get('index') ?? 0));
    }
    if (section === 'members' && method === 'DELETE' && this.#isMe(me, member)) {
      this.#leave(session, me);
      return { status: 204 };
    }
    if (section === 'invitations' && method === 'POST' && joined) {
      return this.#invite(session, me, headers, body);
    }
    if ((section === 'sessionData' || section === 'changeableSessionData') && method === 'GET') {
      return { body: session[section], type: 'application/octet-stream' };
    }
    if (section === 'changeableSessionData' && method === 'PUT' && joined) {
      session.changeableSessionData = Buffer.from(body);
      return { status: 204 };
    }
    return null;
  }

  #create(me, headers, body) {
    if (!this.identity.online.has(me.id)) {
      throw fail(403, Code.NotOnline, 'The current user is not online');
    }
    const parts = parseParts(headers['content-type'], body);
    const request = parseJson(parts.get('session-request'));
    const maxUsers = Number(request.sessionMaxUser);
    if (!(maxUsers > 0) || !['owner-bind', 'owner-migration'].includes(request.sessionType)) {
      throw fail(400, Code.InvalidBody, 'Invalid session-request');
    }
    const id = `001-${randomUUID()}`;
    const session = {
      id, owner: me, type: request.sessionType, maxUsers, createdAt: Date.now(),
      name: String(request.sessionName ?? ''), status: String(request.sessionStatus ?? ''),
      privacy: String(request.sessionPrivacy ?? 'public'), locked: Boolean(request.sessionLockFlag),
      platforms: Array.isArray(request.availablePlatforms) ? request.availablePlatforms.map(String) : [],
      sessionData: Buffer.from(parts.get('session-data') ?? ''),
      changeableSessionData: Buffer.from(parts.get('changeable-session-data') ?? ''),
      members: [],
    };
    this.#leaveIndex(me, Number(request.index ?? 0));
    session.members.push({ id: me.id, online_id: me.online_id, index: Number(request.index ?? 0) });
    this.sessions.set(id, session);
    return { json: { sessionId: id }, note: { online_id: me.online_id, session: id } };
  }

  #join(session, me, index) {
    if (!this.identity.online.has(me.id)) {
      throw fail(403, Code.NotOnline, 'The current user is not online');
    }
    const current = session.members.find((m) => m.id === me.id);
    if (current) {
      if (current.index !== index) {
        throw fail(403, Code.AlreadyJoined, 'Already joined at another index');
      }
      return { status: 204 };
    }
    if (session.members.length >= session.maxUsers) {
      throw fail(403, Code.Full, 'The session is full');
    }
    this.#leaveIndex(me, index);
    session.members.push({ id: me.id, online_id: me.online_id, index });
    for (const invitation of this.invitations.values()) {
      invitation.used ||= invitation.sessionId === session.id && invitation.to === me.id;
    }
    return { status: 204, note: { online_id: me.online_id, session: session.id } };
  }

  #leave(session, me) {
    session.members = session.members.filter((m) => m.id !== me.id);
    if (!session.members.length || (session.type === 'owner-bind' && session.owner.id === me.id)) {
      this.sessions.delete(session.id);
    } else if (session.owner.id === me.id) {
      session.owner = this.db.accountById(session.members[0].id);
    }
  }

  #leaveIndex(me, index) {
    for (const session of this.sessions.values()) {
      if (session.members.some((m) => m.id === me.id && m.index === index)) {
        this.#leave(session, me);
      }
    }
  }

  #members(session) {
    return session.members.map((m) => ({ onlineId: m.online_id, accountId: String(m.id), platform: 'PS4' }));
  }

  // Invitations. The game finds them by asking; pushing one to a running game is not implemented.

  #invite(session, me, headers, body) {
    const parts = parseParts(headers['content-type'], body);
    const request = parseJson(parts.get('invitation-request'));
    const names = Array.isArray(request.to) ? request.to.slice(0, 16) : [];
    const targets = names.map((name) => this.db.account(String(name)) ?? this.db.accountById(Number(name) || 0));
    if (!targets.length || targets.some((target) => !target)) {
      throw fail(400, Code.InvalidBody, 'Unknown recipient');
    }
    for (const target of targets) {
      const id = randomUUID();
      this.invitations.set(id, {
        id, sessionId: session.id, from: me, to: target.id, used: false, receivedAt: Date.now(),
        message: String(request.message ?? ''), data: Buffer.from(parts.get('invitation-data') ?? ''),
      });
    }
    return { status: 204, note: { online_id: me.online_id, session: session.id, recipients: targets.length } };
  }

  #invitation({ method, body }, me, id, section) {
    const view = (i) => ({
      invitationId: i.id, usedFlag: i.used, message: i.message, receivedDate: new Date(i.receivedAt).toISOString(),
      fromUser: { onlineId: i.from.online_id, accountId: String(i.from.id) }, session: { sessionId: i.sessionId },
    });
    if (!id) {
      const mine = [...this.invitations.values()].filter((i) => i.to === me.id && this.sessions.has(i.sessionId));
      return method === 'GET'
        ? { json: { invitations: mine.map(view), start: 0, size: mine.length, totalResults: mine.length } } : null;
    }
    const invitation = this.invitations.get(id);
    if (!invitation || invitation.to !== me.id) {
      throw fail(404, Code.NotFound, 'Invitation not found');
    }
    if (section === 'invitationData' && method === 'GET') {
      return { body: invitation.data, type: 'application/octet-stream' };
    }
    if (!section && method === 'GET') {
      return { json: view(invitation) };
    }
    if (!section && method === 'PUT') {
      invitation.used = Boolean(parseJson(body).usedFlag);
      return { status: 204 };
    }
    return null;
  }
}
