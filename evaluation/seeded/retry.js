export async function withRetry(task, attempts = 3) {
  let lastError;
  for (let i = 0; i < attempts; i++) {
    try {
      return await task(i);
    } catch (err) {
      lastError = err;
    }
  }
  throw lastError;
}

export function failFast(message) {
  throw new Error(message);
  console.error(message); // @expect UNREACHABLE_CODE
}

export function firstEven(list) {
  for (const n of list) {
    if (n % 2 === 0) {
      return n;
      console.log('found an even number'); // @expect UNREACHABLE_CODE
    }
    continue;
    console.log('odd number'); // @expect UNREACHABLE_CODE
  }
  return null;
}

export function pollUntil(check, intervalMs) {
  return new Promise((resolve) => {
    const timer = setInterval(() => {
      if (check()) {
        clearInterval(timer);
        resolve(true);
      }
    }, intervalMs);
  });
}

export function guarded(value) {
  if (value == null) {
    return 'empty';
  } else {
    return String(value);
  }
  return 'done'; // @expect UNREACHABLE_CODE
}

export function search(grid, target) {
  outer: for (const row of grid) {
    for (const cell of row) {
      if (cell === target) {
        break outer;
      }
    }
  }
  return target;
}
