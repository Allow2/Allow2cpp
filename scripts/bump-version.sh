#!/usr/bin/env bash
# bump-version.sh — Standardised version bumping for Allow2 C++ SDK
# Usage: ./scripts/bump-version.sh [prerelease|patch|minor|major] [--preid alpha|beta|rc]
#
# CMake only supports 3-part versions (no prerelease suffix), so prerelease
# versions are tracked via git tags while CMakeLists.txt stays at base version.
#
# Examples:
#   ./scripts/bump-version.sh prerelease --preid alpha   # v2.0.0-alpha.1 → v2.0.0-alpha.2
#   ./scripts/bump-version.sh patch                       # 2.0.0 → 2.0.1 (updates CMakeLists.txt)
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION_FILE="CMakeLists.txt"
BUMP="${1:-prerelease}"
PREID=""
if [[ "${2:-}" == "--preid" ]]; then PREID="${3:-alpha}"; fi

# Get latest version tag (preferred) or fall back to CMakeLists.txt
OLD=$(git tag -l 'v*' --sort=-v:refname | head -1 | sed 's/^v//')
if [[ -z "$OLD" ]]; then
  OLD=$(grep 'project(allow2cpp VERSION' "$VERSION_FILE" | sed 's/.*VERSION \([0-9.]*\).*/\1/')
fi

# Parse: 2.0.0 or 2.0.0-alpha.1
if [[ "$OLD" =~ ^([0-9]+)\.([0-9]+)\.([0-9]+)(-([a-z]+)\.([0-9]+))?$ ]]; then
  MAJOR="${BASH_REMATCH[1]}"
  MINOR="${BASH_REMATCH[2]}"
  PATCH="${BASH_REMATCH[3]}"
  PRE_TYPE="${BASH_REMATCH[5]:-}"
  PRE_NUM="${BASH_REMATCH[6]:-}"
else
  echo "Cannot parse version: $OLD" >&2; exit 1
fi

case "$BUMP" in
  prerelease)
    PRE="${PREID:-${PRE_TYPE:-alpha}}"
    if [[ "$PRE_TYPE" == "$PRE" && -n "$PRE_NUM" ]]; then
      NEW="${MAJOR}.${MINOR}.${PATCH}-${PRE}.$((PRE_NUM + 1))"
    else
      NEW="${MAJOR}.${MINOR}.${PATCH}-${PRE}.1"
    fi
    ;;
  patch) NEW="$MAJOR.$MINOR.$((PATCH + 1))" ;;
  minor) NEW="$MAJOR.$((MINOR + 1)).0" ;;
  major) NEW="$((MAJOR + 1)).0.0" ;;
  *) echo "Usage: $0 [prerelease|patch|minor|major] [--preid alpha|beta|rc]" >&2; exit 1 ;;
esac

# Update CMakeLists.txt for stable releases (CMake doesn't support prerelease suffixes)
BASE_VER="${MAJOR}.${MINOR}.${PATCH}"
if [[ "$BUMP" != "prerelease" ]]; then
  BASE_VER="${NEW}"
fi
CMAKE_OLD=$(grep 'project(allow2cpp VERSION' "$VERSION_FILE" | sed 's/.*VERSION \([0-9.]*\).*/\1/')
if [[ "$BASE_VER" != "$CMAKE_OLD" ]]; then
  sed -i "s/project(allow2cpp VERSION ${CMAKE_OLD}/project(allow2cpp VERSION ${BASE_VER}/" "$VERSION_FILE"
  git add "$VERSION_FILE"
  git commit -m "v$NEW"
fi

echo "$OLD → $NEW"
git tag "v$NEW"
echo "Tagged v$NEW — push with: git push origin master --tags"
