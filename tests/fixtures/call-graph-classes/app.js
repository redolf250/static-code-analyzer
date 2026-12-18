import Gadget, { Widget, Plain, Swapped } from './models.js';
import * as models from './models.js';

export function build() {
  const w = new Widget('a');
  const p = new Plain();
  const g = new Gadget();
  const m = new models.Widget('b');
  const d = new Date();
  Swapped.run();
  return [w, p, g, m, d, Widget.create('c'), Widget.missing(), new Unknown()];
}

export function useParameter(Klass) {
  return new Klass();
}
