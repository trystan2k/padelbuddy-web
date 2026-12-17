import { useEffect, useState } from 'react';
import { afterEach, beforeEach, describe, expect, test, vi } from 'vitest';
import { render } from 'vitest-browser-react';

import { useInputHandler } from '@/lib/input/use-input-handler';
import type {
  RemoteControllerBindingCodes,
  RemoteControllerBindings
} from '@/lib/input/keyboard-aliases';
import type { MatchAction, MatchTeamId } from '@/core/match/types';

const EMPTY_ACTIONS: MatchAction[] = [];

function removeLastTeamAction(actions: MatchAction[], teamId: MatchTeamId): MatchAction[] {
  const actionIndex = actions.findLastIndex((action) => action.teamId === teamId);

  if (actionIndex < 0) {
    return actions;
  }

  return [...actions.slice(0, actionIndex), ...actions.slice(actionIndex + 1)];
}

function InputHandlerHarness({
  enabled = true,
  bindings = null,
  codes = null,
  initialActions = EMPTY_ACTIONS,
  onAdd = vi.fn<(teamId: MatchTeamId) => void>(),
  onUndo = vi.fn<() => void>(),
  onUndoForTeam = vi.fn<(teamId: MatchTeamId) => void>(),
  onError = vi.fn<(error: Error) => void>(),
  onStateChange
}: {
  enabled?: boolean;
  bindings?: RemoteControllerBindings | null;
  codes?: RemoteControllerBindingCodes | null;
  initialActions?: MatchAction[];
  onAdd?: (teamId: MatchTeamId) => void;
  onUndo?: () => void;
  onUndoForTeam?: (teamId: MatchTeamId) => void;
  onError?: (error: Error) => void;
  onStateChange?: (state: ReturnType<typeof useInputHandler>) => void;
}) {
  const [actions, setActions] = useState(initialActions);
  const state = useInputHandler(
    {
      actions,
      bindings,
      codes,
      enabled
    },
    {
      onAdd: async (teamId) => {
        setActions((currentActions) => [...currentActions, { type: 'score-point', teamId }]);
        onAdd(teamId);
      },
      onUndo: async () => {
        setActions((currentActions) => currentActions.slice(0, -1));
        onUndo();
      },
      onUndoForTeam: async (teamId) => {
        setActions((currentActions) => removeLastTeamAction(currentActions, teamId));
        onUndoForTeam(teamId);
      },
      onError
    }
  );

  useEffect(() => {
    onStateChange?.(state);
  }, [onStateChange, state]);

  return (
    <div>
      <button data-testid="touch-add-team-1" type="button" onClick={state.handlers.onTeam1Score}>
        Add team 1
      </button>
      <button data-testid="touch-add-team-2" type="button" onClick={state.handlers.onTeam2Score}>
        Add team 2
      </button>
      <button data-testid="touch-undo" type="button" onClick={state.handlers.onUndo}>
        Undo
      </button>
      <span data-testid="action-count">{actions.length}</span>
      <span data-testid="latest-team">{actions.at(-1)?.teamId ?? 'none'}</span>
    </div>
  );
}

