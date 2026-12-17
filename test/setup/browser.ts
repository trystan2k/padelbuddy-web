// oxlint-disable-next-line import/no-unassigned-import
import './shared';

import { beforeAll } from 'vitest';

beforeAll(async () => {
  // Vitest 5 registers vi.mock through import maps: a module imported eagerly by this
  // setup file can no longer be mocked by a test file. Keep the i18n import lazy so
  // tests mocking `@/lib/i18n/i18n` or `react-i18next` can still register their mocks.
  const { i18n, initializeI18n, resetI18nInitialization } = await import('@/lib/i18n/i18n');

  await resetI18nInitialization();
  await initializeI18n();
  await i18n.changeLanguage('en');
});
