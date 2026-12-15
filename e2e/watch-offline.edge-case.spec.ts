import type { Page } from '@playwright/test';

import { expect, test } from './fixtures';

import { gotoSetupScreen } from './helpers/match-flow';

// The shared config blocks service workers; this spec is the one that needs the real one.
test.use({ serviceWorkers: 'allow' });

// Playwright's WebKit cannot combine service workers with context.setOffline() reliably
// (internal navigation errors), so the offline cold launch is verified on Chromium only.
test.skip(
  ({ browserName }) => browserName !== 'chromium',
  'Offline + service worker needs Chromium'
);

async function waitForPreparedServiceWorker(page: Page) {
  await page.evaluate(async () => {
    await navigator.serviceWorker.ready;
  });

  // A page that loaded before the worker activated is not controlled; reload to be sure.
  await page.reload({ waitUntil: 'domcontentloaded' });

  // The service worker must control the page and have precached the whole build.
  await expect
    .poll(
      async () =>
        page.evaluate(async () => {
          if (!navigator.serviceWorker.controller) {
            return 'no-controller';
          }

          const manifest: { assets: string[] } = await (
            await fetch('/precache-manifest.json')
          ).json();
          const expected = ['/index.html', ...manifest.assets];
          const cached = await Promise.all(expected.map((url) => caches.match(url)));

          return cached.every(Boolean)
            ? 'ready'
            : `missing:${expected
                .filter((_, i) => !cached[i])
                .slice(0, 3)
                .join(',')}`;
        }),
      { timeout: 30_000 }
    )
    .toBe('ready');
}

async function configureWatchKeysAndStartMatch(page: Page) {
  await page.getByRole('button', { name: /setup remote/i }).click();

  const modal = page.getByTestId('remote-configuration-modal');
  await expect(modal).toBeVisible();
  await modal.getByRole('button', { name: /use watch keys/i }).click();
  await page.getByRole('button', { name: /^save$/i }).click();
  await expect(modal).toBeHidden();

  // An open dialog (auto-opened sets history) makes the keyboard handler ignore presses.
  const setsHistoryToggle = page.getByRole('switch', { name: /auto-open sets history/i });
  if ((await setsHistoryToggle.getAttribute('aria-checked')) === 'true') {
    await setsHistoryToggle.click();
  }

  await page.getByRole('button', { name: /start match/i }).click();
  await expect(page).toHaveURL(/\/match\//);
}

test.describe('@edge-case @remote-controller Watch keys in a prepared offline PWA', () => {
  test('scores all four watch actions on an offline cold launch and restores state after reload', async ({
    page: _fixturePage,
    context
  }) => {
    // The fixture `page` stays open so its teardown (screenshot, state reset) keeps working.
    const onlinePage = await context.newPage();

    await gotoSetupScreen(onlinePage);
    await waitForPreparedServiceWorker(onlinePage);
    await configureWatchKeysAndStartMatch(onlinePage);

    const matchUrl = onlinePage.url();
    await expect(onlinePage.getByTestId('team-panel-team-1')).toBeVisible();

    // Cold launch: a fresh page, network gone, straight to the match.
    await onlinePage.close();
    await context.setOffline(true);

    const offlinePage = await context.newPage();
    await offlinePage.goto(matchUrl, { waitUntil: 'domcontentloaded' });

    const team1Panel = offlinePage.getByTestId('team-panel-team-1');
    const team2Panel = offlinePage.getByTestId('team-panel-team-2');

    await expect(team1Panel).toBeVisible();

    await offlinePage.keyboard.press('a');
    await expect(team1Panel).toContainText('15');
    await expect(team2Panel).not.toContainText('15');

    await offlinePage.keyboard.press('b');
    await expect(team2Panel).toContainText('15');

    await offlinePage.keyboard.press('a');
    await expect(team1Panel).toContainText('30');

    await offlinePage.keyboard.press('q');
    await expect(team1Panel).toContainText('15');

    await offlinePage.keyboard.press('b');
    await expect(team2Panel).toContainText('30');

    await offlinePage.keyboard.press('w');
    await expect(team2Panel).toContainText('15');

    // Committed state survives an offline reload: 15-15, not reset and not double-applied.
    await offlinePage.reload({ waitUntil: 'domcontentloaded' });

    await expect(offlinePage.getByTestId('team-panel-team-1')).toContainText('15');
    await expect(offlinePage.getByTestId('team-panel-team-2')).toContainText('15');

    // Scoring still works after the reload.
    await offlinePage.keyboard.press('a');
    await expect(offlinePage.getByTestId('team-panel-team-1')).toContainText('30');
  });

  test.afterEach(async ({ context }) => {
    await context.setOffline(false);
  });
});
