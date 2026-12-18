import { add } from '@lib/math';
import { format } from '@shared/format';
import { pad } from '@format';
import { helper } from '@/utils';
import { once } from 'utils/once';
import { gone } from '@lib/missing';
import React from 'react';

export function run(): string {
  React.createElement('div');
  gone();
  return format(add(1, 2)) + pad(helper()) + once();
}
