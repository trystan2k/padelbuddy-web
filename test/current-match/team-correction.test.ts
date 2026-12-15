/**
 * PBW-118 contract tests for `session.undoScoreActionForTeam` (the watch A−/B− correction is the
 * manual team undo). Persistence is an in-memory fake holding the encoded record so reloads go
 * through `hydrateCurrentMatchStartup` exactly like a cold start. Pure replay semantics are
 * already proven by the PBW-114 characterization; these tests pin persisted records,
 * atomicity and ordering.
 */
import { afterEach, beforeEach, describe, expect, test, vi } from 'vitest';

import type { MatchAction, MatchSetup, MatchTeamId } from '@/core/match/types';
import type {
  CurrentMatchLoadResult,
  CurrentMatchPersistence
} from '@/lib/current-match/indexed-db';
import {
  createCurrentMatchRecord,
  decodeCurrentMatchRecord,
  type CurrentMatchRecord,
  type CurrentMatchSaveInput
} from '@/lib/current-match/persistence';
import {
  createCurrentMatchSession,
  type CurrentMatchSessionSnapshot
} from '@/lib/current-match/session';
import { hydrateCurrentMatchStartup } from '@/lib/current-match/startup';
import { createMatchHistoryRecord } from '@/lib/match-history/persistence';

import {
  createTestSetup,
  scorePoints,
  winQuickGame,
  winQuickSet
} from '../core/match/test-helpers';

const { archive, mockSaveMatchHistory, mockDeleteMatchHistory } = vi.hoisted(() => ({
  archive: new Map<string, unknown>(),
  mockSaveMatchHistory: vi.fn<(input: unknown) => Promise<unknown>>(),
  mockDeleteMatchHistory: vi.fn<(matchId: string) => Promise<void>>()
}));

vi.mock('@/lib/match-history/indexed-db', async (importOriginal) => {
  const actual = await importOriginal<typeof import('@/lib/match-history/indexed-db')>();

  return {
    ...actual,
    saveMatchHistory: mockSaveMatchHistory,
    deleteMatchHistory: mockDeleteMatchHistory,
    loadMatchHistoryById: async (id: string) => archive.get(id),
    listMatchHistory: async () => [...archive.values()]
  };
});

const matchId = 'pbw-118';
const startedAt = 1_700_000_000_000;
const finishedAt = startedAt + 1000;

const fixtures = {
  fifteenAll: scorePoints('team-1', 'team-2'),
  crossGame: [...winQuickGame('team-1'), ...scorePoints('team-2')],
  crossSet: [...winQuickSet('team-1'), ...scorePoints('team-2')],
  tiebreak: [
    ...Array.from({ length: 6 }, () => [
      ...winQuickGame('team-1'),
      ...winQuickGame('team-2')
    ]).flat(),
    ...scorePoints('team-1', 'team-2', 'team-1', 'team-2', 'team-1', 'team-2')
  ]
} satisfies Record<string, MatchAction[]>;

/** Removes the last event for `teamId` — independent reference for the expected retained order. */
function withoutLastPointOf(actions: MatchAction[], teamId: MatchTeamId): MatchAction[] {
  const index = actions.findLastIndex((action) => action.teamId === teamId);

  return actions.filter((_, i) => i !== index);
}

interface FakeStore {
  persistence: CurrentMatchPersistence;
  save: ReturnType<typeof vi.fn<CurrentMatchPersistence['saveCurrentMatch']>>;
  /** Stored (structured-cloned) record, as a real store would hold it. */
  stored(): CurrentMatchRecord | null;
  failNextSave(error: Error): void;
}

