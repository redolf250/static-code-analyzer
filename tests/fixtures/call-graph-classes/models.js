export class Widget {
  constructor(name) {
    this.name = name;
    this.init();
  }
  init() {}
  static create(name) {
    return new Widget(name);
  }
  static make() {
    return Widget.create('made');
  }
}

export class Plain {}

export default class Gadget {
  constructor() {}
}

let Swapped = class {
  constructor() {}
  static run() {}
};
Swapped = null;
export { Swapped };
