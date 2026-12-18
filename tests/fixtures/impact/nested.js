export function outer(list) {
  for (const x of list) {
    list.map(function (y) {
      const z = 1;
      return y + x;
    });
  }
}
