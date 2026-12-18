// Correct TypeScript that uses imports and variables in ways a naive check can miss.
import type { Config, Logger } from './config';
import { Level, parseLevel } from './level';
import defaultLogger from './logger';

export interface Options extends Config {
  level?: Level;
  logger?: Logger;
}

export type Handler<T> = (event: T) => void | Promise<void>;

export enum Mode {
  Fast = 'fast',
  Safe = 'safe',
}

export function configure(options: Options): Required<Pick<Options, 'level'>> {
  const level = options.level ?? parseLevel('info');
  const logger = options.logger ?? defaultLogger;
  logger.log(level, 'configured');
  return { level };
}

export function overloaded(value: string): string;
export function overloaded(value: number): number;
export function overloaded(value: string | number): string | number {
  return typeof value === 'string' ? value.trim() : value + 1;
}

export class Registry<T> {
  private items = new Map<string, T>();

  register(name: string, item: T): this {
    this.items.set(name, item);
    return this;
  }

  find(name: string): T | undefined {
    return this.items.get(name);
  }

  get size(): number {
    return this.items.size;
  }
}

export namespace Paths {
  export const root = '/';
  export function join(...parts: string[]): string {
    return parts.join('/');
  }
}

export function assertNever(value: never): never {
  throw new Error(`unexpected value: ${String(value)}`);
}

export function describeMode(mode: Mode): string {
  switch (mode) {
    case Mode.Fast:
      return 'fast';
    case Mode.Safe:
      return 'safe';
    default:
      return assertNever(mode);
  }
}

export const handlers: Record<string, Handler<unknown>> = {
  noop: () => undefined,
  log: (event) => console.log(event),
};

export function tuple<A, B>(a: A, b: B): [A, B] {
  const pair: [A, B] = [a, b];
  return pair;
}
