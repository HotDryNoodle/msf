#!/usr/bin/env bash
set -euo pipefail
# usage: ./feature.sh 123 "手机号登录"
if [[ $# -ne 2 ]]; then
  echo "Usage: $0 <issue> <desc>"
  exit 1
fi

issue=$1
desc=$2

# 1. 去掉首尾空白，把英文冒号换成连字符
# 2. 用 iconv 把中文标点/空格转成英文空格（可选）
# 3. 统一把空白序列压缩成单个 '-'，去掉首尾 '-'
safe_desc=$(echo "$desc" \
  | tr ':' '-' \
  | sed -E 's/[[:space:]]+/-/g; s/^-+|-+$//g')

# 如果处理后为空，兜底用 issue 号
if [[ -z $safe_desc ]]; then
  safe_desc=$issue
fi

branch="feature/#${issue}-${safe_desc}"

# 本地是否已存在
if git show-ref --quiet "refs/heads/$branch"; then
  echo "Branch $branch already exists locally, checkout it:"
  git checkout "$branch"
else
  echo "Create and checkout $branch"
  git checkout -b "$branch"
fi

# 远端是否已存在
if git ls-remote --heads origin "$branch" | grep -q "$branch"; then
  echo "Remote branch exists, set upstream only"
  git branch --set-upstream-to="origin/$branch" "$branch"
  git pull --ff-only
else
  echo "Push to origin"
  git push -u origin "$branch"
fi

echo "Done. Now you are on branch: $branch"