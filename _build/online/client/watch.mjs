// What the programs that host need: whether a server answers, and the end of the launcher that started them.
import { existsSync } from 'node:fs';
import { connect } from 'node:net';
import { join } from 'node:path';
import { ONLINE_DATA } from '../server/config.mjs';

export const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

export async function until(seconds, check) {
  for (const end = Date.now() + seconds * 1000; Date.now() < end; await wait(500)) {
    if (await check()) {
      return true;
    }
  }
  return false;
}

// The server greets every connection. Another program on the port would not.
export function serverAnswers(address, port) {
  return new Promise((resolve) => {
    const socket = connect(port, address);
    const done = (answer) => {
      socket.destroy();
      resolve(answer);
    };
    socket.setTimeout(1000, () => done(false));
    socket.once('error', () => done(false));
    socket.once('data', (data) => done(data[0] === 3));
  });
}

function launcherGone() {
  try {
    process.kill(Number(process.env.RB4_LAUNCHER_PID), 0); // sends nothing, only asks whether it is there
    return false;
  } catch (error) {
    return error.code === 'ESRCH';
  }
}

// Ends this program with the launcher, however it closes, and `patience` seconds after its Stop, whatever this program
// waits for. The server and Steam's program end when this one does.
export function endWithLauncher(patience, said) {
  let stopping = 0;
  setInterval(() => {
    stopping = existsSync(join(ONLINE_DATA, 'stop')) ? stopping + 1 : 0;
    if (launcherGone() || stopping > patience) {
      console.log(said);
      process.exit(0);
    }
  }, 1000).unref();
}
