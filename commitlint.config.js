export default {
  extends: ['@commitlint/config-conventional'],
  plugins: [
    {
      rules: {
        'subject-no-issue-id': ({ header }) => {
          const hasIssueId = /\b[A-Z]{2,}-\d+\b/.test(header ?? '');

          return [
            !hasIssueId,
            'Do not reference Linear issue IDs (e.g. PBW-123) in commit messages or PR titles'
          ];
        }
      }
    }
  ],
  rules: {
    'body-max-line-length': [0],
    'subject-no-issue-id': [2, 'always']
  }
};
