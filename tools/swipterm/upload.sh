#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

read -r commit version < build/release
if [ -z "$version" ]; then
  version=${VERSION:-}
  if [ -z "$version" ]; then
    base=$(gmake -s -C ../.. ARCH=swipterm kernelversion)
    last=$(git ls-remote --refs origin "refs/tags/$base-*" | sed -nE 's/^.*-([0-9]+)$/\1/p' | sort -n | tail -1)
    version=$base-$((${last:-0} + 1))
  fi
  echo "$commit $version" > build/release
fi

digest=$(shasum -a 256 build/kernel.tar.gz)
digest="sha256:${digest%% *}"
release=$(gh api 'repos/{owner}/{repo}/releases?per_page=100' | jq -c --arg tag "$version" '.[] | select(.tag_name == $tag)')
if [ -z "$release" ]; then
  release=$(gh api 'repos/{owner}/{repo}/releases' -F draft=true -f tag_name="$version" -f name="$version" \
    -f target_commitish="$commit" -f body="kernel $(git rev-parse --short "$commit")")
elif [ "$(jq -r .target_commitish <<< "$release")" != "$commit" ]; then
  echo "Release $version already exists for a different commit" >&2
  exit 1
fi

url=$(jq -r .url <<< "$release")
asset=$(gh api "$url/assets" --jq '.[] | select(.name == "kernel.tar.gz")')
if ! jq -e --arg digest "$digest" '.state == "uploaded" and .digest == $digest' <<< "${asset:-null}" > /dev/null; then
  if [ "$(jq -r .draft <<< "$release")" != true ]; then
    echo "Release $version already exists with a different kernel archive" >&2
    exit 1
  fi
  if [ -n "$asset" ]; then
    gh api -X DELETE "$(jq -r .url <<< "$asset")"
  fi
  upload=$(jq -r '.upload_url | split("{")[0]' <<< "$release")
  gh api "$upload?name=kernel.tar.gz" -H 'Content-Type: application/gzip' --input build/kernel.tar.gz |
    jq -e --arg digest "$digest" '.state == "uploaded" and .digest == $digest' > /dev/null
fi
if [ "$(jq -r .draft <<< "$release")" = true ]; then
  gh api -X PATCH "$url" -F draft=false --jq .html_url
else
  jq -r .html_url <<< "$release"
fi
