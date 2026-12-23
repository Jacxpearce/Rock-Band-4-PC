// One JSON object per line, to a file. Nothing secret reaches it: values under a sensitive name are
// dropped here, whoever logs them. The server's window shows what people need to read (`log.say`), and
// problems.
import { createWriteStream, mkdirSync } from 'node:fs';
import { dirname } from 'node:path';

const PROBLEMS = new Set(['error', 'stderr', 'not_connected', 'open_failed', 'bad_packet']);
const SECRET = /pass|token|secret|auth_?code|^code$|\bsid\b|hmx\.sid|session_id|authorization|bearer|cookie|private|email/i;

export function redact(value, name = '') {
  if (SECRET.test(name) && value !== null && value !== undefined) {
    return '<hidden>';
  }
  if (Array.isArray(value)) {
    return value.length > 20 ? `<${value.length} items>` : value.map((item) => redact(item));
  }
  if (value && typeof value === 'object') {
    return Object.fromEntries(Object.entries(value).map(([key, item]) => [key, redact(item, key)]));
  }
  if (typeof value === 'string' && value.length > 200) {
    return `<${value.length} characters>`;
  }
  return value;
}

export function createLog(path, { quiet = false } = {}) {
  let file = null;
  if (path) {
    mkdirSync(dirname(path), { recursive: true });
    file = createWriteStream(path, { flags: 'a' });
  }
  const log = (area, event, fields = {}) => {
    const line = JSON.stringify({ time: new Date().toISOString(), area, event, ...redact(fields) });
    file?.write(`${line}\n`);
    if (!quiet && (!file || PROBLEMS.has(event))) {
      console.log(line);
    }
  };
  log.say = (text) => {
    file?.write(`${JSON.stringify({ time: new Date().toISOString(), area: 'window', event: 'said', text })}\n`);
    if (!quiet) {
      console.log(`${new Date().toTimeString().slice(0, 8)}  ${text}`);
    }
  };
  log.close = () => new Promise((resolve) => (file ? file.end(resolve) : resolve()));
  return log;
}
