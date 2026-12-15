'use client';

import { useCallback, useEffect, useRef } from 'react';

import type { MatchAction, MatchTeamId } from '@/core/match/types';

import {
  getActionFromKey,
  type RemoteControllerBindingCodes,
  type RemoteControllerBindings
} from './keyboard-aliases';
import { type UseWakeLockReturn, useWakeLock } from './wake-lock';

interface UseInputHandlerOptions {
  actions: MatchAction[];
  bindings?: RemoteControllerBindings | null;
  codes?: RemoteControllerBindingCodes | null;
  enabled?: boolean;
  useWakeLock?: boolean;
}

interface UseInputHandlerCallbacks {
  onAdd: (teamId: MatchTeamId) => Promise<void> | void;
  onUndo: () => Promise<void> | void;
  onUndoForTeam: (teamId: MatchTeamId) => Promise<void> | void;
  onError?: (error: Error) => void;
}

interface UseInputHandlerReturn {
  scorePoint: (teamId: MatchTeamId) => Promise<void>;
  undo: () => Promise<void>;
  handlers: {
    onKeyDown: (event: KeyboardEvent) => void;
    onTeam1Score: () => void;
    onTeam2Score: () => void;
    onUndo: () => void;
  };
  wakeLockState: Pick<UseWakeLockReturn, 'isSupported' | 'isActive' | 'error'>;
}

export function useInputHandler(
  options: UseInputHandlerOptions,
  callbacks: UseInputHandlerCallbacks
): UseInputHandlerReturn {
  const {
    bindings = null,
    codes = null,
    enabled = true,
    useWakeLock: useWakeLockEnabled = false
  } = options;

  const callbacksRef = useRef(callbacks);
  const bindingsRef = useRef(bindings);
  const codesRef = useRef(codes);
  const actionsRef = useRef(options.actions);

  callbacksRef.current = callbacks;
  bindingsRef.current = bindings;
  codesRef.current = codes;
  actionsRef.current = options.actions;

  const onWakeLockError = useCallback((error: Error) => {
    callbacksRef.current.onError?.(error);
  }, []);

  const wakeLock = useWakeLock({
    enabled: useWakeLockEnabled && enabled,
    onError: onWakeLockError
  });

  const scorePoint = useCallback(async (teamId: MatchTeamId) => {
    try {
      await callbacksRef.current.onAdd(teamId);
    } catch (err) {
      const error = err instanceof Error ? err : new Error(String(err));
      callbacksRef.current.onError?.(error);
    }
  }, []);

  const undo = useCallback(async () => {
    try {
      await callbacksRef.current.onUndo();
    } catch (err) {
      const error = err instanceof Error ? err : new Error(String(err));
      callbacksRef.current.onError?.(error);
    }
  }, []);

  const undoForTeam = useCallback(async (teamId: MatchTeamId) => {
    // MatchAction is currently ScorePointAction only; guard is future-proof if new action types are added
    const hasScoringAction = actionsRef.current.some(
      (action) => action.type === 'score-point' && action.teamId === teamId
    );

    if (!hasScoringAction) {
      return;
    }

    try {
      await callbacksRef.current.onUndoForTeam(teamId);
    } catch (err) {
      const error = err instanceof Error ? err : new Error(String(err));
      callbacksRef.current.onError?.(error);
    }
  }, []);

  const onKeyDown = useCallback(
    (event: KeyboardEvent) => {
      if (!enabled) {
        return;
      }

      if (shouldIgnoreKeyboardEvent(event)) {
        return;
      }

      const action = getActionFromKey(event.key, bindingsRef.current, {
        code: event.code,
        codes: codesRef.current
      });

      if (action === 'unknown') {
        return;
      }

      event.preventDefault();

      switch (action) {
        case 'add-team-1':
          void scorePoint('team-1');
          break;
        case 'add-team-2':
          void scorePoint('team-2');
          break;
        case 'revert-team-1':
          void undoForTeam('team-1');
          break;
        case 'revert-team-2':
          void undoForTeam('team-2');
          break;
        case 'undo':
          void undo();
          break;
        default:
          break;
      }
    },
    [enabled, scorePoint, undo, undoForTeam]
  );

  const onTeam1Score = useCallback(() => {
    if (!enabled) {
      return;
    }

    void scorePoint('team-1');
  }, [enabled, scorePoint]);

  const onTeam2Score = useCallback(() => {
    if (!enabled) {
      return;
    }

    void scorePoint('team-2');
  }, [enabled, scorePoint]);

  const onUndoHandler = useCallback(() => {
    if (!enabled) {
      return;
    }

    void undo();
  }, [enabled, undo]);

  useEffect(() => {
    if (!enabled) {
      return undefined;
    }

    window.addEventListener('keydown', onKeyDown);

    return () => {
      window.removeEventListener('keydown', onKeyDown);
    };
  }, [enabled, onKeyDown]);

  return {
    scorePoint,
    undo,
    handlers: {
      onKeyDown,
      onTeam1Score,
      onTeam2Score,
      onUndo: onUndoHandler
    },
    wakeLockState: {
      isSupported: wakeLock.isSupported,
      isActive: wakeLock.isActive,
      error: wakeLock.error
    }
  };
}

function shouldIgnoreKeyboardEvent(event: KeyboardEvent): boolean {
  if (event.repeat || event.isComposing) {
    return true;
  }

  if (event.ctrlKey || event.metaKey || event.altKey) {
    return true;
  }

  if (isEditableTarget(event.target)) {
    return true;
  }

  if (document.hidden || !document.hasFocus()) {
    return true;
  }

  // Toasts are non-modal dialogs (`aria-modal="false"`) and must not block scoring.
  return (
    document.querySelector(
      '[role="dialog"]:not([aria-modal="false"]), [role="alertdialog"], [aria-modal="true"]'
    ) !== null
  );
}

function isEditableTarget(target: EventTarget | null): boolean {
  if (!(target instanceof HTMLElement)) {
    return false;
  }

  return (
    target.tagName === 'INPUT' ||
    target.tagName === 'TEXTAREA' ||
    target.tagName === 'SELECT' ||
    target.getAttribute('role') === 'textbox' ||
    target.isContentEditable
  );
}
