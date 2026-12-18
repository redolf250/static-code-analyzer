function setup() {
  console.log(config); // @expect UNINITIALIZED_VARIABLE
  var config = { debug: true };
  return config;
}

function tdz() {
  const first = second + 1; // @expect UNINITIALIZED_VARIABLE
  const second = 2;
  return first;
}

function maybe(flag) {
  let value;
  if (flag) value = 1;
  return value;
}

function neverAssigned() {
  let total;
  return total + 1; // @expect UNINITIALIZED_VARIABLE
}

function counter() {
  var n;
  n++; // @expect UNINITIALIZED_VARIABLE
  return n;
}

function hoisted() {
  return helper(2);
  function helper(x) {
    return x * 2;
  }
}

function closureReads() {
  let state;
  const get = () => state;
  state = 5;
  return get();
}

function loopCarried(items) {
  let previous;
  const out = [];
  for (const item of items) {
    if (previous !== undefined) out.push(item - previous);
    previous = item;
  }
  return out;
}

function switchScoped(kind) {
  switch (kind) {
    case 'a': {
      const label = 'first';
      return label;
    }
    default:
      return 'other';
  }
}
