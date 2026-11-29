# Growth Playbook — getting TPFanCtrl3 in front of ThinkPad owners

This is the working plan for turning the repository into a traffic asset. It is written to be
executed, not admired: every section ends in an action, and the copy blocks are ready to paste.

---

## 1. How GitHub traffic actually works

Nearly all visitors arrive through five doors, in rough order of volume for a utility like this:

| Door | Who walks through | What they need in the first 5 seconds |
| :--- | :--- | :--- |
| **Google / Bing** | "thinkpad fan control windows 11", "tpfancontrol alternative", "t14 fan noise fix" | A title and first paragraph that match the search, and a download they can trust |
| **Reddit / forums** | Someone with a hot, loud laptop, reading a thread | Proof it is not malware, and a screenshot of it working |
| **GitHub search & topics** | People browsing `topic:thinkpad`, `topic:fan-control` | Description, topics, stars, recent release |
| **Package managers** | `winget install`, Scoop, Chocolatey users | A maintained manifest and a clean installer |
| **Direct links / shares** | X, Discord, Slack, HN | A social preview card that looks intentional |

The funnel is unforgiving: **impressions → repository click → README read → release click →
download → star**. A repo with 0 stars converts badly at every step, so the first job is
credibility, not reach. Reach applied to a repo that looks abandoned is wasted.

Two rules that follow from this:

1. **The README is the landing page.** More people will read it than will ever read a blog post.
2. **A star is a public bookmark, not a vote.** People star things they expect to need again —
   which is why "fixes your overheating laptop" beats "modern C++26 architecture" as a pitch.

---

## 2. What was already wrong (fixed in this pass)

| Problem | Impact | Status |
| :--- | :--- | :--- |
| Every self-link pointed at the `TPFanCtrl3` **fork**, not this repo | The Download button served the stale **v3.0.0-rc1** build; the in-app updater and the "Report my ThinkPad" button both 404'd | Fixed across README, docs, installer metadata, winget manifests, `UpdateCheck.cpp`, `EcDiagnostics.cpp` and tests |
| README opened with six oversized badges and a wall of text | No screenshot above the fold, no visible download in the first screen | Rewritten: pitch → badges → screenshot → download table |
| 16 of 17 model rows were "Expected — read-only" | Reads as vaporware and undermines the one verified machine | Split into a short **verified** table plus an honest profile list |
| No topics, no homepage, no social preview, wiki on, Discussions off | Invisible in `github.com/topics`, blank link cards, empty wiki looks abandoned | Settings checklist in §4 (needs repo owner action) |
| No CONTRIBUTING / SECURITY / CHANGELOG / PR template | Community profile incomplete; contributors have no entry point | Added |
| No browser demo deployment | The strongest conversion asset (try before download) was local-only | `.github/workflows/pages.yml` added |

---

## 3. Positioning and keywords

**One sentence (use it everywhere):**
> Native ThinkPad fan control for Windows 10/11 that keeps working with Core Isolation enabled —
> per-model curves, dual-fan control, 5-second fail-safe to BIOS, one 1 MB .exe, no telemetry.

**Who it is for, in priority order:**

1. T14 / X1 Carbon / P-series owners whose fan ramps at every browser tab (the largest audience).
2. People who upgraded to Windows 11 and found TPFanControl stopped working after enabling Memory
   Integrity (high intent, low competition, exactly our differentiator).
3. Dual-fan workstation owners (P1, P16, X1 Extreme) who want independent CPU/GPU curves.
4. Snapdragon X owners who have no fan tool at all (tiny audience, zero competition).

**Keyword targets.** GitHub search weights the repo name, description, topics and README headings;
Google weights the README body and any blog posts that link here.

| Priority | Query | Where it must appear |
| :--- | :--- | :--- |
| 1 | thinkpad fan control | repo name, H1, description, topics |
| 1 | tpfancontrol alternative / replacement | H1 area, FAQ, comparison heading |
| 1 | thinkpad overheating fix / fan noise | first paragraph, FAQ |
| 2 | windows 11 core isolation fan control / hvci pawnio | feature bullets, topics |
| 2 | thinkpad t14 / x1 carbon fan control | model list, FAQ |
| 3 | thinkpad dual fan control, p1 / p16 cooling | features, comparison |
| 3 | snapdragon x elite fan control arm64 | download table, topics |

Do not keyword-stuff the H1. One clear phrase plus the product name is enough; the rest belongs in
headings and body text.

---

## 4. Repository settings checklist (5 minutes, owner only)

These are API/settings changes, not file changes. Do them in this order.

**Settings → General**

- **Description** (paste):
  `Native C++26 ThinkPad fan control for Windows 10/11 (x64 + ARM64). HVCI-safe PawnIO EC access, per-model dual-fan curves, anti-yoyo smoothing, 5-second BIOS fail-safe. Drop-in TPFanControl.ini compatible, single 1 MB .exe, zero telemetry.`
