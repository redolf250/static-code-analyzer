const impl = require('./impl');
const { halt } = require('./impl');
const single = require('./single');
impl.start();
halt();
single();
