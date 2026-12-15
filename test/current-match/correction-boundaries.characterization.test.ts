/**
 * PBW-114 characterization of today's replay, Continue, finalization/archive and cold-start
 * behavior. These tests record what the existing React authority does; they are the agreed
 * fixture base for PBW-118/WP-14 (T-27/T-28). Where today's behavior is a boundary a future
 * team-specific correction must NOT inherit, the test name says so ("boundary:").
 */
import { afterEach, beforeEach, describe, expect, test, vi } from 'vitest';

import { projectMatch } from '@/core/match/replay';
import type { MatchAction, MatchSetup } from '@/core/match/types';
import { undoLastScoringActionForTeam } from '@/lib/current-match/helpers';
import type {
  CurrentMatchLoadResult,
  CurrentMatchPersistence
} from '@/lib/current-match/indexed-db';
import {
  currentMatchSchemaVersion,
  decodeCurrentMatchRecord,
  type CurrentMatchSaveInput
} from '@/lib/current-match/persistence';
import { createCurrentMatchSession } from '@/lib/current-match/session';
import { hydrateCurrentMatchStartup } from '@/lib/current-match/startup';

import {
  createTestSetup,
  repeatAction,
  scorePoints,
  winQuickGame,
  winQuickSet
} from '../core/match/test-helpers';

const { mockSaveMatchHistory } = vi.hoisted(() => ({
  mockSaveMatchHistory: vi.fn<(input: unknown) => Promise<unknown>>()
}));

vi.mock('@/lib/match-history/indexed-db', async (importOriginal) => {
  const actual = await importOriginal<typeof import('@/lib/match-history/indexed-db')>();

  return { ...actual, saveMatchHistory: mockSaveMatchHistory };
});

const matchId = 'pbw-114';
const startedAt = 1_700_000_000_000;

// --- Agreed fixtures (T-27/T-28 input) ------------------------------------------------------
// Valid cross-game / cross-set correction: removing a point from an earlier game must reflow
// every later retained event in order.
const fixtures = {
  /** 15-15 in game 1. A− => 0-15 ; B− => 15-0. */
  fifteenAll: scorePoints('team-1', 'team-2'),
  /** Team 1 wins game 1, then team 2 scores one point in game 2. */
  crossGame: [...winQuickGame('team-1'), ...scorePoints('team-2')],
  /** Team 1 wins set 1 (6-0) and team 2 scores one point in set 2 (best-of-3, active). */
  crossSet: [...winQuickSet('team-1'), ...scorePoints('team-2')],
  /** 6-6 then 3-3 in the tie-break. */
  tiebreak: [
    ...Array.from({ length: 6 }, () => [
      ...winQuickGame('team-1'),
      ...winQuickGame('team-2')
    ]).flat(),
    ...scorePoints('team-1', 'team-2', 'team-1', 'team-2', 'team-1', 'team-2')
  ]
} satisfies Record<string, MatchAction[]>;

describe('PBW-114 ordered replay (CORR-01)', () => {
  test('A− at 15-15 replays to 0-15; B− replays to 15-0, other event order retained', () => {
    const setup = createTestSetup();
    const afterTeam1 = undoLastScoringActionForTeam(fixtures.fifteenAll, 'team-1');
    const afterTeam2 = undoLastScoringActionForTeam(fixtures.fifteenAll, 'team-2');

    expect(afterTeam1).toEqual(scorePoints('team-2'));
    expect(afterTeam2).toEqual(scorePoints('team-1'));
    expect(projectMatch(setup, afterTeam1).derived.scoreDisplay).toEqual({
      kind: 'standard',
      points: { 'team-1': '0', 'team-2': '15' }
    });
    expect(projectMatch(setup, afterTeam2).derived.scoreDisplay).toEqual({
      kind: 'standard',
      points: { 'team-1': '15', 'team-2': '0' }
    });
  });

  test('cross-game: removing the game-winning point reopens game 1 and the later point lands in it', () => {
    const setup = createTestSetup();
    const next = undoLastScoringActionForTeam(fixtures.crossGame, 'team-1');
    const projection = projectMatch(setup, next);

    expect(next).toHaveLength(fixtures.crossGame.length - 1);
    expect(projection.state.actionCount).toBe(next.length);
    expect(projection.state.sets[0]).toMatchObject({
      games: { 'team-1': 0, 'team-2': 0 },
      game: { points: { 'team-1': 3, 'team-2': 1 } }
    });
  });

  test('cross-set: removing the set-winning point reopens set 1 and drops the pending set 2', () => {
    const setup = createTestSetup();
    const next = undoLastScoringActionForTeam(fixtures.crossSet, 'team-1');
    const projection = projectMatch(setup, next);

    expect(projection.state.sets).toHaveLength(1);
    expect(projection.state.sets[0]).toMatchObject({ completed: false, index: 1 });
    expect(projection.state.actionCount).toBe(next.length);
  });

  test('tie-break: removal keeps the tie-break active and every other point counted', () => {
    const setup = createTestSetup();
    const next = undoLastScoringActionForTeam(fixtures.tiebreak, 'team-2');
    const projection = projectMatch(setup, next);

    expect(projection.state.actionCount).toBe(next.length);
    expect(projection.derived.scoreDisplay).toEqual({
      kind: 'tiebreak',
      points: { 'team-1': 3, 'team-2': 2 }
    });
  });

  test('replay is deterministic for identical setup and history', () => {
    const setup = createTestSetup();

    expect(projectMatch(setup, fixtures.tiebreak)).toEqual(projectMatch(setup, fixtures.tiebreak));
  });

  test('no eligible point: removal for a team without events leaves history unchanged', () => {
    expect(undoLastScoringActionForTeam(scorePoints('team-2'), 'team-1')).toEqual(
      scorePoints('team-2')
    );
  });
});

