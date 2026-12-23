// Sign-in: the part of shadNet's protocol the emulator uses for an account (docs/SERVICES.md).
// A self-hosted shadNet can take this module's place. What is not here answers "unsupported".
import { createServer } from 'node:net';
import { randomInt } from 'node:crypto';
import { isThisPc } from './network.mjs';
import { decode, encode, text } from './proto.mjs';

const HEADER = 15;
const MAX_PACKET = 64 * 1024;
const PROTOCOL_VERSION = 1;
const CODE_SECONDS = 300;
const TOKEN_SECONDS = 24 * 3600;
const MAX_FAILURES = 5;
const FAILURE_WINDOW = 60_000;

const Packet = { Request: 0, Reply: 1, Notification: 2, ServerInfo: 3 };
const Command = {
  Login: 0, Terminate: 1, Create: 2, AddFriend: 8, RemoveFriend: 9, GetServerFeatures: 12,
  SetClientVersion: 13, GetToken: 39, SetAppearOffline: 40, LookupOnlineId: 41,
  GetAuthorizationCode: 42,
};
const Notification = { FriendQuery: 5, FriendNew: 6, FriendLost: 7, FriendStatus: 8 };
const ErrorType = {
  None: 0, Malformed: 1, Invalid: 2, InvalidInput: 3, TooSoon: 4, LoginError: 5, AlreadyLoggedIn: 6,
  InvalidUsername: 7, InvalidPassword: 8, CreationError: 10, ExistingUsername: 11,
  Unauthorized: 23, NotFound: 26, AlreadyFriend: 28, Unsupported: 33,
};
const CODE_ALPHABET = 'ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnpqrstuvwxyz23456789';

const commandName = (id) => Object.keys(Command).find((name) => Command[name] === id) ?? `#${id}`;

function packet(type, command, id, payload) {
  const header = Buffer.alloc(HEADER);
  header.writeUInt8(type, 0);
  header.writeUInt16LE(command, 1);
  header.writeUInt32LE(HEADER + payload.length, 3);
  header.writeBigUInt64LE(id, 7);
  return Buffer.concat([header, payload]);
}

function blob(fields) {
  const body = encode(fields);
  const size = Buffer.alloc(4);
  size.writeUInt32LE(body.length);
  return Buffer.concat([size, body]);
}

