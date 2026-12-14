import { isOdd } from './odd';
export function isEven(n: number): boolean { return n === 0 || isOdd(n - 1); }
