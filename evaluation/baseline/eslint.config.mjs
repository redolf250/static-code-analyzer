// Built-in ESLint rules that come closest to a SCARS rule. Nothing from a shared
// preset is used, so the comparison is about these rules only.
export default [
  {
    files: ['**/*.js', '**/*.jsx'],
    languageOptions: {
      ecmaVersion: 'latest',
      sourceType: 'module',
      parserOptions: { ecmaFeatures: { jsx: true } },
    },
    linterOptions: { reportUnusedDisableDirectives: 'off' },
    rules: {
      'no-unused-vars': 'error',
      'no-unreachable': 'error',
      'no-useless-assignment': 'error',
      'no-use-before-define': ['error', { functions: false, classes: false, variables: true }],
      complexity: ['error', { max: 10 }],
    },
  },
];
