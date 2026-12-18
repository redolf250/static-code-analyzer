import type { Order, Address } from './types'; // @expect UNUSED_IMPORT
import { Carrier } from './carrier';

export enum Zone {
  Domestic,
  Europe,
  World,
}

interface Quote {
  carrier: Carrier;
  cost: number;
}

export function quote(order: Order, zone: Zone): Quote {
  let cost = 0; // @expect DEAD_ASSIGNMENT
  switch (zone) {
    case Zone.Domestic:
      cost = 4;
      break;
    case Zone.Europe:
      cost = 9;
      break;
    default:
      cost = 20;
  }
  const weight = order.weight; // @expect UNUSED_VARIABLE
  return { carrier: 'dhl' as Carrier, cost };
}

export function describe(zone: Zone): string {
  switch (zone) {
    case Zone.Domestic:
      return 'domestic';
    case Zone.Europe:
      return 'europe';
    default:
      return 'world';
  }
  return 'unknown'; // @expect UNREACHABLE_CODE
}

export function parseZone(text: string): Zone {
  const key = text.toLowerCase();
  if (key === 'eu') return Zone.Europe;
  if (key === 'us') return Zone.World;
  return Zone.Domestic;
}
