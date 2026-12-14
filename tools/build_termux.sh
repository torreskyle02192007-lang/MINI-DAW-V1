#!/data/data/com.termux/files/usr/bin/bash
# MiniDAW: publish from Termux -> GitHub builds the Windows .exe -> download it.
#
#   bash tools/build_termux.sh
#
# What it does
#   1. makes sure git + GitHub CLI are installed and you are logged in
#   2. pushes this folder to your repo as ONE new commit on top of the existing
#      history (no force-push, nothing on GitHub is lost)
#   3. waits for the "Windows x64 build" GitHub Actions run
#   4. downloads MiniDAW-Windows-x64.zip (to your phone's Downloads folder)
#
# Settings (environment variables, all optional)
#   MINIDAW_REPO     owner/name of the GitHub repo   (default below)
#   MINIDAW_BRANCH   branch to push                   (default: main)
#   MINIDAW_NO_WAIT  set to 1 to push and exit without waiting for the build
set -euo pipefail

REPO="${MINIDAW_REPO:-torreskyle02192007-lang/MINI-DAW-V1}"
BRANCH="${MINIDAW_BRANCH:-main}"
# Testing hooks (not needed normally): a different remote URL, and skipping gh.
REMOTE_URL="${MINIDAW_REMOTE_URL:-https://github.com/${REPO}.git}"
SKIP_GH="${MINIDAW_SKIP_GH:-0}"

say()  { printf '\n\033[1;36m==> %s\033[0m\n' "$*"; }
die()  { printf '\n\033[1;31mERROR: %s\033[0m\n' "$*" >&2; exit 1; }

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
[[ -f CMakeLists.txt && -d Source ]] || die "Run this from the MiniDAW folder (CMakeLists.txt not found in $ROOT)."

# ---------------------------------------------------------------- 1. tools
say "Checking tools"
missing=()
command -v git >/dev/null || missing+=(git)
if [[ "$SKIP_GH" != 1 ]]; then command -v gh >/dev/null || missing+=(gh); fi
if (( ${#missing[@]} )); then
  if command -v pkg >/dev/null; then
    echo "Installing: ${missing[*]}"
    pkg install -y "${missing[@]}"
  else
    die "Please install: ${missing[*]}"
  fi
fi

PY="$(command -v python3 || command -v python || true)"
if [[ -n "$PY" ]]; then
  say "Source checks"
  "$PY" tools/check_source.py | tail -n 1
else
  echo "(python not installed - skipping local source checks; GitHub runs them too)"
fi

# ----------------------------------------------------------------- 2. login
if [[ "$SKIP_GH" != 1 ]]; then
  if ! gh auth status >/dev/null 2>&1; then
    say "Log in to GitHub (choose: GitHub.com -> HTTPS -> Login with a web browser)"
    gh auth login -h github.com -p https -w
  fi
  gh auth setup-git
  LOGIN="$(gh api user --jq .login)"
  echo "Logged in as: $LOGIN"
fi

if [[ -z "$(git config --global user.name || true)" ]]; then
  git config --global user.name  "${LOGIN:-MiniDAW user}"
fi
if [[ -z "$(git config --global user.email || true)" ]]; then
  if [[ "$SKIP_GH" != 1 ]]; then
    UID_NUM="$(gh api user --jq .id)"
    git config --global user.email "${UID_NUM}+${LOGIN}@users.noreply.github.com"
  else
    git config --global user.email "minidaw@example.invalid"
  fi
fi

# ------------------------------------------------------------------ 3. push
say "Preparing commit for $REPO ($BRANCH)"
[[ -d .git ]] || git init -q -b "$BRANCH"
git checkout -q -B "$BRANCH" 2>/dev/null || true
if git remote get-url origin >/dev/null 2>&1; then
  git remote set-url origin "$REMOTE_URL"
else
  git remote add origin "$REMOTE_URL"
fi

if [[ "$SKIP_GH" != 1 ]] && ! gh repo view "$REPO" >/dev/null 2>&1; then
  say "Repo $REPO does not exist yet - creating it (public)"
  gh repo create "$REPO" --public
fi

if git ls-remote --exit-code --heads origin "$BRANCH" >/dev/null 2>&1; then
  git fetch -q origin "$BRANCH"
  # Point at the remote history but keep THIS folder's files as the new truth.
  git reset -q --soft "origin/$BRANCH"
fi

git add -A
CHANGED=1
if git diff --cached --quiet; then
  CHANGED=0
  echo "No file changes compared to GitHub."
else
  git commit -q -m "Make MiniDAW build for Windows: fix compile errors, add tests, CI release" \
    -m "Fixes JuceHeader.h includes, the AdvancedWorkflow header split, JUCE 8 API changes and an undo/redo crash. CI now runs tests and publishes MiniDAW-Windows-x64.zip."
  git --no-pager log --oneline -n 3
fi

say "Pushing"
git push -u origin "HEAD:$BRANCH"
SHA="$(git rev-parse HEAD)"

if [[ "$SKIP_GH" == 1 ]]; then
  say "Done (gh steps skipped)"; exit 0
fi

# ----------------------------------------------------------- 4. wait + fetch
if [[ "${MINIDAW_NO_WAIT:-0}" == 1 ]]; then
  say "Pushed. Build progress: https://github.com/$REPO/actions"
  exit 0
fi

say "Waiting for the Windows build to start"
RUN_ID=""
if (( CHANGED == 0 )); then
  gh workflow run windows-build.yml --repo "$REPO" --ref "$BRANCH"
  sleep 5
fi
for _ in $(seq 1 40); do
  RUN_ID="$(gh run list --repo "$REPO" --workflow windows-build.yml --commit "$SHA" \
            --limit 1 --json databaseId --jq '.[0].databaseId // empty' 2>/dev/null || true)"
  [[ -n "$RUN_ID" ]] && break
  sleep 3
done
[[ -n "$RUN_ID" ]] || die "Could not find the build run. Open https://github.com/$REPO/actions"

say "Building on GitHub (first build takes ~15-25 min; later ones are faster)"
echo "Live page: https://github.com/$REPO/actions/runs/$RUN_ID"
if ! gh run watch "$RUN_ID" --repo "$REPO" --exit-status --interval 20; then
  echo
  echo "---- last lines of the failing step ----"
  gh run view "$RUN_ID" --repo "$REPO" --log-failed 2>/dev/null | tail -n 60 || true
  die "The Windows build failed. Copy the lines above and send them to Claude."
fi

say "Downloading the Windows build"
if [[ -d "$HOME/storage/downloads" ]]; then DEST="$HOME/storage/downloads"; else DEST="$ROOT/artifacts"; fi
mkdir -p "$DEST"
if gh release download latest --repo "$REPO" --pattern 'MiniDAW-Windows-x64.zip' --dir "$DEST" --clobber 2>/dev/null; then
  :
else
  gh run download "$RUN_ID" --repo "$REPO" --name MiniDAW-Windows-x64 --dir "$DEST"
fi

say "SUCCESS"
echo "Windows build saved to: $DEST/MiniDAW-Windows-x64.zip"
echo "Also downloadable on any PC: https://github.com/$REPO/releases/tag/latest"
echo "On Windows: unzip, run MiniDAW.exe (SmartScreen: More info -> Run anyway)."
