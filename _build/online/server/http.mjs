// What the two HTTP services share: reading a bounded body, answering JSON, logging each request.
import { createServer } from 'node:http';
import { isSteamFriend, isThisPc } from './network.mjs';

export class HttpError extends Error {
  constructor(status, body, note) {
    super(`HTTP ${status}`);
    this.status = status;
    this.body = body;
    this.note = note;
  }
}

// `handle({ method, path, query, headers, body, fromThisPc, fromSteam })` returns { status?, json?, body?, type?, note? }.
// `note` goes to the log and nowhere else.
export function serveHttp({ area, log, host, port, maxBody, handle }) {
  const server = createServer(async (request, response) => {
    const started = performance.now();
    let url;
    let size = 0;
    let result;
    try {
      url = new URL(request.url, 'http://server'); // throws for "//": outside of the try it stopped the server
      const chunks = [];
      for await (const chunk of request) {
        size += chunk.length;
        if (size > maxBody) {
          throw new HttpError(413, {});
        }
        chunks.push(chunk);
      }
      result = await handle({
        method: request.method, path: decodeURIComponent(url.pathname), query: url.searchParams,
        headers: request.headers, body: Buffer.concat(chunks), fromThisPc: isThisPc(request.socket),
        fromSteam: isSteamFriend(request.socket),
      });
    } catch (error) {
      if (error instanceof HttpError) {
        result = { status: error.status, json: error.body, note: error.note };
      } else if (error instanceof URIError || error.code === 'ERR_INVALID_URL') {
        result = { status: 400, json: {} };
      } else {
        log(area, 'error', { message: error.message });
        result = { status: 500, json: {} };
      }
    }
    const body = result.json !== undefined ? Buffer.from(JSON.stringify(result.json)) : result.body ?? Buffer.alloc(0);
    const status = result.status ?? 200;
    response.writeHead(status, {
      ...(body.length ? { 'Content-Type': result.type ?? 'application/json; charset=utf-8' } : {}),
      'Content-Length': body.length,
      'Cache-Control': 'no-store',
    });
    response.end(body);
    // An access token is part of the path when the API asks whose it is.
    const path = (url?.pathname ?? '').replace(/(\/oauth\/token\/).+/, '$1<hidden>');
    log(area, 'request', {
      host: request.headers.host, method: request.method, path, status,
      bytes_in: size, bytes_out: body.length, ms: Math.round(performance.now() - started), ...result.note,
    });
  });
  return {
    server,
    listen: () => new Promise((resolve, reject) => {
      server.once('error', reject);
      server.listen(port, host, () => resolve(server.address().port));
    }),
    close: () => new Promise((resolve) => {
      server.close(resolve);
      server.closeAllConnections();
    }),
  };
}