- **Website**: `https://tahirsiddiki98.github.io/ThinkPad-Fan-Control-3/` (once Pages is live)
- **Social preview**: upload `docs/screenshots/social-preview.png` (1280×640)
- **Features**: keep Issues on, **Discussions on**, **Wiki off**, Projects off, Sponsorships off

**Topics** (20, paste one per line):

```text
thinkpad
thinkpad-fan-control
fan-control
tpfancontrol
lenovo
lenovo-thinkpad
windows
windows-11
thermal-management
cooling
embedded-controller
ec
cplusplus
cpp26
direct2d
pawnio
hvci
arm64
hardware
system-utility
```

**Pages**: Settings → Pages → Source: **GitHub Actions**. The `Publish browser demo` workflow then
builds the simulator on every push to `main`.

**About panel**: after the above, the repo card should read: one-line pitch, live demo link, 20
topics, release badge, license. That card is what every Reddit/HN/Discord link renders as.

**Housekeeping**

- The `TPFanCtrl3` fork still carries the old `3.0.0-rc1` release. Leave the fork (it credits
  upstream `Shuzhengz/TPFanCtrl2`), but do not link to it anywhere.
- Archive nothing; the repo is 2 days old and already ahead of most hobby fan tools.

---

## 5. Launch sequence

Launch is not one post. It is a week of surfaces pointing at one page, followed by a content
cadence that keeps producing new entry points.

**T−7 to T−1 — prepare**

- [ ] Settings checklist in §4 complete; social preview looks right when pasted into Discord.
- [ ] Pages demo live; open it on a phone to confirm it is usable.
- [ ] `SHA256SUMS.txt` published and verified; SmartScreen wording in the FAQ matches reality.
- [ ] Two screenshots and one 15-second screen recording of the console (tray → curve drag → fan
      spin-up). A GIF beats a paragraph in every channel.
- [ ] Write the Show HN body and the Reddit post *before* launch day; do not improvise.
- [ ] Pick a weekday morning US-Eastern (Tue–Thu) for the first post.

**T−0 — launch day (one channel at a time, 3–4 hours apart)**

1. **r/thinkpad** — the highest-intent audience. Read the subreddit rules first: self-promotion is
   usually allowed only as a project post with flair and disclosure, and link-dumps get removed.
   Post the story, not the link: what broke, what you measured, what the numbers were.
2. **Show HN** — `Show HN: TPFanCtrl3 – ThinkPad fan control that survives Windows 11 Core Isolation`.
   Link the repo, not a landing page. Stay in the thread all day; answer the "is this safe / why
   not just use the BIOS" questions with the watchdog evidence.
3. **r/Windows11 + r/Lenovo** — angle: "Memory Integrity broke my fan control, so I wrote a
   replacement". Different framing, same repo.
4. **X / LinkedIn thread** — 5 posts: problem → why legacy tools fail → what you built → measured
   numbers → download link. Pin it.

**T+1 to T+7 — widen**

- **r/coolgithubprojects**, **r/opensource**, **r/software** — only where self-promo is allowed and
  the post adds context.
- **forum.thinkpads.com** — a real thread in the T-series subforum, with the EC evidence table. This
  audience converts to downloads better than any subreddit and the thread lives for years.
- **AlternativeTo** — list as an alternative to TPFanControl, FanControl, NoteBook FanControl, Lenovo
  Vantage. Free, permanent, and it ranks in Google for "<tool> alternative".
- **Dev.to / Hashnode** — "Replacing a blocked kernel driver: driving the ThinkPad EC through
  PawnIO" — a technical article that links the repo. Cross-post; this is the piece that keeps
  pulling search traffic in month three.

**T+7 to T+30 — make it installable and listable**

- **winget-pkgs PR** (`TAHIRSIDDIKI98.TPFanCtrl3`) — the manifests are ready in `packaging/winget/`.
  `winget install` is a permanent, self-updating distribution channel and its package page feeds
  search results.
- **Scoop** bucket PR and **Chocolatey** package — lower volume, but they signal "real software".
- **Awesome lists** — `awesome-thinkpad`, `awesome-windows`, `awesome-cpp` (only if the list accepts
  applications; read each contributing guide, one line in their format, one PR).
- **Product Hunt / DevHunt** — optional. Only worth it with the demo and the GIF ready; expect a
  one-day spike and convert it with the README.

---

## 6. Channel scorecard

