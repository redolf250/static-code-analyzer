export function walk(node, visit) { // @expect RECURSIVE_FUNCTION
  visit(node);
  for (const child of node.children || []) {
    walk(child, visit);
  }
}

export function isEven(n) { // @expect RECURSIVE_FUNCTION
  return n === 0 ? true : isOdd(n - 1);
}

export function isOdd(n) {
  return n === 0 ? false : isEven(n - 1);
}

export class Tree {
  constructor(root) {
    this.root = root;
  }

  depth(node) { // @expect RECURSIVE_FUNCTION
    if (!node) return 0;
    return 1 + Math.max(this.depth(node.left), this.depth(node.right));
  }

  size() {
    return this.count(this.root);
  }

  count(node) { // @expect RECURSIVE_FUNCTION
    return node ? 1 + this.count(node.left) + this.count(node.right) : 0;
  }
}

export function applyTwice(fn, x) {
  return fn(fn(x));
}

export function compose(...fns) {
  return (x) => fns.reduceRight((acc, fn) => fn(acc), x);
}

export function flatten(list) { // @expect RECURSIVE_FUNCTION
  const out = [];
  for (const item of list) {
    if (Array.isArray(item)) out.push(...flatten(item));
    else out.push(item);
  }
  return out;
}

export function schedule(task) {
  setTimeout(() => task(), 0);
}
