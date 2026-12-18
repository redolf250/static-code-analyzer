export interface Rule<T> {
  name: string;
  check(value: T): string | null;
}

export type Result = { ok: true } | { ok: false; reasons: string[] };

export function validate<T>(value: T, rules: Rule<T>[]): Result {
  const reasons: string[] = [];
  for (const rule of rules) {
    const reason = rule.check(value);
    if (reason !== null) reasons.push(`${rule.name}: ${reason}`);
  }
  return reasons.length === 0 ? { ok: true } : { ok: false, reasons };
}

export function minLength(n: number): Rule<string> {
  return {
    name: 'minLength',
    check: (value) => (value.length >= n ? null : `shorter than ${n}`),
  };
}

export function between(lo: number, hi: number): Rule<number> {
  return {
    name: 'between',
    check(value) {
      if (value < lo) return 'too small';
      if (value > hi) return 'too large';
      return null;
      console.log('checked'); // @expect UNREACHABLE_CODE
    },
  };
}

export function parsePort(text: string): number {
  const port = Number(text);
  let message: string; // @expect UNUSED_VARIABLE
  if (Number.isNaN(port)) {
    throw new Error(`not a number: ${text}`);
  }
  return port;
}

export function normalize(input: string): string {
  let out = input;
  out = out.trim();
  out = out.replace(/\s+/g, ' ');
  const length = out.length; // @expect UNUSED_VARIABLE
  return out;
}

export function describe(result: Result): string {
  if (result.ok) return 'valid';
  return result.reasons.join('; ');
}
