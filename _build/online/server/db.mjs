// The database (SQLite, built into Node). Secrets are stored as hashes only.
import { mkdirSync } from 'node:fs';
import { dirname } from 'node:path';
import { createHash, randomBytes, scrypt, timingSafeEqual } from 'node:crypto';
import { promisify } from 'node:util';
import { DatabaseSync } from 'node:sqlite';

const derive = promisify(scrypt);
const ONLINE_ID = /^[A-Za-z][A-Za-z0-9_-]{2,15}$/; // PSN's own rule: the game has 16 bytes for it

const SCHEMA = `
CREATE TABLE IF NOT EXISTS account (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  online_id TEXT NOT NULL UNIQUE COLLATE NOCASE,
  password_hash BLOB NOT NULL,
  password_salt BLOB NOT NULL,
  created_at INTEGER NOT NULL,
  last_login INTEGER
);
-- Other identities of an account, for example ('steam', SteamID64).
CREATE TABLE IF NOT EXISTS identity (
  provider TEXT NOT NULL,
  subject TEXT NOT NULL,
  account_id INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  linked_at INTEGER NOT NULL,
  PRIMARY KEY (provider, subject),
  UNIQUE (provider, account_id)
);
-- One row for each direction: friends when both exist, a request when only one does.
CREATE TABLE IF NOT EXISTS friendship (
  from_id INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  to_id INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  PRIMARY KEY (from_id, to_id)
);
-- Every kind of token: 'webapi', 'code', 'oauth', 'api'.
CREATE TABLE IF NOT EXISTS token (
  hash BLOB PRIMARY KEY,
  kind TEXT NOT NULL,
  account_id INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
  detail TEXT,
  expires_at INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS somp_session (
  guid TEXT PRIMARY KEY,
  platform_session_guid TEXT NOT NULL UNIQUE,
  owner_id INTEGER NOT NULL REFERENCES account(id),
  settings TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  closed_at INTEGER
);
`;

const hash = (token) => createHash('sha256').update(token).digest();

export class Database {
  constructor(path) {
    if (path !== ':memory:') {
      mkdirSync(dirname(path), { recursive: true });
    }
    this.db = new DatabaseSync(path);
    this.db.exec('PRAGMA journal_mode = WAL; PRAGMA foreign_keys = ON;');
    this.db.exec(SCHEMA);
    this.statements = new Map();
  }

  close() {
    this.db.close();
  }

