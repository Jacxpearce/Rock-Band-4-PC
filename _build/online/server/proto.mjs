// The little of Protocol Buffers that shadNet's messages need: varints, strings and nested messages.

function varint(value) {
  let rest = BigInt(value);
  const out = [];
  do {
    let byte = Number(rest & 0x7fn);
    rest >>= 7n;
    if (rest) {
      byte |= 0x80;
    }
    out.push(byte);
  } while (rest);
  return Buffer.from(out);
}

// [[field number, value], ...]: numbers, bigints and booleans as varints; strings and buffers as bytes.
// Absent and default values are left out, as proto3 does.
export function encode(fields) {
  const parts = [];
  for (const [number, value] of fields) {
    if (typeof value === 'string' || Buffer.isBuffer(value)) {
      const bytes = Buffer.from(value);
      if (bytes.length || Buffer.isBuffer(value)) {
        parts.push(varint((number << 3) | 2), varint(bytes.length), bytes);
      }
    } else if (value) {
      parts.push(varint(number << 3), varint(value === true ? 1 : value));
    }
  }
  return Buffer.concat(parts);
}

// A Map of field number to its last value. Throws on malformed input.
export function decode(buffer) {
  const fields = new Map();
  let at = 0;
  const read = () => {
    let value = 0n;
    for (let shift = 0n; shift < 70n; shift += 7n) {
      if (at >= buffer.length) {
        throw new RangeError('truncated message');
      }
      const byte = buffer[at++];
      value |= BigInt(byte & 0x7f) << shift;
      if (!(byte & 0x80)) {
        return value;
      }
    }
    throw new RangeError('bad varint');
  };
  while (at < buffer.length) {
    const key = Number(read());
    const type = key & 7;
    if (type === 0) {
      fields.set(key >>> 3, read());
    } else if (type === 2) {
      const length = Number(read());
      if (at + length > buffer.length) {
        throw new RangeError('truncated message');
      }
      fields.set(key >>> 3, buffer.subarray(at, at + length));
      at += length;
    } else if (type === 1 || type === 5) {
      at += type === 1 ? 8 : 4;
    } else {
      throw new RangeError('bad field type');
    }
  }
  return fields;
}

export const text = (fields, number) => fields.get(number)?.toString('utf8') ?? '';
