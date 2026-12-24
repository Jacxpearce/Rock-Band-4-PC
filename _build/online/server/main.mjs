// RB4PC Online: `node server/main.mjs [--address=<this PC's VPN address>]`. See README.md.
import { pathToFileURL } from 'node:url';
import { Api } from './api.mjs';
import { loadConfig } from './config.mjs';
import { Database } from './db.mjs';
import { IdentityServer } from './identity.mjs';
import { createLog } from './log.mjs';
import { SompHost } from './somp.mjs';
import { WebApi } from './webapi.mjs';

export async function startServer(overrides = {}) {
  const config = loadConfig(overrides);
  const log = createLog(config.log, { quiet: config.quiet });
  const db = new Database(config.database);
  const somp = new SompHost({ log, config });
  const identity = new IdentityServer({ db, log, config });
  const api = new Api({ db, log, config, somp, identity });
  const webapi = new WebApi({ db, log, config, identity, admits: (id, account) => api.admits(id, account) });
  await somp.start();
  await webapi.listen();
  if (config.webApiPort === 0) {
    config.oauthUrl = `http://${config.bind}:${webapi.port}`;
  }
  await api.listen();
  await identity.listen(); // the last: client/host.mjs asks this one whether the server is up
  log('main', 'started', {
    bind: config.bind, identity_port: identity.port, webapi_port: webapi.port, api_port: api.port,
  });
  log.say(`The server is running on ${config.publicAddress}.${process.send ? '' : ' Keep this window open until everyone has quit the game.'}`);
  return {
    config, db, log, somp, identity, webapi, api,
    async stop() {
      await api.close();
      await webapi.close();
      await identity.close();
      await somp.stop();
      db.close();
      log('main', 'stopped');
      await log.close();
    },
  };
}

if (import.meta.url === pathToFileURL(process.argv[1] ?? '').href) {
  const address = process.argv.find((a) => a.startsWith('--address='))?.slice('--address='.length);
  const server = await startServer(address ? { bind: address, publicAddress: address } : {}).catch((error) => {
    console.error(error.code === 'EADDRINUSE'
      ? `The server did not start: port ${error.port} is in use by another program, or by a server that has not ended. `
        + 'Restart the PC, then try again.'
      : `The server did not start: ${error.message}`);
    process.exit(1);
  });
  const stop = () => server.stop().then(() => process.exit(0));
  process.once('SIGINT', stop);
  process.once('SIGTERM', stop);
  process.once('disconnect', stop); // started without a window by client/host.mjs, it ends with it
}