describe('PBW-114 retained history that cannot replay', () => {
  test('boundary: extra points after the winning point are stored but replay silently ignores them', () => {
    const setup = createTestSetup({ format: 'best-of-1' });
    const history = [...winQuickSet('team-1'), ...scorePoints('team-2', 'team-2')];
    const projection = projectMatch(setup, history);

    // Replay drops the 2 trailing events with no error, no signal, no confirmation.
    expect(projection.derived.status).toBe('completed');
    expect(projection.state.actionCount).toBe(winQuickSet('team-1').length);
    expect(projection.state.actionCount).toBeLessThan(history.length);
  });

  test('boundary: such a record still decodes ok (no admissibility validation on load)', () => {
    const setup = createTestSetup({ format: 'best-of-1' });
    const result = decodeCurrentMatchRecord({
      schemaVersion: currentMatchSchemaVersion,
      matchId,
      setup,
      actions: [...winQuickSet('team-1'), ...scorePoints('team-2')],
      startedAt,
      finishedAt: startedAt + 1000
    });

    expect(result.status).toBe('ok');
  });

  test('removing any single point from a valid history never strands a later point (all prefixes, both teams)', () => {
    const setup = createTestSetup();
    const full = [...fixtures.tiebreak, ...winQuickGame('team-1'), ...fixtures.crossSet];

    for (let length = 1; length <= full.length; length += 1) {
      for (const teamId of ['team-1', 'team-2'] as const) {
        const next = undoLastScoringActionForTeam(full.slice(0, length), teamId);

        expect(projectMatch(setup, next).state.actionCount).toBe(next.length);
      }
    }
  });

  test('boundary: Continue reinterprets a deciding super-tiebreak as a standard set on replay', async () => {
    const setup = createTestSetup({
      format: 'best-of-3',
      decidingSetSuperTiebreak: true,
      superTiebreakTargetPoints: 7
    });
    const history = [
      ...winQuickSet('team-1'),
      ...winQuickSet('team-2'),
      ...repeatAction('team-1', 7)
    ];
    const before = projectMatch(setup, history);
    const { persistence } = createPersistenceStub();
    const session = createCurrentMatchSession({
      matchId,
      setup,
      actions: history,
      startedAt,
      finishedAt: startedAt + 1000,
      persistence
    });

    const after = await session.continuePlaying();

    expect(before.state.sets[2]).toMatchObject({ mode: 'super-tiebreak', completed: true });
    expect(after.projection.state.sets[2]).toMatchObject({ mode: 'standard' });
    expect(after.projection.derived.status).toBe('in-progress');
    expect(after.projection.state.actionCount).toBe(history.length);
  });

  test('no existing confirmation hook: team undo has no confirm step (authority confirmation = none today)', async () => {
    const { persistence, saveCurrentMatchMock } = createPersistenceStub();
    const session = createCurrentMatchSession({
      matchId,
      setup: createTestSetup(),
      actions: fixtures.crossGame,
      startedAt,
      persistence
    });

    await session.undoScoreActionForTeam('team-1');

    // Commit happens in one call, even though it crosses a game boundary.
    expect(saveCurrentMatchMock).toHaveBeenCalledTimes(1);
  });
});