| Channel | Effort | Reach | Converts to downloads? | Notes |
| :--- | :--- | :--- | :--- | :--- |
| r/thinkpad | Low | High | **Very high** | Exact audience, exact problem. Follow the rules or it is removed. |
| ThinkPad forums | Medium | Medium | **Very high** | Slow burn, years of search traffic, credible users. |
| Show HN | Medium | Very high | Medium | Technical crowd, sceptical of Windows utilities. Lead with the driver story. |
| winget / Scoop / Chocolatey | Medium | Medium | **Very high** | Passive, permanent, no maintenance after acceptance. |
| AlternativeTo | Low | Medium | High | Ranks for "TPFanControl alternative" forever. |
| Dev.to / Hashnode article | High | Medium | Medium | Compounding search traffic, establishes expertise. |
| X / LinkedIn | Low | Low–Medium | Low | Useful for the demo GIF and for other maintainers. |
| Product Hunt | High | High spike | Low | One day, mostly non-users for a Windows driver tool. Optional. |
| Awesome lists | Medium | Low | Medium | Durable backlink + topical relevance; curator-dependent. |
| Paid promotion | — | — | — | Skip. Wrong audience, and it reads as astroturfing. |

---

## 7. Copy blocks

### Show HN

```text
Show HN: TPFanCtrl3 – ThinkPad fan control that survives Windows 11 Core Isolation

Legacy ThinkPad fan tools depend on TVicPort/WinRing0, and Windows 11's Memory Integrity
(HVCI) refuses to load them. So after a BIOS update left my T14 Gen 1 ramping to ~4300 rpm
on every browser tab, the usual answer ("just disable Core Isolation") was not acceptable.

TPFanCtrl3 drives the same EC registers through PawnIO, which is signed and loads under HVCI.
It is a single ~1 MB C++26 binary with a static CRT, so there is nothing to install alongside it.

What I actually measured on the T14 (BIOS N2XET46W, PawnIO 2.2.0, EC 0x1604/0x1600):
- Smart 1: 0x2F=0x05 at 70 C -> 3861 rpm, 0x2F=0x07 at 76 C -> 4291 rpm
- manual L3 3059-3080, L5 3841-3926, MAX (0x40) 3875 rpm
- exit: 0x80 restored, next read 0x2F=0x80
- kill -9 on the GUI at L3: the separate watchdog restored BIOS control after 5 s

Only models verified against live registers unlock fan writes; everything else runs read-only
until an EC report confirms the layout. That is deliberate - I would rather ship one verified
model than 17 guesses.

Happy to answer questions about the EC protocol, the watchdog design, or why the INI
compatibility mattered.

https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3
```

### r/thinkpad

```text
Title: I got tired of the fan yoyo on my T14, so I wrote an HVCI-safe TPFanControl replacement

Body:
Every fan tool I tried was dead on arrival once Memory Integrity was on: TVicPort.sys refused
to load. The suggested fix everywhere is "turn off Core Isolation", which is not something I
wanted to do on a work laptop.

So this goes through PawnIO instead (signed, loads under HVCI), and falls back to WMI telemetry
if it is not installed. Single exe, no installer needed, keeps your old TPFanControl.ini.

The part I care about: if the app crashes or hangs, a separate watchdog process puts the EC back
on BIOS control within 5 seconds. I tested that by hard-killing the GUI at manual level 3 -
0x2F went back to 0x80 and the fan behaved normally.

Measured on my T14 Gen 1 (i7-10510U, BIOS 1.36): 3861 rpm at 70 C, 4291 at 76 C in smart mode,
~3900 at manual MAX. Numbers and the full test log are in the repo.

Two honest caveats:
- Only my T14 Gen 1 is verified. Other models run read-only until someone submits an EC report
  (there is a tray button that generates a redacted one).
- It is unsigned, so SmartScreen will complain. SHA256SUMS.txt is published for verification.

Free, public domain, no telemetry: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3
```

### X / LinkedIn thread (5 posts)

```text
1/ Windows 11's Memory Integrity kills every ThinkPad fan-control tool (TVicPort/WinRing0).
   The standard advice is "turn Core Isolation off". I did not want to, so I rebuilt the tool
   around PawnIO instead. It is open source now.

2/ The result: one ~1 MB C++26 exe. Per-model curves, independent CPU/GPU fans on the 0x31
   selector, anti-yoyo smoothing so a 2-second boost spike does not spin the fan for a minute.

3/ Safety was the hard part. Allowlisted EC writes only (0..7, 64, 128), a CPU sensor validity
   gate, and a separate watchdog that restores BIOS control 5 s after the UI dies. Tested by
   killing the process at manual L3: 0x2F went back to 0x80.

4/ Real numbers from my T14 Gen 1: smart mode 3861 rpm @ 70 C, 4291 @ 76 C, manual MAX 3875 rpm.
   Only verified models get write access; everyone else runs read-only until they submit an EC
   report.

5/ Windows 10/11, x64 + ARM64, no telemetry, Unlicense.
   https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3
```