export class IdentityServer {
  constructor({ db, log, config }) {
    Object.assign(this, { db, log, config });
    this.online = new Map(); // account id -> client
    this.sockets = new Set();
    this.failures = new Map(); // address -> times of failed sign-ins
    this.server = createServer((socket) => this.#accept(socket));
  }

  listen() {
    return new Promise((resolve, reject) => {
      this.server.once('error', reject);
      this.server.listen(this.config.identityPort, this.config.bind, () => {
        this.port = this.server.address().port;
        resolve();
      });
    });
  }

  close() {
    this.sockets.forEach((socket) => socket.destroy());
    return new Promise((resolve) => this.server.close(resolve));
  }

  isOnline(accountId) {
    const client = this.online.get(accountId);
    return Boolean(client && !client.appearOffline);
  }

  #accept(socket) {
    const client = { socket, account: null, appearOffline: false, address: socket.remoteAddress };
    if (!isThisPc(socket)) {
      this.log('identity', 'reached', { address: client.address });
    }
    let buffered = Buffer.alloc(0);
    let queue = Promise.resolve();
    this.sockets.add(socket);
    socket.setNoDelay(true);
    const version = Buffer.alloc(4);
    version.writeUInt32LE(PROTOCOL_VERSION);
    socket.write(packet(Packet.ServerInfo, 0, 0n, version));

    socket.on('data', (data) => {
      buffered = Buffer.concat([buffered, data]);
      while (buffered.length >= HEADER) {
        const size = buffered.readUInt32LE(3);
        if (buffered[0] !== Packet.Request || size < HEADER || size > MAX_PACKET) {
          this.log('identity', 'bad_packet', { address: client.address, size });
          socket.destroy();
          return;
        }
        if (buffered.length < size) {
          return;
        }
        const request = buffered.subarray(0, size);
        buffered = buffered.subarray(size);
        queue = queue.then(() => this.#request(client, request)).catch((error) => {
          this.log('identity', 'error', { message: error.message });
          socket.destroy();
        });
      }
    });
    socket.on('error', () => {});
    socket.on('close', () => {
      this.sockets.delete(socket);
      if (client.account && this.online.get(client.account.id) === client) {
        this.online.delete(client.account.id);
        this.log('identity', 'signed_out', { online_id: client.account.online_id });
        this.log.say(`${client.account.online_id} signed out.`);
        this.#tellFriends(client.account, false);
      }
    });
  }

  async #request(client, request) {
    const started = performance.now();
    const command = request.readUInt16LE(1);
    const id = request.readBigUInt64LE(7);
    let error;
    let reply = Buffer.alloc(0);
    try {
      const payload = request.subarray(HEADER);
      const body = payload.length >= 4 ? payload.subarray(4, 4 + payload.readUInt32LE(0)) : payload;
      const result = await this.#run(client, command, decode(body));
      error = result.error ?? ErrorType.None;
      reply = result.fields ? blob(result.fields) : reply;
    } catch (problem) {
      if (!(problem instanceof RangeError)) {
        throw problem;
      }
      error = ErrorType.Malformed;
    }
    client.socket.write(packet(Packet.Reply, command, id, Buffer.concat([Buffer.from([error]), reply])));
    this.log('identity', 'request', {
      command: commandName(command), online_id: client.account?.online_id, error,
      bytes_in: request.length, bytes_out: HEADER + 1 + reply.length,
      ms: Math.round(performance.now() - started),
    });
    if (command === Command.Login && !client.account) {
      client.socket.end();
    }
  }

  async #run(client, command, fields) {
    if (command === Command.Login) {
      return this.#login(client, fields);
    }
    if (command === Command.Create) {
      return this.#create(fields);
    }
    if (command === Command.GetServerFeatures) {
      return { fields: [] }; // neither Matching2 nor server trophies: the game uses neither
    }
    if (!client.account) {
      return { error: ErrorType.Unauthorized };
    }
    const me = client.account;
    switch (command) {
      case Command.SetClientVersion:
        return {};
      case Command.Terminate:
        client.socket.end();
        return {};
      case Command.GetToken:
        return { fields: [[1, this.db.issueToken('webapi', me.id, TOKEN_SECONDS)], [2, me.id], [3, me.online_id]] };
      case Command.SetAppearOffline:
        client.appearOffline = Boolean(fields.get(1));
        this.#tellFriends(me, !client.appearOffline);
        return {};
      case Command.LookupOnlineId: {
        const found = this.db.account(text(fields, 1));
        return found ? { fields: [[1, found.id], [2, found.online_id]] } : { error: ErrorType.NotFound };
      }
      case Command.GetAuthorizationCode: {
        const clientId = text(fields, 1);
        if (!clientId) {
          return { error: ErrorType.InvalidInput };
        }
        // Six characters, like PSN's: the game has a fixed buffer for it. Single use, five minutes.
        const code = Array.from({ length: 6 }, () => CODE_ALPHABET[randomInt(CODE_ALPHABET.length)]).join('');
        const detail = JSON.stringify({ clientId, scope: text(fields, 2) });
        this.db.issueToken('code', me.id, CODE_SECONDS, detail, code);
        return { fields: [[1, code], [2, CODE_SECONDS]] };
      }
      case Command.AddFriend:
      case Command.RemoveFriend:
        return this.#friend(me, command, text(fields, 1));
      default:
        return { error: ErrorType.Unsupported };
    }
  }

  #throttled(address) {
    const recent = (this.failures.get(address) ?? []).filter((time) => time > Date.now() - FAILURE_WINDOW);
    this.failures.set(address, recent);
    return recent.length >= MAX_FAILURES;
  }

  async #login(client, fields) {
    if (client.account) {
      return { error: ErrorType.Invalid };
    }
    if (this.#throttled(client.address)) {
      return { error: ErrorType.TooSoon };
    }
    const account = await this.db.checkPassword(text(fields, 1), text(fields, 2));
    if (!account) {
      this.failures.get(client.address).push(Date.now());
      return { error: ErrorType.InvalidPassword };
    }
    if (this.online.has(account.id)) {
      return { error: ErrorType.AlreadyLoggedIn };
    }
    client.account = account;
    client.appearOffline = Boolean(fields.get(6));
    this.online.set(account.id, client);
    this.log('identity', 'signed_in', { online_id: account.online_id, title: text(fields, 4) });
    this.log.say(`${account.online_id} signed in.`);
    if (!client.appearOffline) {
      this.#tellFriends(account, true);
    }
    const { friends, sent, received } = this.db.relations(account.id);
    return {
      fields: [
        [2, account.id],
        ...friends.map((f) => [3, encode([[1, f.online_id], [2, this.isOnline(f.id)]])]),
        ...sent.map((f) => [4, f.online_id]),
        ...received.map((f) => [5, f.online_id]),
      ],
    };
  }

  async #create(fields) {
    if (!this.config.openRegistration) {
      return { error: ErrorType.Unauthorized };
    }
    const { account, error } = await this.db.createAccount(text(fields, 1), text(fields, 2));
    if (error) {
      return { error: error === 'exists' ? ErrorType.ExistingUsername : ErrorType.InvalidInput };
    }
    this.log('identity', 'account_created', { online_id: account.online_id });
    return {};
  }

  #friend(me, command, onlineId) {
    const other = this.db.account(onlineId);
    if (!other) {
      return { error: ErrorType.NotFound };
    }
    if (other.id === me.id) {
      return { error: ErrorType.InvalidInput };
    }
    if (command === Command.RemoveFriend) {
      if (!this.db.removeFriend(me.id, other.id)) {
        return { error: ErrorType.NotFound };
      }
      this.#notify(me.id, Notification.FriendLost, [[1, other.online_id]]);
      this.#notify(other.id, Notification.FriendLost, [[1, me.online_id]]);
      return {};
    }
    if (this.db.relations(me.id).friends.some((f) => f.id === other.id)) {
      return { error: ErrorType.AlreadyFriend };
    }
    if (this.db.addFriend(me.id, other.id)) {
      this.#notify(me.id, Notification.FriendNew, [[1, other.online_id], [2, this.isOnline(other.id)]]);
      this.#notify(other.id, Notification.FriendNew, [[1, me.online_id], [2, this.isOnline(me.id)]]);
    } else {
      this.#notify(other.id, Notification.FriendQuery, [[1, me.online_id]]);
    }
    return {};
  }

  #tellFriends(account, online) {
    for (const friend of this.db.relations(account.id).friends) {
      this.#notify(friend.id, Notification.FriendStatus,
        [[1, account.online_id], [2, online], [3, BigInt(Date.now()) * 1_000_000n]]);
    }
  }

  #notify(accountId, type, fields) {
    this.online.get(accountId)?.socket.write(packet(Packet.Notification, type, 0n, blob(fields)));
  }
}
