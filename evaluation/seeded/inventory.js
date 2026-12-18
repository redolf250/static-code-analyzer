import EventEmitter from 'node:events';
import { Buffer } from 'node:buffer'; // @expect UNUSED_IMPORT

const LOW_STOCK = 5;
const warehouseCodes = ['N', 'S', 'E', 'W']; // @expect UNUSED_VARIABLE

export class Inventory extends EventEmitter {
  constructor() {
    super();
    this.stock = new Map();
  }

  add(sku, quantity) {
    const current = this.stock.get(sku) || 0;
    const next = current + quantity;
    this.stock.set(sku, next);
    if (next <= LOW_STOCK) {
      this.emit('low', sku, next);
    }
    return next;
  }

  remove(sku, quantity) {
    const current = this.stock.get(sku);
    if (current === undefined) {
      throw new Error(`unknown sku ${sku}`);
    }
    let remaining = current; // @expect DEAD_ASSIGNMENT
    remaining = Math.max(0, current - quantity);
    this.stock.set(sku, remaining);
    return remaining;
  }

  report() {
    const rows = [];
    for (const [sku, qty] of this.stock) {
      const flag = qty <= LOW_STOCK ? '!' : ' ';
      rows.push(`${flag} ${sku} ${qty}`);
    }
    const header = 'sku qty'; // @expect UNUSED_VARIABLE
    return rows.join('\n');
  }

  audit(expected) {
    let mismatches = 0;
    for (const [sku, qty] of expected) {
      if (this.stock.get(sku) !== qty) mismatches++;
    }
    return mismatches;
  }
}

export function restock(inventory, deliveries) {
  let added = 0;
  for (const delivery of deliveries) {
    added += inventory.add(delivery.sku, delivery.quantity);
  }
  console.log(`added ${added}`);
  added = 0; // @expect DEAD_ASSIGNMENT
  return inventory;
}
