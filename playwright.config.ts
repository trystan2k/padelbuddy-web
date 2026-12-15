import { defineConfig, devices } from '@playwright/test';

export default defineConfig({
  testDir: './e2e',
  fullyParallel: false,
  forbidOnly: !!process.env.CI,
  retries: process.env.CI ? 2 : 0,
  workers: process.env.CI ? 1 : 3,
  reporter: [
    ['html', { outputFolder: 'playwright-report/html' }],
    ['json', { outputFile: 'playwright-report/results.json' }]
  ],
  outputDir: 'playwright-report/test-results',
  use: {
    baseURL: 'http://localhost:4000',
    // The production build registers a service worker; no E2E test covers it and it
    // stalls fixture teardown on WebKit.
    serviceWorkers: 'block',
    trace: 'on-first-retry',
    screenshot: 'off',
    video: 'retain-on-failure'
  },
  projects: [
    {
      name: 'chromium',
      use: { ...devices['Desktop Chrome'] }
    },
    {
      name: 'webkit',
      use: { ...devices['Desktop Safari'] }
    }
  ],
  webServer: {
    // Serve the production build: the dev server compiles on first request, which made
    // the first test of each worker time out waiting for the setup screen.
    command: 'pnpm build && node scripts/serve-e2e.mjs',
    url: 'http://localhost:4000',
    reuseExistingServer: !process.env.CI,
    timeout: 240 * 1000
  }
});
