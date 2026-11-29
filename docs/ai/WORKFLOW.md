# How to run the AI workflow

This is the operating manual for the three-role setup. One human (you) approves; three models do the
work; the repository stays the source of truth.

```
        ┌──────────────┐   milestone spec + cards   ┌──────────────┐
You ───▶│ PLANNER      │───────────────────────────▶│ Your review  │
        │ Gemini 4 Neon│                            └──────┬───────┘
        └──────────────┘                                   │ approved cards
                                                           ▼
        ┌──────────────┐   docs drafts              ┌──────────────┐
        │ DOCS         │◀───────────────────────────│ EXECUTOR     │
        │ Gemini       │                            │ Flash-Lite   │
        │ Hydrogen     │                            └──────┬───────┘
        └──────────────┘                                   │ diff + test output
                                                           ▼
                                              You: apply, verify, commit
```

---

## 1. One-time setup

1. Open AI Studio and create three separate chats (or three app instructions).
2. Paste `docs/ai/MASTER_PROMPT.md` into each as the system instruction.
3. Tell each chat its role in the first message:
   - `You are PLANNER. Read docs/ai/roles/PLANNER.md.`
   - `You are DOCS. Read docs/ai/roles/DOCS.md.`
   - `You are EXECUTOR. Read docs/ai/roles/EXECUTOR.md.`
4. Attach `docs/ai/PROJECT_CONTRACT.md` to all three. It is the only shared truth.

Never let a chat switch roles mid-thread. Start a new chat instead.

## 2. The cycle

| Step | Who | Input | Output | Gate |
|---|---|---|---|---|
| 1 | PLANNER | contract, `docs/ROADMAP_V4.md`, defect list | milestone spec + JSON cards | You approve scope |
| 2 | You | cards | edited cards | Reject anything ambiguous or oversized |
| 3 | DOCS | contract, milestone spec | page drafts | You check every number |
| 4 | EXECUTOR | one card + its `context_files` | diff + literal test output | Build and tests must pass |
| 5 | You | diff | applied change | Run the verification yourself |
| 6 | You | — | commit | One card, one commit |

Steps 3 and 4 can run in parallel: documentation depends on the spec, not on the code.

## 3. What you paste into the executor

Exactly this, nothing more:

```
CARD:
<the single card JSON>

FILES:
<contents of each file in context_files>

RULES:
Only these files may change. Output diff + verification output. Stop with BLOCKED if anything is unclear.
```

Do not paste the repository. Do not paste other cards. Do not add "while you're there".

## 4. Approval gates

A card needs your explicit sign-off **before** execution when:

- `risk` is `safety` — it touches S1–S8, EC writes, the watchdog or the updater;
- `human_gate` is `true`;
- it changes `TPFanControl.ini` parsing or defaults (users' configs must keep working);
- it changes the installer, the update check or anything that writes outside the app directory;
- it adds a dependency.

## 5. Human-only actions

Never delegated, never simulated:

- running the app on the T14 (fan levels, suspend, lid, kill test, second instance);
- signing a release;
- publishing a tag, release or package-manager submission;
- uploading the social preview;
- approving a change to an invariant.

The strongest thing an AI may do here is produce a checklist with expected values.

## 6. Token discipline (you have far more than you need — spend it well)

- **Spec first.** A precise card costs 200 tokens and saves 20,000 tokens of confused iteration.
- **Never re-read the repo.** The contract plus the card's five files is the working set.
- **Batch by milestone.** One planning session per milestone, not per card.
- **Reuse cards.** If a card worked, copy its shape for the next one.
- **Fail fast.** Two failed verifications means the card is wrong; go back to the planner instead of
  re-prompting the executor a third time.
- **Keep a decision log.** Every ADR you accept is a question you never pay for again.

## 7. Failure modes and what to do

| Symptom | Cause | Fix |
|---|---|---|
| Planner writes code | Role confusion | Restart the chat; restate the role card |
| Executor "improves" nearby code | Card too loose | Add "change no other line"; split the card |
| Docs invent a feature | No contract attached | Attach the contract; require a source per sentence |
| Test edited to pass | Card has no acceptance criteria | Reject the card; require a named test |
| Endless loop on a failing build | Card is beyond the executor | Escalate to the planner; split into two |
| Numbers appear that nobody measured | Model filling gaps | Enforce the claim policy; ask for the source |

## 8. Versioning the prompts

Treat this directory like code:

- Change a role card only with a reason, in a commit message.
- When a prompt change fixes a recurring failure, note it in the commit and in `CHANGELOG.md` under
  **Docs**.
- Keep the contract in sync with the code — a stale contract is worse than none.

## 9. Weekly maintenance

1. Re-read `docs/ai/PROJECT_CONTRACT.md` against the code; fix drift.
2. Check that every merged card had its verification run by a human.
3. Review the open cards: anything older than two weeks is either mis-scoped or unnecessary.
4. Update `docs/ROADMAP_V4.md` status.

## 10. Definition of a good week

One milestone advanced, every merged change verified by a command you ran yourself, the contract and
the code still agree, and no invariant was touched by an unreviewed diff.