function createFakeStore(initial?: CurrentMatchSaveInput): FakeStore {
  let record: CurrentMatchRecord | null = initial
    ? structuredClone(createCurrentMatchRecord(initial))
    : null;
  let nextError: Error | null = null;

  const save = vi.fn<CurrentMatchPersistence['saveCurrentMatch']>(async (input) => {
    if (nextError) {
      const error = nextError;

      nextError = null;
      throw error;
    }

    record = structuredClone(createCurrentMatchRecord(input));

    return record;
  });

  return {
    persistence: {
      saveCurrentMatch: save,
      loadCurrentMatch: async (): Promise<CurrentMatchLoadResult> =>
        record
          ? decodeCurrentMatchRecord(structuredClone(record)).status === 'ok'
            ? { status: 'ok', record: structuredClone(record) }
            : { status: 'corrupt', message: 'corrupt' }
          : { status: 'empty' },
      clearCurrentMatch: async () => {
        record = null;
      }
    },
    save,
    stored: () => (record ? structuredClone(record) : null),
    failNextSave: (error) => {
      nextError = error;
    }
  };
}

function open(input: {
  setup?: MatchSetup;
  actions: MatchAction[];
  finishedAt?: number;
}): FakeStore & { session: ReturnType<typeof createCurrentMatchSession> } {
  const setup = input.setup ?? createTestSetup();
  const saveInput: CurrentMatchSaveInput = {
    matchId,
    setup,
    actions: input.actions,
    startedAt,
    ...(typeof input.finishedAt === 'number' ? { finishedAt: input.finishedAt } : {})
  };
  const store = createFakeStore(saveInput);
  const session = createCurrentMatchSession({
    matchId,
    setup,
    actions: input.actions,
    startedAt,
    ...(typeof input.finishedAt === 'number' ? { finishedAt: input.finishedAt } : {}),
    persistence: store.persistence
  });

  return { ...store, session };
}

const bestOfOne = (): MatchSetup => createTestSetup({ format: 'best-of-1' });

type Op = { kind: 'score' | 'undo'; teamId: MatchTeamId };

function run(session: ReturnType<typeof createCurrentMatchSession>, op: Op) {
  return op.kind === 'score'
    ? session.scorePoint(op.teamId)
    : session.undoScoreActionForTeam(op.teamId);
}

/** Cold start from the fake store; returns the hydrated snapshot. */
async function reload(store: FakeStore): Promise<CurrentMatchSessionSnapshot> {
  const result = await hydrateCurrentMatchStartup({ persistence: store.persistence });

  if (result.status !== 'ready' && result.status !== 'resume-required') {
    throw new Error(`unexpected startup status ${result.status}`);
  }

  return result.match.snapshot;
}

describe('PBW-118 team correction: both teams at 15-15', () => {
  test.each([
    ['team-1', scorePoints('team-2'), { 'team-1': '0', 'team-2': '15' }],
    ['team-2', scorePoints('team-1'), { 'team-1': '15', 'team-2': '0' }]
  ] as const)(
    '%s− removes only that team’s latest point and persists it',
    async (teamId, expected, points) => {
      const store = open({ actions: fixtures.fifteenAll });
      const { session } = store;

      const snapshot = await session.undoScoreActionForTeam(teamId);

      expect(snapshot.actions).toEqual(expected);
      expect(snapshot.projection.derived.scoreDisplay).toEqual({ kind: 'standard', points });
      expect(store.save).toHaveBeenCalledTimes(1);
      expect(store.stored()?.actions).toStrictEqual(expected);
      expect(store.stored()?.finishedAt).toBeUndefined();
    }
  );
});

