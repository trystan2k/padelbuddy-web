# AGENTS.md – Padel Buddy Web

## Style

Terse like caveman. Technical substance exact. Only fluff die.
Drop: articles, filler (just/really/basically), pleasantries, hedging.
Fragments OK. Short synonyms. Code unchanged.
Pattern: [thing] [action] [reason]. [next step].
ACTIVE EVERY RESPONSE. No revert after many turns. No filler drift.
Code/commits/PRs: normal. Off: "stop caveman" / "normal mode".

## Context

Padel match score tracker web application.

## Constraints

- Should use React 19
- Should use Tanstack Start

## Rules

- Ask questions when needed to understand the task intent or there is ambiguity.
- Use the approved deepthink plan as a guide for code implementation.
- Prefer simple solutions over complex ones.
- Don't write throwaway Python (or other ad-hoc) scripts for simple tasks — JSON parsing, text extraction, counting, formatting. Use the available tools, `jq`, `node -e`, or an existing `pnpm` script. Ad-hoc scripts only for logic a one-liner cannot express; delete them when done.
- Don't change any code without explaining the reasoning.
- **Always follow Pencil designs strictly** when implementing app screens. Use the design and design tokens from `docs/design/padelbuddyweb.pen` as the single source of truth for colors, typography, spacing, and visual styling. All design tokens are defined in `design-tokens/` directory.
- Change vitest coverage thresholds only with the user's approval.
- Follow the same code standard for all files. Like CSS tokens usage.
- When writing tests, specially E2E, avoid following impossible paths, do the simplest approach to cover the acceptance criteria.

## QA

`pnpm complete-check`

## Project Management

This project uses Linear for issue tracking and project management. GitHub is used for source control and Actions. Copilot review is optional: do not request it when creating a PR. After the PR is created, ask the user whether to request it; request only on a yes, otherwise do nothing.

## Conventions

- **Branch**: `feature/[linear-issue-id]-[title]` using the full Linear issue identifier, for example `feature/PBW-123-score-engine`
- **Commit**: `[type]: [description]` (feat/fix/docs/style/refactor/test/chore)
- **No issue IDs in commits or PR titles**: do not put Linear IDs (e.g. `PBW-123`) in commit messages or PR titles (allowed in PR descriptions and branch names). Enforced by commitlint (`subject-no-issue-id`).
- **Indent**: 2 spaces
- **Files**: snake_case/kebab-case | **Code**: camelCase
- **Units**: rpx (prefer), px (only for fixed sizing)
- **Linear Team**: `PadelBuddy Web` (<https://linear.app/padelbuddyweb>)
- **Linear Project**: `PadelBuddy Web` (<https://linear.app/padelbuddyweb/project/padelbuddyweb-058096212a6f>)
- **Task Tracking**: Create Linear Issues first, then work on them.
- **Issue IDs**: Use Linear issue identifier as task ID reference (e.g., `PBW-123`)
- **Dependencies**: Use `Depends On` with issue links (e.g., `PBW-1`, `PBW-3`)

## MCP Priority

- Always prefer **Serena MCP** for supported operations (file search, content search, code intelligence) when available
- Fall back to native opencode tools only when Serena MCP is unavailable