describe('PBW-114 Continue, finalization and archive', () => {
  beforeEach(() => {
    mockSaveMatchHistory.mockReset();
    mockSaveMatchHistory.mockResolvedValue({});
    vi.stubGlobal('indexedDB', {});
  });

  afterEach(() => {
    vi.unstubAllGlobals();
  });

  test('natural completion archives once with finishedAt (fire-and-forget, needs indexedDB)', async () => {
    const setup = createTestSetup({ format: 'best-of-1' });
    const actions = winQuickSet('team-1').slice(0, -1);
    const { persistence } = createPersistenceStub();
    const session = createCurrentMatchSession({ matchId, setup, actions, startedAt, persistence });

    const snapshot = await session.scorePoint('team-1');

    expect(typeof snapshot.finishedAt).toBe('number');
    expect(mockSaveMatchHistory).toHaveBeenCalledTimes(1);
  });

  test('boundary: team undo on a finished match reopens it and the archive entry is NOT removed', async () => {
    const setup = createTestSetup({ format: 'best-of-1' });
    const { persistence, saveCurrentMatchMock } = createPersistenceStub();
    const session = createCurrentMatchSession({
      matchId,
      setup,
      actions: winQuickSet('team-1'),
      startedAt,
      finishedAt: startedAt + 1000,
      persistence
    });

    const snapshot = await session.undoScoreActionForTeam('team-1');

    expect(snapshot.projection.derived.status).toBe('in-progress');
    expect(snapshot.finishedAt).toBeUndefined();
    expect(saveCurrentMatchMock.mock.calls.at(-1)?.[0]).not.toHaveProperty('finishedAt');
    // No archive delete/rollback exists: the earlier archived record is now stale.
    expect(mockSaveMatchHistory).not.toHaveBeenCalled();
  });

  test('boundary: team undo on a manually finished (still in-progress) match silently drops finishedAt', async () => {
    const setup = createTestSetup();
    const { persistence } = createPersistenceStub();
    const session = createCurrentMatchSession({
      matchId,
      setup,
      actions: scorePoints('team-1', 'team-2'),
      startedAt,
      finishedAt: startedAt + 1000,
      persistence
    });

    const snapshot = await session.undoScoreActionForTeam('team-1');

    expect(snapshot.finishedAt).toBeUndefined();
  });

  test('Continue replaces setup with an uncapped copy and keeps retained history', async () => {
    const setup = createTestSetup({ format: 'best-of-1' });
    const actions = winQuickSet('team-1');
    const { persistence } = createPersistenceStub();
    const session = createCurrentMatchSession({
      matchId,
      setup,
      actions,
      startedAt,
      finishedAt: startedAt + 1000,
      persistence
    });

    const snapshot = await session.continuePlaying();

    expect(snapshot.setup.setCap).toBeNull();
    expect(snapshot.actions).toEqual(actions);
    expect(snapshot.finishedAt).toBeUndefined();
    expect(snapshot.projection.derived.status).toBe('in-progress');
  });

  test('boundary: after Continue the setup change is irreversible, so correction replays under the uncapped setup', async () => {
    const setup = createTestSetup({ format: 'best-of-1' });
    const { persistence } = createPersistenceStub();
    const session = createCurrentMatchSession({
      matchId,
      setup,
      actions: winQuickSet('team-1'),
      startedAt,
      finishedAt: startedAt + 1000,
      persistence
    });

    await session.continuePlaying();
    const snapshot = await session.undoScoreActionForTeam('team-1');

    expect(snapshot.setup.setCap).toBeNull();
  });

  test('persistence failure leaves the in-memory snapshot unchanged and the queue usable', async () => {
    const setup = createTestSetup();
    const saveCurrentMatchMock = vi
      .fn<(input: CurrentMatchSaveInput) => Promise<never>>()
      .mockRejectedValueOnce(new Error('quota'))
      .mockResolvedValue(undefined as never);
    const session = createCurrentMatchSession({
      matchId,
      setup,
      actions: fixtures.fifteenAll,
      startedAt,
      persistence: {
        saveCurrentMatch: saveCurrentMatchMock,
        loadCurrentMatch: vi.fn<() => Promise<CurrentMatchLoadResult>>(),
        clearCurrentMatch: vi.fn<() => Promise<void>>()
      }
    });

    await expect(session.undoScoreActionForTeam('team-1')).rejects.toThrow('quota');
    expect(session.getSnapshot().actions).toEqual(fixtures.fifteenAll);

    const retry = await session.undoScoreActionForTeam('team-1');

    expect(retry.actions).toEqual(scorePoints('team-2'));
  });

  test('concurrent manual score and team undo are serialized in call order', async () => {
    const { persistence } = createPersistenceStub();
    const session = createCurrentMatchSession({
      matchId,
      setup: createTestSetup(),
      actions: fixtures.fifteenAll,
      startedAt,
      persistence
    });

    const [first, second] = await Promise.all([
      session.scorePoint('team-1'),
      session.undoScoreActionForTeam('team-2')
    ]);

    expect(first.actions).toEqual(scorePoints('team-1', 'team-2', 'team-1'));
    expect(second.actions).toEqual(scorePoints('team-1', 'team-1'));
  });
});