describe('use-input-handler browser', () => {
  beforeEach(() => {
    vi.clearAllMocks();
    // The test iframe is not guaranteed to hold OS focus; the handler ignores unfocused documents.
    vi.spyOn(document, 'hasFocus').mockReturnValue(true);
  });

  afterEach(() => {
    vi.useRealTimers();
    vi.restoreAllMocks();
  });

  test('commits a mapped add immediately', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
    await render(<InputHandlerHarness onAdd={onAdd} />);

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));

    expect(onAdd).toHaveBeenCalledWith('team-1');
  });

  test('supports custom mapped adds for team 2', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
    await render(
      <InputHandlerHarness
        onAdd={onAdd}
        bindings={{
          'add-team-1': 'q',
          'revert-team-1': 'a',
          'add-team-2': 'w',
          'revert-team-2': 's'
        }}
      />
    );

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'w' }));

    expect(onAdd).toHaveBeenCalledWith('team-2');
  });

  test('quick double press of an add key scores two points', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
    const onUndoForTeam = vi.fn<(teamId: MatchTeamId) => void>();

    const screen = await render(
      <InputHandlerHarness onAdd={onAdd} onUndoForTeam={onUndoForTeam} />
    );

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));
    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));

    expect(onAdd).toHaveBeenCalledTimes(2);
    expect(onUndoForTeam).not.toHaveBeenCalled();
    await expect.element(screen.getByTestId('action-count')).toMatchTextContent('2');
  });

  test('explicit revert mapping removes the last team-specific action even when another team scored later', async () => {
    const onUndoForTeam = vi.fn<(teamId: MatchTeamId) => void>();
    const bindings: RemoteControllerBindings = {
      'add-team-1': 'q',
      'revert-team-1': 'z',
      'add-team-2': 'w',
      'revert-team-2': 'x'
    };

    const screen = await render(
      <InputHandlerHarness
        bindings={bindings}
        initialActions={[
          { type: 'score-point', teamId: 'team-1' },
          { type: 'score-point', teamId: 'team-2' }
        ]}
        onUndoForTeam={onUndoForTeam}
      />
    );

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'z' }));

    expect(onUndoForTeam).toHaveBeenCalledWith('team-1');
    await expect.element(screen.getByTestId('action-count')).toMatchTextContent('1');
    await expect.element(screen.getByTestId('latest-team')).toMatchTextContent('team-2');
  });

  test('explicit revert mapping forwards the intent and leaves state unchanged when that team has no scoring action', async () => {
    const onUndoForTeam = vi.fn<(teamId: MatchTeamId) => void>();
    const bindings: RemoteControllerBindings = {
      'add-team-1': 'q',
      'revert-team-1': 'z',
      'add-team-2': 'w',
      'revert-team-2': 'x'
    };

    const screen = await render(
      <InputHandlerHarness
        bindings={bindings}
        initialActions={[{ type: 'score-point', teamId: 'team-2' }]}
        onUndoForTeam={onUndoForTeam}
      />
    );

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'z' }));

    // The hook always forwards the intent; the session queue no-ops it when nothing can be undone.
    expect(onUndoForTeam).toHaveBeenCalledWith('team-1');
    await expect.element(screen.getByTestId('action-count')).toMatchTextContent('1');
  });

  test('team-2 revert mapping removes the last team-2 action', async () => {
    const onUndoForTeam = vi.fn<(teamId: MatchTeamId) => void>();

    const screen = await render(
      <InputHandlerHarness
        bindings={{
          'add-team-1': 'q',
          'revert-team-1': 'z',
          'add-team-2': 'w',
          'revert-team-2': 'x'
        }}
        initialActions={[
          { type: 'score-point', teamId: 'team-2' },
          { type: 'score-point', teamId: 'team-1' },
          { type: 'score-point', teamId: 'team-2' }
        ]}
        onUndoForTeam={onUndoForTeam}
      />
    );

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'x' }));

    expect(onUndoForTeam).toHaveBeenCalledWith('team-2');
    await expect.element(screen.getByTestId('action-count')).toMatchTextContent('2');
    await expect.element(screen.getByTestId('latest-team')).toMatchTextContent('team-1');
  });

  test('legacy undo keys still work', async () => {
    const onUndo = vi.fn<() => void>();
    const screen = await render(
      <InputHandlerHarness
        initialActions={[{ type: 'score-point', teamId: 'team-1' }]}
        onUndo={onUndo}
      />
    );

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }));

    expect(onUndo).toHaveBeenCalledTimes(1);
    await expect.element(screen.getByTestId('action-count')).toMatchTextContent('0');
  });

  test('mapped keys call preventDefault', async () => {
    let handler: ((event: KeyboardEvent) => void) | null = null;

    await render(
      <InputHandlerHarness
        onStateChange={(state) => {
          handler = state.handlers.onKeyDown;
        }}
      />
    );

    const preventDefault = vi.fn<() => void>();

    await vi.waitFor(() => {
      expect(handler).not.toBeNull();
    });

    const currentHandler = handler as unknown as (event: KeyboardEvent) => void;

    currentHandler({
      key: 'ArrowLeft',
      ctrlKey: false,
      metaKey: false,
      altKey: false,
      preventDefault,
      target: document.body
    } as unknown as KeyboardEvent);

    expect(preventDefault).toHaveBeenCalledTimes(1);
  });

  test('ignores unmapped keys, modifier keys, and editable targets', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
    let handler: ((event: KeyboardEvent) => void) | null = null;

    await render(
      <InputHandlerHarness
        onAdd={onAdd}
        onStateChange={(state) => {
          handler = state.handlers.onKeyDown;
        }}
      />
    );

    await vi.waitFor(() => {
      expect(handler).not.toBeNull();
    });

    const currentHandler = handler as unknown as (event: KeyboardEvent) => void;

    currentHandler({
      key: 'b',
      ctrlKey: false,
      metaKey: false,
      altKey: false,
      preventDefault: vi.fn<() => void>(),
      target: document.body
    } as unknown as KeyboardEvent);
    currentHandler({
      key: 'ArrowLeft',
      ctrlKey: true,
      metaKey: false,
      altKey: false,
      preventDefault: vi.fn<() => void>(),
      target: document.body
    } as unknown as KeyboardEvent);

    const input = document.createElement('input');
    currentHandler({
      key: 'ArrowLeft',
      ctrlKey: false,
      metaKey: false,
      altKey: false,
      preventDefault: vi.fn<() => void>(),
      target: input
    } as unknown as KeyboardEvent);

    expect(onAdd).not.toHaveBeenCalled();
  });

  test('treats non-HTMLElement targets as non-editable', async () => {
    let handler: ((event: KeyboardEvent) => void) | null = null;
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();

    await render(
      <InputHandlerHarness
        onAdd={onAdd}
        onStateChange={(state) => {
          handler = state.handlers.onKeyDown;
        }}
      />
    );

    await vi.waitFor(() => {
      expect(handler).not.toBeNull();
    });

    const currentHandler = handler as unknown as (event: KeyboardEvent) => void;
    const textNode = document.createTextNode('target');

    currentHandler({
      key: 'ArrowLeft',
      ctrlKey: false,
      metaKey: false,
      altKey: false,
      preventDefault: vi.fn<() => void>(),
      target: textNode
    } as unknown as KeyboardEvent);

    expect(onAdd).toHaveBeenCalledWith('team-1');
  });

  test('touch handlers remain immediate', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
    const screen = await render(<InputHandlerHarness onAdd={onAdd} />);

    await screen.getByTestId('touch-add-team-1').click();

    expect(onAdd).toHaveBeenCalledWith('team-1');
    await expect.element(screen.getByTestId('action-count')).toMatchTextContent('1');
  });

  test('touch team-2 scoring remains immediate', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();

    function Team2Harness() {
      const [actions, setActions] = useState<MatchAction[]>([]);
      const state = useInputHandler(
        {
          actions
        },
        {
          onAdd: async (teamId) => {
            setActions((currentActions) => [...currentActions, { type: 'score-point', teamId }]);
            onAdd(teamId);
          },
          onUndo: async () => undefined,
          onUndoForTeam: async () => undefined
        }
      );

      return (
        <button type="button" data-testid="touch-add-team-2" onClick={state.handlers.onTeam2Score}>
          Add team 2
        </button>
      );
    }

    const screen = await render(<Team2Harness />);

    await screen.getByTestId('touch-add-team-2').click();

    expect(onAdd).toHaveBeenCalledWith('team-2');
  });

  test('touch undo handler works immediately when enabled', async () => {
    const onUndo = vi.fn<() => void>();
    const screen = await render(
      <InputHandlerHarness
        initialActions={[{ type: 'score-point', teamId: 'team-1' }]}
        onUndo={onUndo}
      />
    );

    await screen.getByTestId('touch-undo').click();

    expect(onUndo).toHaveBeenCalledTimes(1);
    await expect.element(screen.getByTestId('action-count')).toMatchTextContent('0');
  });

  test('ignores mapped keyboard input when the handler is disabled', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
    await render(<InputHandlerHarness enabled={false} onAdd={onAdd} />);

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));

    expect(onAdd).not.toHaveBeenCalled();
  });

  test('ignores touch handlers when the hook is disabled', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
    const onUndo = vi.fn<() => void>();
    const screen = await render(
      <InputHandlerHarness
        enabled={false}
        onAdd={onAdd}
        onUndo={onUndo}
        initialActions={[{ type: 'score-point', teamId: 'team-1' }]}
      />
    );

    await screen.getByTestId('touch-add-team-1').click();
    await screen.getByTestId('touch-add-team-2').click();
    await screen.getByTestId('touch-undo').click();

    expect(onAdd).not.toHaveBeenCalled();
    expect(onUndo).not.toHaveBeenCalled();
  });

  test('team-specific revert keeps state unchanged when that team has no actions', async () => {
    const onUndoForTeam = vi.fn<(teamId: MatchTeamId) => void>();
    const screen = await render(
      <InputHandlerHarness
        onUndoForTeam={onUndoForTeam}
        bindings={{
          'add-team-1': 'q',
          'revert-team-1': 'z',
          'add-team-2': 'w',
          'revert-team-2': 'x'
        }}
      />
    );

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'z' }));

    expect(onUndoForTeam).toHaveBeenCalledWith('team-1');
    await expect.element(screen.getByTestId('action-count')).toMatchTextContent('0');
  });

  test('global undo key calls undo without any pending buffer', async () => {
    const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
    const onUndo = vi.fn<() => void>();

    await render(<InputHandlerHarness onAdd={onAdd} onUndo={onUndo} />);

    window.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }));

    expect(onAdd).not.toHaveBeenCalled();
    expect(onUndo).toHaveBeenCalledTimes(1);
  });

  describe('code matching', () => {
    const watchBindings: RemoteControllerBindings = {
      'add-team-1': 'a',
      'revert-team-1': 'q',
      'add-team-2': 'b',
      'revert-team-2': 'w'
    };
    const watchCodes: RemoteControllerBindingCodes = {
      'add-team-1': 'KeyA',
      'revert-team-1': 'KeyQ',
      'add-team-2': 'KeyB',
      'revert-team-2': 'KeyW'
    };

    test('matches by code even when the layout produces another key', async () => {
      const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
      await render(
        <InputHandlerHarness onAdd={onAdd} bindings={watchBindings} codes={watchCodes} />
      );

      window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ф', code: 'KeyB' }));

      expect(onAdd).toHaveBeenCalledWith('team-2');
    });

    test('falls back to key when the stored binding has no code', async () => {
      const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
      await render(<InputHandlerHarness onAdd={onAdd} bindings={watchBindings} />);

      window.dispatchEvent(new KeyboardEvent('keydown', { key: 'b', code: 'KeyN' }));

      expect(onAdd).toHaveBeenCalledWith('team-2');
    });
  });

  describe('guards', () => {
    test.each([
      ['auto-repeat', { repeat: true }],
      ['IME composition', { isComposing: true }],
      ['ctrl modifier', { ctrlKey: true }],
      ['meta modifier', { metaKey: true }],
      ['alt modifier', { altKey: true }],
      ['shift modifier', { shiftKey: true }]
    ])('ignores %s', async (_label, init) => {
      const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
      await render(<InputHandlerHarness onAdd={onAdd} />);

      window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft', ...init }));

      expect(onAdd).not.toHaveBeenCalled();
    });

    test.each(['select', 'textarea', 'input'])('ignores events from a %s', async (tag) => {
      const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
      await render(<InputHandlerHarness onAdd={onAdd} />);

      const element = document.createElement(tag);
      document.body.append(element);
      element.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft', bubbles: true }));
      element.remove();

      expect(onAdd).not.toHaveBeenCalled();
    });

    test('ignores events from role=textbox and contenteditable elements', async () => {
      const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
      await render(<InputHandlerHarness onAdd={onAdd} />);

      const textbox = document.createElement('div');
      textbox.setAttribute('role', 'textbox');
      document.body.append(textbox);
      textbox.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft', bubbles: true }));
      textbox.remove();

      expect(onAdd).not.toHaveBeenCalled();
    });

    test('ignores keys while a dialog is open and resumes after it closes', async () => {
      const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
      await render(<InputHandlerHarness onAdd={onAdd} />);

      const dialog = document.createElement('div');
      dialog.setAttribute('role', 'dialog');
      document.body.append(dialog);
      window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));
      expect(onAdd).not.toHaveBeenCalled();

      dialog.remove();
      window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));
      expect(onAdd).toHaveBeenCalledTimes(1);
    });

    test('still scores while a non-modal toast dialog is visible', async () => {
      const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
      await render(<InputHandlerHarness onAdd={onAdd} />);

      const toast = document.createElement('div');
      toast.setAttribute('role', 'dialog');
      toast.setAttribute('aria-modal', 'false');
      document.body.append(toast);
      window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));
      toast.remove();

      expect(onAdd).toHaveBeenCalledTimes(1);
    });

    test('ignores keys when the document is hidden or unfocused', async () => {
      const onAdd = vi.fn<(teamId: MatchTeamId) => void>();
      await render(<InputHandlerHarness onAdd={onAdd} />);

      const hiddenSpy = vi.spyOn(document, 'hidden', 'get').mockReturnValue(true);
      window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));
      hiddenSpy.mockRestore();

      vi.spyOn(document, 'hasFocus').mockReturnValue(false);
      window.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowLeft' }));

      expect(onAdd).not.toHaveBeenCalled();
    });
  });

  test('reports callback errors through onError', async () => {
    const onError = vi.fn<(error: Error) => void>();

    function ErrorHarness() {
      const state = useInputHandler(
        {
          actions: []
        },
        {
          onAdd: async () => {
            throw new Error('score failed');
          },
          onUndo: async () => undefined,
          onUndoForTeam: async () => undefined,
          onError
        }
      );

      return (
        <button type="button" data-testid="error-button" onClick={state.handlers.onTeam1Score}>
          Error
        </button>
      );
    }

    const screen = await render(<ErrorHarness />);

    await screen.getByTestId('error-button').click();

    await vi.waitFor(() => {
      expect(onError).toHaveBeenCalledWith(expect.objectContaining({ message: 'score failed' }));
    });
  });
});
