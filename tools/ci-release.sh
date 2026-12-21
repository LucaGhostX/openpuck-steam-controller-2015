#!/usr/bin/env bash
# Only create a draft; the maintainer must review distribution requirements.
set -euo pipefail
cd "$(dirname "$0")/.."
verify_tag() {
  : "${RELEASE_TAG:?Missing RELEASE_TAG}"
  [[ "$RELEASE_TAG" =~ ^v[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z0-9][A-Za-z0-9.-]*)?$ ]]
  test "$(git rev-parse --verify "refs/tags/$RELEASE_TAG^{commit}")" = "$(git rev-parse HEAD)"
}
case "${1:-}" in
  verify) verify_tag ;;
  package)
    test -s release_assets/OpenPuck-Standard.uf2
    test -s release_assets/OpenPuck-Debug.uf2
    test -s release_assets/review/Standard/OpenPuck.ino.elf
    test -s release_assets/review/Debug/OpenPuck.ino.elf
    git diff --exit-code HEAD --
    rm -rf release_assets/review/dependency-notices
    rm -f release_assets/OpenPuck-Review.zip release_assets/OpenPuck-Dependency-Notices.zip
    git archive --format=zip --output=release_assets/OpenPuck-Source.zip HEAD
    git rev-parse HEAD > release_assets/review/source-commit.txt
    cp build-dependencies.json release_assets/review/
    python3 tools/collect-release-notices.py release_assets/review/dependency-notices
    # Keep ELF, maps and exact installed notices in the maintainer review bundle.
    (cd release_assets/review && zip -qr ../OpenPuck-Review.zip .)
    (cd release_assets/review/dependency-notices && zip -qr ../../OpenPuck-Dependency-Notices.zip .)
    (cd release_assets && sha256sum OpenPuck-Standard.uf2 OpenPuck-Debug.uf2 OpenPuck-Source.zip OpenPuck-Dependency-Notices.zip > SHA256SUMS)
    (cd release_assets && sha256sum -c SHA256SUMS)
    ;;
  draft)
    verify_tag
    : "${GH_TOKEN:?Missing GitHub token}"
    (cd release_assets && sha256sum -c SHA256SUMS)
    test -s release_assets/OpenPuck-Review.zip
    gh release create "$RELEASE_TAG" --repo "$GITHUB_REPOSITORY" --verify-tag --draft \
      --title "OpenPuck Steam Controller 2015 $RELEASE_TAG" \
      --notes "Standard and Debug builds. Maintainer: review NOTICE.md and the private draft review bundle, resolve redistribution and corresponding-source requirements, then remove the review-only asset before publishing. Replace these draft notes with public release notes." \
      release_assets/OpenPuck-Standard.uf2 release_assets/OpenPuck-Debug.uf2 \
      release_assets/OpenPuck-Source.zip release_assets/OpenPuck-Dependency-Notices.zip release_assets/SHA256SUMS release_assets/OpenPuck-Review.zip
    ;;
  *) echo "Usage: $0 verify|package|draft" >&2; exit 2 ;;
esac