describe('PBW-114 cold start with no preparation', () => {
  test('in-progress persisted match resumes via resume-required, finished via ready', async () => {
    const setup: MatchSetup = createTestSetup({ format: 'best-of-1' });

    const inProgress = await hydrateCurrentMatchStartup({
      persistence: loadStub({ actions: fixtures.fifteenAll, setup })
    });
    const finished = await hydrateCurrentMatchStartup({
      persistence: loadStub({ actions: winQuickSet('team-1'), setup, finishedAt: startedAt + 1 })
    });

    expect(inProgress.status).toBe('resume-required');
    expect(finished.status).toBe('ready');
  });

  test('boundary: a manually finished match with an in-progress score resumes as resume-required, not ready', async () => {
    const result = await hydrateCurrentMatchStartup({
      persistence: loadStub({
        actions: fixtures.fifteenAll,
        setup: createTestSetup(),
        finishedAt: startedAt + 1
      })
    });

    expect(result.status).toBe('resume-required');
  });

  test('empty store gives no-match; corrupt payload gives corrupt (no guessed match identity)', async () => {
    const empty = await hydrateCurrentMatchStartup({
      persistence: withLoadResult({ status: 'empty' })
    });
    const corrupt = await hydrateCurrentMatchStartup({
      persistence: withLoadResult({ status: 'corrupt', message: 'bad' })
    });

    expect(empty.status).toBe('no-match');
    expect(corrupt.status).toBe('corrupt');
  });

  test('boundary: stored actions carry no event id, timestamp or revision', () => {
    const result = decodeCurrentMatchRecord({
      schemaVersion: currentMatchSchemaVersion,
      matchId,
      setup: createTestSetup(),
      actions: [{ type: 'score-point', teamId: 'team-1', id: 'x', at: 1, revision: 9 }],
      startedAt
    });

    expect(result).toMatchObject({ status: 'ok' });
    expect(result.status === 'ok' ? result.record.actions : null).toStrictEqual([
      { type: 'score-point', teamId: 'team-1' }
    ]);
  });
});

function withLoadResult(result: CurrentMatchLoadResult): CurrentMatchPersistence {
  return {
    saveCurrentMatch: vi.fn<CurrentMatchPersistence['saveCurrentMatch']>(),
    clearCurrentMatch: vi.fn<() => Promise<void>>(),
    loadCurrentMatch: async () => result
  };
}

function loadStub(input: {
  actions: MatchAction[];
  setup: MatchSetup;
  finishedAt?: number;
}): CurrentMatchPersistence {
  return {
    saveCurrentMatch: vi.fn<CurrentMatchPersistence['saveCurrentMatch']>(),
    clearCurrentMatch: vi.fn<() => Promise<void>>(),
    loadCurrentMatch: async () => ({
      status: 'ok',
      record: {
        schemaVersion: currentMatchSchemaVersion,
        matchId,
        setup: input.setup,
        actions: input.actions,
        startedAt,
        ...(typeof input.finishedAt === 'number' ? { finishedAt: input.finishedAt } : {})
      }
    })
  };
}

function createPersistenceStub(): {
  persistence: CurrentMatchPersistence;
  saveCurrentMatchMock: ReturnType<typeof vi.fn>;
} {
  const saveCurrentMatchMock = vi.fn<CurrentMatchPersistence['saveCurrentMatch']>(
    async ({ matchId: id = 'current-match', setup, actions, startedAt: started, finishedAt }) => ({
      schemaVersion: currentMatchSchemaVersion,
      matchId: id,
      setup,
      actions,
      startedAt: started ?? Date.now(),
      ...(typeof finishedAt === 'number' ? { finishedAt } : {})
    })
  );

  return {
    persistence: {
      saveCurrentMatch: saveCurrentMatchMock,
      loadCurrentMatch: vi.fn<() => Promise<CurrentMatchLoadResult>>(),
      clearCurrentMatch: vi.fn<() => Promise<void>>()
    },
    saveCurrentMatchMock
  };
}
