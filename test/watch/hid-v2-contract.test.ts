/**
 * PBW-115 HID v2 contract freeze. `watch/contracts/hid-v2.json` is the single source; the C++
 * header must mirror it. The mapper below is a test-side reference only: it is NOT production
 * code and the existing keyboard-aliases behavior stays unchanged.
 */
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';

import { describe, expect, test } from 'vitest';

import { getActionFromKey } from '@/lib/input/keyboard-aliases';

interface ContractAction {
  action: string;
  cppEnum: string;
  usagePage: string;
  usage: string;
  domCode: string;
  downReport: number[];
}

interface Contract {
  usagePage: string;
  reportLength: number;
  actions: ContractAction[];
  neutralReleaseReport: number[];
  rules: Record<string, unknown>;
}

interface KeyInput {
  code: string;
  key?: string;
  repeat?: boolean;
  isComposing?: boolean;
  ctrlKey?: boolean;
  metaKey?: boolean;
  altKey?: boolean;
  shiftKey?: boolean;
}

const contractDir = resolve(process.cwd(), 'watch/contracts');
const contract = JSON.parse(readFileSync(resolve(contractDir, 'hid-v2.json'), 'utf8')) as Contract;
const header = readFileSync(resolve(contractDir, 'hid_v2_fixtures.h'), 'utf8');

const expectedActions = [
  ['ADD_POINT_A', 'AddPointA', '0x04', 'KeyA'],
  ['REMOVE_POINT_A', 'RemovePointA', '0x14', 'KeyQ'],
  ['ADD_POINT_B', 'AddPointB', '0x05', 'KeyB'],
  ['REMOVE_POINT_B', 'RemovePointB', '0x1A', 'KeyW']
] as const;

/** Reference mapper: by `event.code` only; rejects repeat, IME and any modifier. */
function mapHidKeyDown(event: KeyInput): string | null {
  if (event.repeat || event.isComposing) {
    return null;
  }

  if (event.ctrlKey || event.metaKey || event.altKey || event.shiftKey) {
    return null;
  }

  return contract.actions.find((entry) => entry.domCode === event.code)?.action ?? null;
}

function parseHeaderBytes(list: string): number[] {
  return list.split(',').map((token) => Number.parseInt(token.trim(), 16));
}

function parseHeaderFixtures() {
  const pattern = /\{Action::(\w+),\s*(0x[0-9A-Fa-f]+),\s*"(\w+)",\s*\{([^}]*)\}\}/g;

  return [...header.matchAll(pattern)].map((match) => ({
    cppEnum: match[1],
    usage: Number.parseInt(match[2] ?? '', 16),
    domCode: match[3],
    downReport: parseHeaderBytes(match[4] ?? '')
  }));
}

describe('HID v2 contract (JSON)', () => {
  test('lists the four frozen actions with usage page 0x07 and DOM codes', () => {
    expect(contract.usagePage).toBe('0x07');
    expect(
      contract.actions.map((entry) => [entry.action, entry.cppEnum, entry.usage, entry.domCode])
    ).toEqual(expectedActions.map((row) => [...row]));
    expect(contract.actions.every((entry) => entry.usagePage === '0x07')).toBe(true);
  });

  test('down reports are 8-byte boot keyboard payloads: modifiers=0, reserved=0, key=usage', () => {
    expect(contract.reportLength).toBe(8);

    for (const entry of contract.actions) {
      expect(entry.downReport).toHaveLength(8);
      expect(entry.downReport[0]).toBe(0);
      expect(entry.downReport[1]).toBe(0);
      expect(entry.downReport[2]).toBe(Number.parseInt(entry.usage, 16));
      expect(entry.downReport.slice(3)).toEqual([0, 0, 0, 0, 0]);
    }
  });

  test('neutral release report is eight zero bytes', () => {
    expect(contract.neutralReleaseReport).toEqual([0, 0, 0, 0, 0, 0, 0, 0]);
  });

  test('usages, codes and reports are unique', () => {
    expect(new Set(contract.actions.map((entry) => entry.usage)).size).toBe(4);
    expect(new Set(contract.actions.map((entry) => entry.domCode)).size).toBe(4);
    expect(new Set(contract.actions.map((entry) => entry.downReport.join())).size).toBe(4);
  });

  test('declares the rules: no modifiers/repeat/IME, no global Undo, no business ACK', () => {
    expect(contract.rules).toMatchObject({
      mapBy: 'event.code',
      modifiers: 'none',
      autoRepeat: 'ignored',
      imeComposition: 'ignored',
      oneIntentionPerUnmodifiedPress: true,
      globalUndoUMapped: false,
      businessAckField: false
    });
  });

  test('has no ACK or business response field anywhere in the contract', () => {
    const fieldNames = [
      ...Object.keys(contract),
      ...contract.actions.flatMap((entry) => Object.keys(entry))
    ];

    expect(fieldNames.filter((name) => /ack|response|result|revision|matchid/i.test(name))).toEqual(
      []
    );
    expect(contract.rules.businessAckField).toBe(false);
    const headerCode = header.replace(/\/\/.*$/gm, '');

    expect(headerCode).not.toMatch(/\b(ack|response|revision|matchId)\b/i);
  });
});