describe('PBW-118 team correction: replay keeps ordered events across boundaries', () => {
  test.each(
    (['crossGame', 'crossSet', 'tiebreak'] as const).flatMap((name) =>
      (['team-1', 'team-2'] as const).map((teamId) => [name, teamId] as const)
    )
  )('%s with %s−: exact retained order persisted and equal after reload', async (name, teamId) => {
    const history = fixtures[name];
    const expected = withoutLastPointOf(history, teamId);
    const store = open({ actions: history });

    const snapshot = await store.session.undoScoreActionForTeam(teamId);
    const reloaded = await reload(store);

    expect(snapshot.actions).toEqual(expected);
    expect(store.stored()?.actions).toStrictEqual(expected);
    expect(snapshot.projection.state.actionCount).toBe(expected.length);
    expect(reloaded.actions).toEqual(snapshot.actions);
    expect(reloaded.projection).toEqual(snapshot.projection);
    expect(reloaded.finishedAt).toBe(snapshot.finishedAt);
  });

  test.each([
    {
      name: 'crossGame A−: game 1 reopens at 40-15, no game won',
      history: 'crossGame',
      teamId: 'team-1',
      activeSetIndex: 1,
      sets: [
        {
          index: 1,
          completed: false,
          games: { 'team-1': 0, 'team-2': 0 },
          game: { points: { 'team-1': 3, 'team-2': 1 } }
        }
      ],
      setsWon: { 'team-1': 0, 'team-2': 0 },
      display: { kind: 'standard', points: { 'team-1': '40', 'team-2': '15' } }
    },
    {
      name: 'crossGame B−: game 1 stays won, new game is 0-0',
      history: 'crossGame',
      teamId: 'team-2',
      activeSetIndex: 1,
      sets: [
        {
          index: 1,
          completed: false,
          games: { 'team-1': 1, 'team-2': 0 },
          game: { points: { 'team-1': 0, 'team-2': 0 } }
        }
      ],
      setsWon: { 'team-1': 0, 'team-2': 0 },
      display: { kind: 'standard', points: { 'team-1': '0', 'team-2': '0' } }
    },
    {
      name: 'crossSet A−: set 1 reopens at 5-0 with 40-15, no set 2',
      history: 'crossSet',
      teamId: 'team-1',
      activeSetIndex: 1,
      sets: [
        {
          index: 1,
          completed: false,
          games: { 'team-1': 5, 'team-2': 0 },
          game: { points: { 'team-1': 3, 'team-2': 1 } }
        }
      ],
      setsWon: { 'team-1': 0, 'team-2': 0 },
      display: { kind: 'standard', points: { 'team-1': '40', 'team-2': '15' } }
    },
    {
      name: 'crossSet B−: set 1 stays won 6-0, set 2 is open at 0-0',
      history: 'crossSet',
      teamId: 'team-2',
      activeSetIndex: 2,
      sets: [
        { index: 1, completed: true, winner: 'team-1', games: { 'team-1': 6, 'team-2': 0 } },
        {
          index: 2,
          completed: false,
          games: { 'team-1': 0, 'team-2': 0 },
          game: { points: { 'team-1': 0, 'team-2': 0 } }
        }
      ],
      setsWon: { 'team-1': 1, 'team-2': 0 },
      display: { kind: 'standard', points: { 'team-1': '0', 'team-2': '0' } }
    }
  ] as const)('$name (literal projection, before and after reload)', async (expected) => {
    const store = open({ actions: fixtures[expected.history] });

    const snapshot = await store.session.undoScoreActionForTeam(expected.teamId);
    const reloaded = await reload(store);

    for (const { state, derived } of [snapshot.projection, reloaded.projection]) {
      expect(state.sets).toHaveLength(expected.sets.length);
      expect(state.sets).toMatchObject(expected.sets);
      expect(derived.activeSetIndex).toBe(expected.activeSetIndex);
      expect(derived.setsWon).toEqual(expected.setsWon);
      expect(derived.scoreDisplay).toEqual(expected.display);
      expect(derived.status).toBe('in-progress');
    }
  });

  test('tie-break stays a tie-break after A− and B−', async () => {
    const { session } = open({ actions: fixtures.tiebreak });

    const afterA = await session.undoScoreActionForTeam('team-1');
    const afterB = await session.undoScoreActionForTeam('team-2');

    expect(afterA.projection.derived.scoreDisplay).toEqual({
      kind: 'tiebreak',
      points: { 'team-1': 2, 'team-2': 3 }
    });
    expect(afterB.projection.derived.scoreDisplay).toEqual({
      kind: 'tiebreak',
      points: { 'team-1': 2, 'team-2': 2 }
    });
  });
});

describe('PBW-118 team correction: no eligible point', () => {
  test.each(['team-1', 'team-2'] as const)(
    '%s− with no point of that team writes nothing and keeps the snapshot identical',
    async (teamId) => {
      const other: MatchTeamId = teamId === 'team-1' ? 'team-2' : 'team-1';
      const store = open({ actions: scorePoints(other) });
      const before = store.session.getSnapshot();
      const storedBefore = store.stored();

      const result = await store.session.undoScoreActionForTeam(teamId);

      expect(result).toBe(before);
      expect(store.session.getSnapshot()).toBe(before);
      expect(store.save).not.toHaveBeenCalled();
      expect(store.stored()).toEqual(storedBefore);
    }
  );

  test('empty history writes nothing', async () => {
    const store = open({ actions: [] });

    await store.session.undoScoreActionForTeam('team-1');

    expect(store.save).not.toHaveBeenCalled();
  });
});

