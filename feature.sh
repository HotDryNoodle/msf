#!/usr/bin/env bash
set -euo pipefail
# usage: ./feature.sh 123 "手机号登录"
if [[ $# -ne 2 ]]; then
  echo "Usage: $0 <issue> <desc>"
  exit 1
fi

issue=$1
desc=$2

# 先把输入变量 $desc 处理成 $safe_desc
safe_desc=$(
printf '%s' "$desc" \
  | tr '[:upper:]' '[:lower:]' \
  | iconv -t utf-8 -c 2>/dev/null \
  | sed -e 's/[:：]/-/g' \
        -e 's/[ \t][ \t]*/-/g' \
        -e 's/[;；]/-/g' \
        -e 's/[~\^*?\\[\]]//g' \
        -e 's/@{/@_/g' \
        -e 's/\.\././g' \
        -e 's/^\.//g; s/\.$//g' \
        -e 's/^\///g; s/\/$//g' \
        -e 's/\/{2,}/\//g' \
        -e 's/^-\+\|-$//g'
)

# 6. 长度截断（留 50 字节给远程前缀仍安全）
(( ${#safe_desc} > 200 )) && safe_desc="${safe_desc:0:200}"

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