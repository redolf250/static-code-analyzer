export function tenPaths(x) { // @expect HIGH_COMPLEXITY
  if (x === 1) return 'a';
  if (x === 2) return 'b';
  if (x === 3) return 'c';
  if (x === 4) return 'd';
  if (x === 5) return 'e';
  if (x === 6) return 'f';
  if (x === 7) return 'g';
  if (x === 8) return 'h';
  if (x === 9) return 'i';
  if (x === 10) return 'j';
  return 'z';
}

export function ninePaths(x) {
  if (x === 1) return 'a';
  if (x === 2) return 'b';
  if (x === 3) return 'c';
  if (x === 4) return 'd';
  if (x === 5) return 'e';
  if (x === 6) return 'f';
  if (x === 7) return 'g';
  if (x === 8) return 'h';
  if (x === 9) return 'i';
  return 'z';
}

export function statusText(code) { // @expect HIGH_COMPLEXITY
  switch (code) {
    case 200: return 'OK';
    case 201: return 'Created';
    case 202: return 'Accepted';
    case 204: return 'No Content';
    case 301: return 'Moved Permanently';
    case 302: return 'Found';
    case 304: return 'Not Modified';
    case 400: return 'Bad Request';
    case 401: return 'Unauthorized';
    case 403: return 'Forbidden';
    case 404: return 'Not Found';
    case 500: return 'Internal Server Error';
    default: return 'Unknown';
  }
}

export const validateForm = (form) => { // @expect HIGH_COMPLEXITY
  const errors = [];
  for (const field of form.fields) {
    if (!field.value) {
      errors.push(`${field.name} is required`);
    } else if (field.min && field.value.length < field.min) {
      errors.push(`${field.name} is too short`);
    }
    if (field.pattern || field.custom) {
      errors.push('check the pattern');
    }
  }
  let attempts = 0;
  while (attempts < 3) {
    attempts += form.retry ? 1 : 2;
  }
  try {
    form.submit();
  } catch (e) {
    errors.push(e.message ?? 'failed');
  }
  if (errors.length > 5) errors.length = 5;
  return errors;
};

export function buildMenu(items, user) { // @expect RECURSIVE_FUNCTION
  const visible = items.filter((item) => {
    if (item.hidden) return false;
    return item.public || (item.roles && item.roles.length > 0) ? true : false;
  });
  const menu = [];
  for (const item of visible) {
    if (user.admin || item.public) {
      menu.push(item);
    } else if (user.roles && item.roles) {
      menu.push(...item.roles.filter((r) => user.roles.includes(r)).map(() => item));
    }
    if (item.children && item.children.length) {
      menu.push(...buildMenu(item.children, user));
    }
  }
  return menu.length > 0 ? menu : null;
}

export class JobRunner {
  process(job) { // @expect HIGH_COMPLEXITY
    if (!job) return null;
    if (job.paused) return 'paused';
    if (job.attempts > 5) return 'abandoned';
    if (job.kind === 'email') return this.email(job);
    if (job.kind === 'sms') return this.sms(job);
    if (job.kind === 'push') return this.push(job);
    if (job.priority > 8) return 'urgent';
    if (job.priority > 5) return 'high';
    if (job.priority > 2) return 'normal';
    if (job.deadline && job.deadline < Date.now()) return 'late';
    if (job.tags && job.tags.includes('skip')) return 'skipped';
    return 'queued';
  }

  email(job) { return job.to; }
  sms(job) { return job.number; }
  push(job) { return job.device; }
}
