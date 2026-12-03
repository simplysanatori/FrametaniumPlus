# core2 handoff (rate limit, lane B's api.h requests, Discover labels)

Branch `lane/core2` from main, a commit per task plus two follow-ups (rate limit, Add App re-lookup), not pushed. Build and tests as always:
`cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build` (8 suites, all pass, offline).

## 1. Rate limit: releases.atom first

Checks used to cost one API call per app (17 apps = about 3 checks an hour without a token). Now:

- `GitHub::releasesFeedFirst()` (src/core/sources/github.cpp) reads `https://github.com/<owner>/<repo>/releases.atom`
  first. That host isn't API rate-limited. No token goes to it.
- Per repo, `~/.cache/frametanium-plus/http/<sha1 of the API url>.feed.json` keeps the feed's ETag, every tag seen and
  each entry's `<updated>`, plus when the API last answered. It's only written after a good API answer, so a
  rate-limited API call never leaves a 304 hiding a new tag.
- The cached API answer is reused (no API call) when the feed is a 304, or a 200 whose tags were all seen and whose
  entries' `<updated>` didn't change. Anything else goes to the API, as before (conditional, with its ETag).
- Seen = API tags plus the feed's tags at that API fetch. The feed also lists plain tags with no release (BaijiVR's feed
  has 10 entries, the API 3), so "every feed tag is in the API answer" alone would never hold.
- A changed `<updated>` covers a release edited in place (prerelease made a full release).
- Extra guards, because the feed doesn't see assets: the API again when the newest release was under an hour old at
  the last API answer (CI still uploading), when it had no downloads and was under 7 days old, or when the cached
  answer is older than 24 h (at most 17 calls a day).
- Feed failure of any kind (no answer, 404, 429, not a feed) = the API, as before.
- If only those guards wanted the API and it can't answer (rate limit, offline), the cached answer stands (the feed
  says nothing is new); the state isn't touched, so the next check asks again.
- Once the API says the limit is used up (403/429 with remaining 0, or retry-after), no API request goes out until
  GitHub's reset (per token, process-wide). checkAll and Update All no longer stop at the first rate-limited app: the
  rest run on the feed, and the ones that really need the API fail at once with "try again after HH:mm".
- `Engine::check` and `Engine::releases(id)` (the app page list) use it. Installs, resolve and rollback still call the
  API (`GitHub::releases`), since they need assets and digests now.
- `FTPLUS_GITHUB_WEB` points the feed at a fake (tests); ctest and `TempHome` set it to a dead port.

Conditional API requests: `If-None-Match` is sent with the stored ETag (tested in tst_github, `etagTokenAndRateLimit`,
and again in `feedFirst`). Whether a 304 counts against the limit: not measured, on purpose (the budget was in use).
From memory, not re-checked: GitHub's docs say a 304 doesn't count when the request is authorized; unauthenticated
is unclear. To measure on the
next real run: note `x-ratelimit-remaining` across two 304s for the same repo (`GET /rate_limit` itself is free).

I probed the feed twice with curl (BaijiVR): weak ETag `W/"..."`, and `If-None-Match` gets a 304.

Tests (tst_github): `parsesRecordedFeed` (trimmed real feed, tests/fixtures/github/simplysanatori__BaijiVR.releases.atom;
tags with `/`; non-feeds refused), `feedFirst` (first run = feed + API; 304 = no API call; changed feed with the same
tags = no API call and its ETag kept; new tag = API, conditional; new tag + API 403 = the next check asks the API again;
edited entry = API; feed 404 / HTML = API; no cache dir = API; never the token on the feed), `feedFirstWaitsForANewRelease`,
`checkReadsTheFeedFirst` (Engine::check three times + releases(id) = one API call), `rateLimitLeavesTheFeed` (A has a
new tag and the API is out; B unchanged still checks OK, also past the 24 h guard, and no API request goes out).

## 2. api.h requests from lane B

