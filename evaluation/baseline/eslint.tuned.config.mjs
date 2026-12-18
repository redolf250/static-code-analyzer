// The same rules, with no-unused-vars set to match the definition in seeded/LABELING.md:
// caught errors and rest siblings are not reported, and top-level names of a script file
// (one with no import or export) are not reported either. It is a tuned setup written
// after seeing the default one's output on these files, so it flatters ESLint a little.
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
      'no-unused-vars': ['error', { vars: 'local', caughtErrors: 'none', ignoreRestSiblings: true }],
      'no-unreachable': 'error',
      'no-useless-assignment': 'error',
      'no-use-before-define': ['error', { functions: false, classes: false, variables: true }],
      complexity: ['error', { max: 10 }],
    },
  },
  {
    // A script, not a module: its top-level functions are globals that other files may call.
    files: ['**/legacy_script.js'],
    languageOptions: { sourceType: 'script' },
  },
];
