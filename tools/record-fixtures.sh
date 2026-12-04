#!/bin/bash
# One-off: records release lists for the tests (tests/fixtures/github/<owner>__<repo>.releases.json, and GitLab, Forgejo).
# Trimmed to the fields we read. Run by hand, never in a loop or from the tests.
set -euo pipefail
out="$(dirname "$0")/../tests/fixtures/github"
mkdir -p "$out"
repos=(simplysanatori/AzaharVR simplysanatori/KartFrame simplysanatori/GalaxyFrame simplysanatori/PrimedFrame
       simplysanatori/OpenFrame simplysanatori/LegendFrame simplysanatori/AwakeningFrame
       simplysanatori/moonlight-xr-steam-frame simplysanatori/BaijiVR simplysanatori/FramePassthrough
       DaVarga/bs-manager Revivedx/SavageWindRecomp remotesojourner/frameplayerx baketnk/frame-yap coah80/framecorder)
for r in "${repos[@]}"; do
  gh api "repos/$r/releases?per_page=10" | jq '[.[] | {tag_name, name, draft, prerelease, created_at, published_at,
      html_url, body: ((.body // "") | .[0:400]),
      assets: [.assets[] | {name, size, digest, content_type, updated_at, browser_download_url}]}]' \
    > "$out/${r%%/*}__${r##*/}.releases.json"
  echo "$r: $(jq length "$out/${r%%/*}__${r##*/}.releases.json") releases"
done
for r in simplysanatori/AzaharVR baketnk/frame-yap; do
  gh api "repos/$r" | jq '{full_name, name, description, html_url, owner: {login: .owner.login}, default_branch}' \
    > "$out/${r%%/*}__${r##*/}.repo.json"
done
# GitLab and Forgejo, the same way (tests/fixtures/gitlab, tests/fixtures/forgejo).
fx="$(dirname "$0")/../tests/fixtures"
mkdir -p "$fx/forgejo" "$fx/gitlab"
curl -fsS "https://git.eden-emu.dev/api/v1/repos/eden-emu/eden/releases?limit=2" | jq '[.[] | {tag_name, name, draft, prerelease,
    created_at, published_at, body: ((.body // "") | .[0:400]), assets: [.assets[] | {name, size, browser_download_url}]}]' \
  > "$fx/forgejo/eden-emu__eden.releases.json"
curl -fsS "https://gitlab.com/api/v4/projects/gitlab-org%2Fcli/releases?per_page=2" | jq '[.[] | {tag_name, name, created_at,
    released_at, upcoming_release, description: ((.description // "") | .[0:400]),
    assets: {count: .assets.count, sources: .assets.sources, links: [.assets.links[] | {name, url, direct_asset_url, link_type}]}}]' \
  > "$fx/gitlab/gitlab-org__cli.releases.json"
