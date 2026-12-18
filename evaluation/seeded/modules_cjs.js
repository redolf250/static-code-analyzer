const fs = require('fs');
const path = require('path');
const { promisify, inspect } = require('util'); // @expect UNUSED_IMPORT|UNUSED_VARIABLE

const readFile = promisify(fs.readFile);

function resolveAll(names, base) {
  const resolved = [];
  for (const name of names) {
    resolved.push(path.join(base, name));
  }
  return resolved;
}

async function load(names, base) {
  const files = resolveAll(names, base);
  const contents = await Promise.all(files.map((f) => readFile(f, 'utf8')));
  const joined = contents.join('\n');
  let report = joined.length; // @expect DEAD_ASSIGNMENT
  report = joined.split('\n').length;
  return report;
}

function parseHeader(line) {
  const index = line.indexOf(':');
  if (index < 0) return null;
  const name = line.slice(0, index);
  const value = line.slice(index + 1).trim();
  const trimmed = value.length; // @expect UNUSED_VARIABLE
  return { name, value };
}

module.exports = { load, parseHeader };