describe('HID v2 contract (C++ header sync)', () => {
  test('header fixtures mirror the JSON actions, usages, codes and reports in order', () => {
    const fixtures = parseHeaderFixtures();

    expect(fixtures).toHaveLength(contract.actions.length);
    fixtures.forEach((fixture, index) => {
      const entry = contract.actions[index];

      expect(entry).toBeDefined();
      if (!entry) {
        return;
      }

      expect(fixture.cppEnum).toBe(entry.cppEnum);
      expect(fixture.usage).toBe(Number.parseInt(entry.usage, 16));
      expect(fixture.domCode).toBe(entry.domCode);
      expect(fixture.downReport).toEqual(entry.downReport);
    });
  });

  test('header usage page, report length and enum list match the JSON', () => {
    expect(header).toMatch(
      new RegExp(`kUsagePage\\s*=\\s*${contract.usagePage.replace('0x', '0x0*')}\\s*;`, 'i')
    );
    expect(header).toMatch(new RegExp(`kReportLength\\s*=\\s*${contract.reportLength}\\s*;`));

    const enumBody = header.match(/enum class Action[^{]*\{([^}]*)\}/)?.[1] ?? '';
    const names = enumBody
      .split(',')
      .map((name) => name.trim())
      .filter(Boolean);

    expect(names).toEqual(contract.actions.map((entry) => entry.cppEnum));
  });

  test('header neutral release report mirrors the JSON', () => {
    const body = header.match(/kNeutralReleaseReport\s*=\s*\{([^}]*)\}/)?.[1] ?? '';

    expect(parseHeaderBytes(body)).toEqual(contract.neutralReleaseReport);
  });
});

describe('HID v2 reference mapper', () => {
  test.each(expectedActions)(
    '%s: unmodified %s press maps to exactly one action',
    (action, _e, _u, code) => {
      expect(mapHidKeyDown({ code })).toBe(action);
    }
  );

  test('maps by event.code regardless of key value (layout independent)', () => {
    expect(mapHidKeyDown({ code: 'KeyQ', key: 'a' })).toBe('REMOVE_POINT_A');
    expect(mapHidKeyDown({ code: 'KeyA', key: 'q' })).toBe('ADD_POINT_A');
    expect(mapHidKeyDown({ code: 'KeyW', key: 'z' })).toBe('REMOVE_POINT_B');
  });

  test('one press yields one intention: repeat events add nothing', () => {
    const events: KeyInput[] = [
      { code: 'KeyA' },
      { code: 'KeyA', repeat: true },
      { code: 'KeyA', repeat: true }
    ];

    expect(events.map(mapHidKeyDown).filter(Boolean)).toEqual(['ADD_POINT_A']);
  });

  test.each([
    ['repeat', { repeat: true }],
    ['IME composition', { isComposing: true }],
    ['ctrl', { ctrlKey: true }],
    ['meta', { metaKey: true }],
    ['alt', { altKey: true }],
    ['shift', { shiftKey: true }]
  ] as const)('rejects %s', (_label, modifier) => {
    for (const entry of contract.actions) {
      expect(mapHidKeyDown({ code: entry.domCode, ...modifier })).toBeNull();
    }
  });

  test('rejects codes outside the contract, including U and legacy alias keys', () => {
    for (const code of [
      'KeyU',
      'KeyD',
      'KeyR',
      'ArrowLeft',
      'ArrowRight',
      'ArrowUp',
      'Backspace',
      'Delete',
      'Escape',
      'Home',
      'End',
      'PageUp',
      'PageDown',
      'Digit1',
      'Digit2',
      'Numpad1',
      ''
    ]) {
      expect(mapHidKeyDown({ code })).toBeNull();
    }
  });
});

describe('legacy keyboard aliases stay outside the HID mapping and unchanged', () => {
  test('legacy keys keep their existing manual-input behavior', () => {
    expect(getActionFromKey('ArrowLeft')).toBe('add-team-1');
    expect(getActionFromKey('a')).toBe('add-team-1');
    expect(getActionFromKey('ArrowRight')).toBe('add-team-2');
    expect(getActionFromKey('d')).toBe('add-team-2');
    expect(getActionFromKey('u')).toBe('undo');
    expect(getActionFromKey('Backspace')).toBe('undo');
    expect(getActionFromKey('Delete')).toBe('undo');
  });

  test('HID-only letters Q/B/W have no legacy alias', () => {
    expect(getActionFromKey('q')).toBe('unknown');
    expect(getActionFromKey('b')).toBe('unknown');
    expect(getActionFromKey('w')).toBe('unknown');
  });

  test('legacy-only keys (U, arrows, d) are not part of the HID mapping', () => {
    const hidCodes = contract.actions.map((entry) => entry.domCode);

    for (const code of ['KeyU', 'KeyD', 'ArrowLeft', 'ArrowRight', 'Backspace', 'Delete']) {
      expect(hidCodes).not.toContain(code);
    }
  });
});
