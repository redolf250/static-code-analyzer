export function area(w, h, scale) {
  const a = w * h * scale;
  const b = w * h * scale + 1; // @expect REDUNDANT_COMPUTATION
  return a + b;
}

export function totals(price, qty, tax) {
  const net = price * qty + tax;
  let note = 'draft';
  note = note + '!';
  const gross = price * qty + tax; // @expect REDUNDANT_COMPUTATION
  return { net, gross, note };
}

export function shifted(a, b, c) {
  const first = a * b + c;
  a = a + 1;
  const second = a * b + c;
  return first + second;
}

export function ratio(x, y, z) {
  const base = (x + y) * z;
  if (base > 100) {
    return (x + y) * z - 100; // @expect REDUNDANT_COMPUTATION
  }
  return base;
}

export function rectangle(cfg) {
  const area = cfg.width * cfg.height * 2;
  const perimeter = cfg.width * cfg.height * 2 + 4; // @expect REDUNDANT_COMPUTATION
  return [area, perimeter];
}

export function bounds(values) {
  let lo = Infinity;
  let hi = -Infinity;
  for (const v of values) {
    if (v < lo) lo = v;
    if (v > hi) hi = v;
  }
  return { lo, hi, span: hi - lo };
}

export function mean(values) {
  const n = values.length;
  const total = values.reduce((acc, v) => acc + v, 0);
  return total / n;
}

export function weighted(a, b, w) {
  const left = a * w;
  const right = b * w;
  return left + right;
}
