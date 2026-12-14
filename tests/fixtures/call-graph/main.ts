import run, { helper, renamed as alias } from './lib';
import * as math from './lib/math.js';
import { loop } from './cycle-a';
import { isEven } from './even';
import { readFile } from 'fs';

export function main(cb: () => void, obj: any, key: string, name: string) {
    run();
    helper();
    alias();
    math.square(2);
    loop();
    isEven(4);
    cb();
    obj[key]();
    obj.method();
    readFile(name);
    console.log(name);
    import(name);
}

export function shadowed() {
    const helper = () => 1;
    return helper();
}
