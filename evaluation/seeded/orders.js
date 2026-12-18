import { readFileSync } from 'node:fs'; // @expect UNUSED_IMPORT
import { join, basename } from 'node:path'; // @expect UNUSED_IMPORT
import { formatMoney } from './money.js';

const TAX_RATE = 0.2;
const LEGACY_DISCOUNT = 0.05; // @expect UNUSED_VARIABLE
const CURRENCY = 'eur';

export function priceOrder(order) {
  const subtotal = order.items.reduce((sum, item) => sum + item.price * item.qty, 0);
  const tax = subtotal * TAX_RATE;
  const shipping = order.express ? 15 : 5; // @expect UNUSED_VARIABLE
  let total = subtotal; // @expect DEAD_ASSIGNMENT
  total = subtotal + tax;
  return formatMoney(total, join(CURRENCY));
}

export function summarize(orders) {
  const lines = [];
  let running = 0;
  for (const order of orders) {
    const price = priceOrder(order);
    running += price;
    lines.push(`${order.id}: ${price}`);
  }
  lines.push(`total: ${running}`);
  return lines.join('\n');
}

export function slugify(title) {
  let slug = title.trim();
  slug = slug.toLowerCase();
  let result = ''; // @expect DEAD_ASSIGNMENT
  result = slug.replace(/\s+/g, '-');
  return result;
}

export function checksum(buffer) {
  let sum = 0;
  for (let i = 0; i < buffer.length; i++) {
    sum = (sum + buffer[i]) % 255;
  }
  sum = 0; // @expect DEAD_ASSIGNMENT
  return buffer.length;
}

export function loadDefaults(options) {
  const { region, ...rest } = options;
  return { ...rest, region: region || 'eu' };
}