describe('PBW-118 team correction: failed write', () => {
  test('snapshot and stored record unchanged, retry succeeds, reload equals pre-failure', async () => {
    const store = open({ actions: fixtures.crossGame });
    const before = store.session.getSnapshot();
    const storedBefore = store.stored();

    store.failNextSave(new Error('quota'));
    await expect(store.session.undoScoreActionForTeam('team-2')).rejects.toThrow('quota');

    expect(store.session.getSnapshot()).toBe(before);
    expect(store.stored()).toEqual(storedBefore);
    expect((await reload(store)).actions).toEqual(fixtures.crossGame);

    const retry = await store.session.undoScoreActionForTeam('team-2');

    expect(retry.actions).toEqual(withoutLastPointOf(fixtures.crossGame, 'team-2'));
    expect(store.stored()?.actions).toStrictEqual(retry.actions);
    expect((await reload(store)).actions).toEqual(retry.actions);
  });

  test('a failed write does not block queued later corrections', async () => {
    const store = open({ actions: fixtures.fifteenAll });

    store.failNextSave(new Error('disk'));
    const [first, second] = await Promise.allSettled([
      store.session.undoScoreActionForTeam('team-1'),
      store.session.undoScoreActionForTeam('team-2')
    ]);

    expect(first.status).toBe('rejected');
    expect(second.status).toBe('fulfilled');
    expect(store.stored()?.actions).toStrictEqual(scorePoints('team-1'));
    expect((await reload(store)).actions).toEqual(scorePoints('team-1'));
  });
});

describe('PBW-118 team correction: finished, archived and post-Continue parity with manual undo', () => {
  beforeEach(() => {
    archive.clear();
    mockSaveMatchHistory.mockReset();
    mockSaveMatchHistory.mockResolvedValue({});
    mockDeleteMatchHistory.mockReset();
    mockDeleteMatchHistory.mockResolvedValue(undefined);
    vi.stubGlobal('indexedDB', {});
  });

  afterEach(() => {
    vi.unstubAllGlobals();
  });

  function expectArchiveUntouched(archived: unknown) {
    expect(archive.get(matchId)).toEqual(archived);
    expect(archive.size).toBe(1);
    expect(mockSaveMatchHistory).not.toHaveBeenCalled();
    expect(mockDeleteMatchHistory).not.toHaveBeenCalled();
  }

  async function parity(
    prepare: (input: ReturnType<typeof open>) => Promise<unknown>,
    input: { setup: MatchSetup; actions: MatchAction[]; finishedAt: number },
    lastTeam: MatchTeamId
  ) {
    const manual = open(input);
    const team = open(input);
    const archived = createMatchHistoryRecord({
      matchId,
      setup: input.setup,
      actions: input.actions,
      startedAt,
      finishedAt: input.finishedAt
    });

    archive.set(matchId, structuredClone(archived));
    await prepare(manual);
    await prepare(team);
    mockSaveMatchHistory.mockClear();

    const manualSnapshot = await manual.session.undoScoreAction();
    const teamSnapshot = await team.session.undoScoreActionForTeam(lastTeam);

    return { manual, team, manualSnapshot, teamSnapshot, archived };
  }

  test('natural finish: reopens like manual undo, finishedAt cleared, archive untouched', async () => {
    const { manual, team, manualSnapshot, teamSnapshot, archived } = await parity(
      async () => undefined,
      { setup: bestOfOne(), actions: winQuickSet('team-1'), finishedAt },
      'team-1'
    );

    expect(teamSnapshot.actions).toEqual(manualSnapshot.actions);
    expect(teamSnapshot.projection).toEqual(manualSnapshot.projection);
    expect(teamSnapshot.projection.derived.status).toBe('in-progress');
    expect(teamSnapshot.finishedAt).toBeUndefined();
    expect(team.stored()).toEqual(manual.stored());
    expect(team.stored()?.finishedAt).toBeUndefined();
    expectArchiveUntouched(archived);
    expect(await reload(team)).toEqual(teamSnapshot);
  });

  test('manually finished in-progress match: finishedAt cleared, same as manual undo', async () => {
    const { manual, team, teamSnapshot, manualSnapshot, archived } = await parity(
      async () => undefined,
      { setup: createTestSetup(), actions: fixtures.fifteenAll, finishedAt },
      'team-2'
    );

    expect(teamSnapshot.actions).toEqual(manualSnapshot.actions);
    expect(teamSnapshot.finishedAt).toBeUndefined();
    expect(team.stored()).toEqual(manual.stored());
    expect(team.stored()?.finishedAt).toBeUndefined();
    expectArchiveUntouched(archived);
  });

  test('after Continue: same result as manual undo under the uncapped setup', async () => {
    const { manual, team, teamSnapshot, manualSnapshot, archived } = await parity(
      (store) => store.session.continuePlaying(),
      { setup: bestOfOne(), actions: winQuickSet('team-1'), finishedAt },
      'team-1'
    );

    expect(teamSnapshot.setup.setCap).toBeNull();
    expect(teamSnapshot.actions).toEqual(manualSnapshot.actions);
    expect(teamSnapshot.projection).toEqual(manualSnapshot.projection);
    expect(team.stored()?.actions).toStrictEqual(manual.stored()?.actions);
    expect(team.stored()?.setup).toEqual(manual.stored()?.setup);
    expect(team.stored()?.finishedAt).toBeUndefined();
    expectArchiveUntouched(archived);
    expect((await reload(team)).projection).toEqual(teamSnapshot.projection);
  });
});

