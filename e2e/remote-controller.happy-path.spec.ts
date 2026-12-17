import type { Locator, Page } from '@playwright/test';

import { expect, test } from './fixtures';

import { gotoSetupScreen } from './helpers/match-flow';

async function openRemoteConfiguration(page: Page) {
  await gotoSetupScreen(page, { resetPersistence: true });
  await page.getByRole('button', { name: /setup remote/i }).click();

  const modal = page.getByTestId('remote-configuration-modal');
  await expect(modal).toBeVisible();

  return modal;
}

async function captureKey(page: Page, modal: Locator, action: string, key: string) {
  const binding = modal.getByTestId(`remote-binding-${action}`);

  await binding.click();
  await expect(binding).toContainText(/listening/i);
  await page.keyboard.press(key);
  await expect(binding).not.toContainText(/listening/i);
  await expect(binding).toContainText(key.toUpperCase());
}

async function saveAndStartMatch(page: Page) {
  await page.getByRole('button', { name: /^save$/i }).click();
  await expect(page.getByTestId('remote-configuration-modal')).toBeHidden();

  // An open dialog (auto-opened sets history) makes the keyboard handler ignore presses.
  const setsHistoryToggle = page.getByRole('switch', { name: /auto-open sets history/i });
  if ((await setsHistoryToggle.getAttribute('aria-checked')) === 'true') {
    await setsHistoryToggle.click();
  }
  await page.getByRole('button', { name: /start match/i }).click();
  await expect(page).toHaveURL(/\/match\//);
}

async function scoreWithWatchKeys(page: Page) {
  const team1Panel = page.getByTestId('team-panel-team-1');
  const team2Panel = page.getByTestId('team-panel-team-2');

  await expect(team1Panel).toBeVisible();

  await page.keyboard.press('a');
  await expect(team1Panel).toContainText('15');
  await expect(team2Panel).not.toContainText('15');

  await page.keyboard.press('b');
  await expect(team2Panel).toContainText('15');

  await page.keyboard.press('a');
  await expect(team1Panel).toContainText('30');

  await page.keyboard.press('q');
  await expect(team1Panel).toContainText('15');

  await page.keyboard.press('w');
  await expect(team2Panel).not.toContainText('15');
}

test.describe('@happy-path @remote-controller Remote controller', () => {
  test('captures A/Q/B/W in Listening mode and scores one action per key press', async ({
    page
  }) => {
    const modal = await openRemoteConfiguration(page);

    await captureKey(page, modal, 'add-team-1', 'a');
    await captureKey(page, modal, 'revert-team-1', 'q');
    await captureKey(page, modal, 'add-team-2', 'b');
    await captureKey(page, modal, 'revert-team-2', 'w');

    await saveAndStartMatch(page);
    await scoreWithWatchKeys(page);
  });

  test('modal footer lays out all actions on one row without overlap', async ({ page }) => {
    const modal = await openRemoteConfiguration(page);

    const names = [/^clear/i, /^reset/i, /use watch keys/i, /^cancel$/i, /^save$/i];
    const buttons = names.map((name) => modal.getByRole('button', { name }));
    await Promise.all(buttons.map((button) => expect(button).toBeVisible()));
    const measured = await Promise.all(buttons.map((button) => button.boundingBox()));
    const boxes = measured.map((box) => {
      expect(box).not.toBeNull();
      return box!;
    });

    // Same row: vertical centers within half a button height of each other.
    const centers = boxes.map((box) => box.y + box.height / 2);
    for (const center of centers) {
      expect(Math.abs(center - centers[0]!)).toBeLessThan(boxes[0]!.height / 2);
    }

    // Left-to-right order with no horizontal overlap.
    for (let index = 1; index < boxes.length; index += 1) {
      const previous = boxes[index - 1]!;
      expect(boxes[index]!.x).toBeGreaterThanOrEqual(previous.x + previous.width - 0.5);
    }
  });

  test('"Use watch keys" applies the preset and scores in an active match', async ({ page }) => {
    const modal = await openRemoteConfiguration(page);

    const useWatchKeys = modal.getByRole('button', { name: /use watch keys/i });
    await expect(useWatchKeys).toBeEnabled();
    await useWatchKeys.focus();
    await expect(useWatchKeys).toBeFocused();
    await page.keyboard.press('Enter');

    await expect(modal.getByTestId('remote-binding-add-team-1')).toContainText('A');
    await expect(modal.getByTestId('remote-binding-revert-team-1')).toContainText('Q');
    await expect(modal.getByTestId('remote-binding-add-team-2')).toContainText('B');
    await expect(modal.getByTestId('remote-binding-revert-team-2')).toContainText('W');

    await saveAndStartMatch(page);
    await scoreWithWatchKeys(page);
  });
});