### Dev.to / Hashnode outline

1. Why the obvious fix (disable Core Isolation) is the wrong one.
2. How the ThinkPad EC works: ports `0x1604/0x1600`, register `0x2F`, `0x31` fan selector,
   `0x84/0x85` tachometer.
3. What PawnIO actually gives you, and why an allowlist matters when the driver is generic.
4. The watchdog: heartbeat over shared memory, 5-second timeout, BIOS `0x80` restore, re-arm.
5. Verification: measured table, the regression found (heartbeat pulsed once per `Cycle`), and how
   it was fixed.
6. What is next, and how readers can submit a report for their model.

### AlternativeTo

```text
Name: TPFanCtrl3
Tagline: ThinkPad fan control that works with Windows 11 Core Isolation enabled.
Description: Native C++26 fan controller for 2020-2026 ThinkPads. PawnIO-based EC access
(HVCI-safe), per-model smart/manual curves, independent dual-fan control, anti-yoyo smoothing,
auto calibration, external watchdog that restores BIOS control in 5 seconds. Drop-in
TPFanControl.ini compatibility, single executable, no telemetry.
Alternatives to: TPFanControl, TPFanCtrl2, FanControl, NoteBook FanControl, Lenovo Vantage
```

---

## 8. The content flywheel

The cheapest durable traffic is one new verified model per week, because each one produces four
artefacts from a single five-minute community contribution:

1. a row in the verified table (new keywords, new credibility),
2. a line in the release notes ("T14 Gen 2 verified — thanks @user"),
3. a short post in the forum thread ("X1 Carbon Gen 9 confirmed, here are the numbers"),
4. an entry in the comparison/FAQ if the model behaves differently.

That also produces the one thing no marketing can fake: **a changelog that is not empty**. Visitors
and search engines both read commit and release activity as a liveness signal.

Secondary cadence: every release gets a 3-sentence post in the pinned thread and on X, plus an
updated social preview stat line. Never announce a version that is not downloadable.

---

## 9. Measurement

GitHub gives you the only dashboard that matters: **Insights → Traffic** (14 days of views,
unique visitors, clones and referrers). Check it weekly, not daily.

| Signal | Where | What it tells you |
| :--- | :--- | :--- |
| Views / unique visitors | Insights → Traffic | Whether a post worked |
| Referrers | Insights → Traffic | Which channel to repeat |
| Release asset downloads | Releases page (per asset) | Real adoption; the number to optimise |
| Stars | Repo header | Bookmark intent, lags downloads by days |
| Issues opened | Issues | Whether the EC report funnel works |

Rules of thumb:

- A launch post that produces views but no release downloads means the README is failing, not the
  channel. Fix the first screen.
- Downloads without stars means people install and leave; the README needs a clearer "star if this
  helped" moment (there is one at the bottom now).
- Track one link per channel (`?utm_source=reddit-thinkpad`) only where the platform allows it; on
  GitHub, referrers already separate the big ones.

Set a target you can act on: e.g. **200 release downloads in 30 days** is a far better goal than
"1,000 stars", because downloads come from people with the actual problem.

---

## 10. 30 / 60 / 90 days

**Days 1–30 — credibility**

- Settings checklist, Pages demo, social preview, topics.
- Fix any bug the first wave reports within 48 hours (responsiveness is visible on the repo page).
- Ship 3.1.1 with the link fix in the binaries and any quick wins from reports.
- Land the winget manifest.

**Days 31–60 — distribution**

- 4 verified models, each announced.
- One technical article published and cross-posted.
- Scoop + Chocolatey; 2 awesome-list PRs; AlternativeTo listing live.
- Publish a real benchmark table (idle/load temperatures, RPM, noise where measurable) — the kind
  of page people link to.

**Days 61–90 — compounding**

- A "before/after" page with the thermal data and screenshots, linked from the README.
- A 3.2 release with one clearly requested feature from the issue tracker.
- Re-post the forum thread update; pitch one newsletter (ThinkPad-focused, Windows-tools roundups).
- Review Traffic → referrers and drop the two channels that produced nothing.

---

## 11. What not to do

- **Do not buy stars or use star-exchange groups.** It is detectable, it destroys the only trust
  signal a new repo has, and it violates GitHub's terms.
- **Do not post the same text to five subreddits in an hour.** Rewrite the angle for each, and read
  each community's self-promotion rules first.
- **Do not ask for upvotes** on HN or Reddit. It is the fastest way to get removed.
- **Do not ship claims you have not measured.** The verified-only policy is the project's best
  marketing asset; one exaggerated "supports all ThinkPads" line would undo it.
- **Do not add analytics or telemetry to the app to "measure growth".** The privacy guarantee is
  part of the pitch; use GitHub's traffic data instead.
