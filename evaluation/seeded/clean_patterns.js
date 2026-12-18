// Idioms that resemble the defects but are correct. No finding is expected here
// other than the complexity-free, recursion-free baseline of "none".
import { EventEmitter } from 'node:events';
import * as os from 'node:os';

export const DEFAULT_LIMIT = 10;
const internalFlag = process.env.FLAG === '1';

export function acquire(pool) {
  let resource;
  try {
    resource = pool.take();
  } catch (error) {
    resource = pool.createFallback();
  }
  return resource;
}

export function pick(flag) {
  let choice;
  if (flag) {
    choice = 'yes';
  } else {
    choice = 'no';
  }
  return choice;
}

export function sum(numbers) {
  let acc = 0;
  for (const n of numbers) acc += n;
  return acc;
}

export function splitFirst(obj) {
  const { head, ...tail } = obj;
  return tail;
}

export function makeCounter() {
  let count = 0;
  return {
    next: () => ++count,
    reset: () => {
      count = 0;
    },
  };
}

export function fallthrough(kind) {
  const out = [];
  switch (kind) {
    case 'a':
      out.push('a');
    // falls through
    case 'b':
      out.push('b');
      break;
    default:
      out.push('other');
  }
  return out;
}

export function useBeforeDefine() {
  return later();
  function later() {
    return DEFAULT_LIMIT * 2;
  }
}

export function lazyDefault(options = {}) {
  const { limit = DEFAULT_LIMIT, name = os.hostname() } = options;
  return `${name}:${limit}`;
}

export function* ids(start) {
  let next = start;
  while (true) {
    yield next++;
  }
}

export function latest(values) {
  let best = values[0];
  for (const v of values) {
    if (v > best) best = v;
  }
  return best;
}

export class Bus extends EventEmitter {
  fire(name) {
    this.emit(name, internalFlag);
  }
}

export function labelled(rows) {
  let found = -1;
  scan: for (let r = 0; r < rows.length; r++) {
    for (let c = 0; c < rows[r].length; c++) {
      if (rows[r][c] === 0) {
        found = r;
        break scan;
      }
    }
  }
  return found;
}

export function retryTwice(task) {
  let attempt = 0;
  while (attempt < 2) {
    attempt++;
    if (task()) return true;
  }
  return false;
}

export function once(fn) {
  let done = false;
  let value;
  return () => {
    if (!done) {
      value = fn();
      done = true;
    }
    return value;
  };
}
