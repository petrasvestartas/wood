#!/usr/bin/env bash
# The last CI runs of wood and of every template repository (the submodules in .gitmodules), one line per workflow:
# its result, branch, commit and age, and the link to it. Needs the GitHub CLI, logged in (gh auth login).
#   bash tools/template_ci.sh            main of every repository
#   bash tools/template_ci.sh <branch>   that branch instead
#   bash tools/template_ci.sh --failed   only what is failing on main, with the failing jobs
set -euo pipefail
cd "$(dirname "$0")/.."
BRANCH=main
FAILED=0
case "${1:-}" in
    --failed) FAILED=1 ;;
    "") ;;
    *) BRANCH=$1 ;;
esac

repos="petrasvestartas/wood"
for url in $(git config -f .gitmodules --get-regexp '\.url$' | awk '{print $2}'); do
    repos="$repos $(echo "$url" | sed -E 's#https://github.com/##; s#\.git$##')"
done

for repo in $repos; do
    runs=$(gh run list --repo "$repo" --branch "$BRANCH" --limit 20 \
        --json workflowName,status,conclusion,headSha,createdAt,url \
        -q 'group_by(.workflowName)[] | max_by(.createdAt) | [.workflowName, (if .status == "completed" then .conclusion else .status end), .headSha[0:7], .createdAt, .url] | @tsv' 2>/dev/null || true)
    if [ -z "$runs" ]; then
        [ "$FAILED" = 1 ] || printf '%-34s %-12s %s\n' "${repo#*/}" "no runs" "on $BRANCH"
        continue
    fi
    while IFS=$'\t' read -r workflow result sha created url; do
        [ "$FAILED" = 1 ] && [ "$result" != "failure" ] && continue
        printf '%-34s %-12s %-18s %s %s %s\n' "${repo#*/}" "$result" "$workflow" "$sha" "${created%T*}" "$url"
        if [ "$FAILED" = 1 ]; then
            gh run view "${url##*/}" --repo "$repo" --json jobs \
                -q '.jobs[] | select(.conclusion == "failure") | "    failing: \(.name)"'
        fi
    done <<< "$runs"
done