  #sql(text) {
    let statement = this.statements.get(text);
    if (!statement) {
      statement = this.db.prepare(text);
      this.statements.set(text, statement);
    }
    return statement;
  }

  // Accounts

  async createAccount(onlineId, password) {
    if (!ONLINE_ID.test(onlineId)) {
      return { error: 'invalid-name' };
    }
    if (password.length < 8) {
      return { error: 'weak-password' };
    }
    if (this.account(onlineId)) {
      return { error: 'exists' };
    }
    const salt = randomBytes(16);
    const key = await derive(password, salt, 32);
    const result = this.#sql(
      'INSERT OR IGNORE INTO account (online_id, password_hash, password_salt, created_at) VALUES (?, ?, ?, ?)',
    ).run(onlineId, key, salt, Date.now());
    return result.changes ? { account: this.account(onlineId) } : { error: 'exists' };
  }

  async setPassword(id, password) {
    const salt = randomBytes(16);
    this.#sql('UPDATE account SET password_hash = ?, password_salt = ? WHERE id = ?').run(await derive(password, salt, 32), salt, id);
  }

  // False when the name is taken or not a name.
  renameAccount(from, to) {
    return ONLINE_ID.test(to) && this.#sql('UPDATE OR IGNORE account SET online_id = ? WHERE online_id = ?').run(to, from).changes === 1;
  }

  account(onlineId) {
    return this.#sql('SELECT id, online_id, last_login FROM account WHERE online_id = ?').get(onlineId);
  }

  accountById(id) {
    return this.#sql('SELECT id, online_id, last_login FROM account WHERE id = ?').get(id);
  }

  async checkPassword(onlineId, password) {
    const row = this.#sql('SELECT id, password_hash, password_salt FROM account WHERE online_id = ?').get(onlineId);
    // The same work for an unknown account, so the time taken does not tell them apart.
    const key = await derive(password, row ? row.password_salt : Buffer.alloc(16), 32);
    if (!row || !timingSafeEqual(key, Buffer.from(row.password_hash))) {
      return null;
    }
    this.#sql('UPDATE account SET last_login = ? WHERE id = ?').run(Date.now(), row.id);
    return this.accountById(row.id);
  }

  linkIdentity(accountId, provider, subject) {
    return this.#sql('INSERT OR IGNORE INTO identity VALUES (?, ?, ?, ?)')
      .run(provider, subject, accountId, Date.now()).changes === 1;
  }

  accountByIdentity(provider, subject) {
    const row = this.#sql('SELECT account_id FROM identity WHERE provider = ? AND subject = ?').get(provider, subject);
    return row && this.accountById(row.account_id);
  }

  // Friends

  addFriend(from, to) {
    this.#sql('INSERT OR IGNORE INTO friendship VALUES (?, ?)').run(from, to);
    return Boolean(this.#sql('SELECT 1 FROM friendship WHERE from_id = ? AND to_id = ?').get(to, from));
  }

  areFriends(a, b) {
    return this.#sql('SELECT COUNT(*) AS n FROM friendship WHERE (from_id = ? AND to_id = ?) OR (from_id = ? AND to_id = ?)')
      .get(a, b, b, a).n === 2;
  }

  removeFriend(a, b) {
    return this.#sql('DELETE FROM friendship WHERE (from_id = ? AND to_id = ?) OR (from_id = ? AND to_id = ?)')
      .run(a, b, b, a).changes > 0;
  }

  relations(id) {
    const sent = this.#sql(
      'SELECT a.id, a.online_id FROM friendship f JOIN account a ON a.id = f.to_id WHERE f.from_id = ?').all(id);
    const received = this.#sql(
      'SELECT a.id, a.online_id FROM friendship f JOIN account a ON a.id = f.from_id WHERE f.to_id = ?').all(id);
    const both = new Set(received.map((r) => r.id));
    const friends = sent.filter((r) => both.has(r.id));
    const ids = new Set(friends.map((r) => r.id));
    return {
      friends,
      sent: sent.filter((r) => !ids.has(r.id)),
      received: received.filter((r) => !ids.has(r.id)),
    };
  }

  // Tokens

  issueToken(kind, accountId, seconds, detail = null, text = randomBytes(24).toString('base64url')) {
    this.#sql('DELETE FROM token WHERE expires_at < ?').run(Date.now());
    this.#sql('INSERT INTO token VALUES (?, ?, ?, ?, ?)')
      .run(hash(text), kind, accountId, detail, Date.now() + seconds * 1000);
    return text;
  }

  // The token's account and detail, or null. `consume` makes it single use.
  findToken(kind, text, { consume = false } = {}) {
    if (!text) {
      return null;
    }
    const row = this.#sql('SELECT account_id, detail, expires_at FROM token WHERE hash = ? AND kind = ?')
      .get(hash(text), kind);
    if (!row) {
      return null;
    }
    if (consume) {
      this.#sql('DELETE FROM token WHERE hash = ?').run(hash(text));
    }
    return row.expires_at < Date.now() ? null : { accountId: row.account_id, detail: row.detail };
  }

  // Moves a valid token's end. False when there is no such token.
  extendToken(kind, text, seconds) {
    return Boolean(text) && this.#sql('UPDATE token SET expires_at = ? WHERE hash = ? AND kind = ? AND expires_at >= ?')
      .run(Date.now() + seconds * 1000, hash(text), kind, Date.now()).changes === 1;
  }

  // Band sessions

  addSompSession(guid, platformGuid, ownerId, settings) {
    this.#sql('INSERT INTO somp_session VALUES (?, ?, ?, ?, ?, NULL)')
      .run(guid, platformGuid, ownerId, JSON.stringify(settings), Date.now());
  }

  closeSompSession(guid) {
    this.#sql('UPDATE somp_session SET closed_at = ? WHERE guid = ? AND closed_at IS NULL').run(Date.now(), guid);
  }
}
