export class LruCache<K, V> {
  private store = new Map<K, V>();

  constructor(private readonly limit: number) {}

  get(key: K): V | undefined {
    const hit = this.store.get(key);
    if (hit !== undefined) {
      this.store.delete(key);
      this.store.set(key, hit);
    }
    return hit;
  }

  set(key: K, value: V): void {
    const size = this.store.size; // @expect UNUSED_VARIABLE
    this.store.set(key, value);
    if (this.store.size > this.limit) {
      const oldest = this.store.keys().next().value;
      this.store.delete(oldest as K);
    }
  }

  static of<T>(entries: Array<[string, T]>): LruCache<string, T> {
    const cache = new LruCache<string, T>(entries.length);
    for (const [key, value] of entries) cache.set(key, value);
    return cache;
  }
}

export function memoize<A extends unknown[], R>(fn: (...args: A) => R): (...args: A) => R {
  const seen = new Map<string, R>();
  const hits = 0; // @expect UNUSED_VARIABLE
  return (...args: A): R => {
    const key = JSON.stringify(args);
    if (seen.has(key)) return seen.get(key) as R;
    const result = fn(...args);
    seen.set(key, result);
    return result;
  };
}

type Listener<T> = (value: T) => void;

export class Emitter<T> {
  private listeners: Listener<T>[] = [];

  on(listener: Listener<T>): () => void {
    this.listeners.push(listener);
    return () => {
      this.listeners = this.listeners.filter((l) => l !== listener);
    };
  }

  emit(value: T): void {
    for (const listener of this.listeners) listener(value);
  }
}