api.h/types.h changes:

- `resolveUrl` returns `QFuture<Result<ResolvedApp>>`: `{config, latestVersion, assetName, installable}`. AppConfig
  stays as it was (it's the stored config). Add App shows "Latest x" and the download; a repo without a Frame
  download shows a Track only chip, "Add and install" is off, and Add adds it as track only. An AppImage pick sets
  the kind when Auto. Changing Include prereleases, Fallback or a regex looks it up again (after 0.8 s); a preview
  made with other pick options never forces track only.
- `needsConfirm` details always have `appId` (the engine adds it at every ask). JobTracker prefers it.
- Job signals: the real Core already posted everything queued; now documented in api.h, and tst_core
  (`multiAppSignals`) checks nothing fires during `install()` / `updateAll()`. FakeCore's cancel and "no" answers
  were synchronous; now queued too.
- Skipped vs failed (documented in api.h): ok = true with a message starting `skipped: `. Used when the user says no
  to Trust / Close it first / Pick a download / Pick the program (unless the job itself was cancelled), and in Update
  All for an app that had an update before its fresh check and none after. A skip writes no error marker.
  JobTracker counts skips apart ("Updated %1, skipped %2"), no snackbar for a skipped single job; the Update All
  window shows "Skipped: …" in grey, not as a failure. CLI `--install` exits 1 on a skip (nothing was installed).
  CLI `--update-all --yes` now exits 0 when an app was only skipped (untrusted installer, app running); before, those
  counted as failures (exit 1). The per-app lines still print "app: skipped: …".
- Progress: checkAll sends each app's own progress (Checking 10, then appFinished). updateAll's fresh check is the
  job's own 0-10 with no appId ("Checking for updates"), then each install reports its app's own 0-100 plus
  appFinished per app. JobTracker maps that to 10-100 for the overall bar. (Before, updateAll passed the overall %
  as the app's %, and the check phase put a "Checking" row on every app.)

Skipped (not trivial): icon path, has-uninstaller, current art per kind.

## 3. Discover labels

- Only entries checked and found to have no Frame download show "Link only" and "Track". Unchecked ones show "Add"
  (no chip). Adding one runs `resolveUrl` first ("Looking it up" on the button), then adds it with Discover's id and
  name, as track only if nothing fits. An error goes to the snackbar; "already in the list" just marks it Added.
- `Engine::resolve` writes `catalog-checks.json` before the "already in the list" check, so that answer is kept too.
  `Engine::check` writes it as well (only when it changes), so a track-only app that gains a Frame download shows
  Installable. Test in tst_catalog.
- Discover no longer reuses an app id that's taken (`addApp` replaces by id).
- FakeCore: frametop is now an unchecked entry to try this. Checked with the offscreen script: frametop says Add,
  frame-eyecal says Link only / Track; adding frametop resolves it and it turns Installable / Added.

## 4. Settings::theme

Already "light" on main; untouched.

## New strings

UI: Latest %1 (Add App preview) · Track only chip on the Add App preview (existing string) · Skipped: %1 (Update All
window) · Updated %1, skipped %2 (snackbar) · Looking it up on a Discover row (existing string).
Core messages (shown after "skipped: " or as errors): no update after the check · no download picked · no program
picked · %1 is running (%2) · Checking for updates (Update All's check step).

## Left / risks

- The feed decision rests on GitHub keeping the entry id format `tag:github.com,2008:Repository/<n>/<tag>`. If it
  changes, parsing fails and every check uses the API again (safe, just no saving).
- An asset re-uploaded to an old release (same tag, feed unchanged) is picked up within 24 h, not at once. Same for a
  deleted release: the rule only looks for new or edited tags, so it can linger up to 24 h.
- Real GitHub hasn't been hit by the new code; first real check run should show one API call per app, then none
  until something is released.
- Update All for an app that only becomes updatable during its own fresh check still installs it; the UI didn't list
  it, so its row only shows in the main list.