describe('PBW-118 team correction: rapid serialized mixed input', () => {
  const ops: Op[] = Array.from({ length: 24 }, (_, i) => ({
    kind: i % 3 === 2 ? 'undo' : 'score',
    teamId: i % 2 === 0 ? 'team-1' : 'team-2'
  }));

  test('Promise.all of many mixed calls ends in call-order state, equal after reload', async () => {
    const concurrent = open({ actions: fixtures.fifteenAll });
    const sequential = open({ actions: fixtures.fifteenAll });

    const results = await Promise.all(ops.map((op) => run(concurrent.session, op)));

    const expectedSnapshots: CurrentMatchSessionSnapshot[] = [];

    for (const op of ops) {
      // oxlint-disable-next-line no-await-in-loop -- sequential reference run
      expectedSnapshots.push(await run(sequential.session, op));
    }

    expect(results.map((r) => r.actions)).toEqual(expectedSnapshots.map((r) => r.actions));
    expect(concurrent.session.getSnapshot().actions).toEqual(
      sequential.session.getSnapshot().actions
    );
    expect(concurrent.stored()).toEqual(sequential.stored());

    const reloaded = await reload(concurrent);

    expect(reloaded.actions).toEqual(concurrent.session.getSnapshot().actions);
    expect(reloaded.projection).toEqual(concurrent.session.getSnapshot().projection);
  });

  test('explicit call order: score A, B−, A−, score B from 15-15', async () => {
    const store = open({ actions: fixtures.fifteenAll });

    const [one, two, three, four] = await Promise.all([
      store.session.scorePoint('team-1'),
      store.session.undoScoreActionForTeam('team-2'),
      store.session.undoScoreActionForTeam('team-1'),
      store.session.scorePoint('team-2')
    ]);

    expect(one.actions).toEqual(scorePoints('team-1', 'team-2', 'team-1'));
    expect(two.actions).toEqual(scorePoints('team-1', 'team-1'));
    expect(three.actions).toEqual(scorePoints('team-1'));
    expect(four.actions).toEqual(scorePoints('team-1', 'team-2'));
    expect(store.stored()?.actions).toStrictEqual(scorePoints('team-1', 'team-2'));
    expect((await reload(store)).actions).toEqual(scorePoints('team-1', 'team-2'));
  });
});
