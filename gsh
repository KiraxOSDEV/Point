#!/usr/bin/env bash
set -e

cmd="${1:-}"
shift || true

case "$cmd" in
  push)
    msg="${*:-update}"
    git add -A
    if git diff --cached --quiet; then
      echo "Нет изменений для коммита."
      exit 0
    fi
    git commit -m "$msg"
    git push origin HEAD
    ;;
  fetch)
    git fetch origin --prune
    ;;
  *)
    echo "Использование:"
    echo "  bash gsh push [сообщение коммита]"
    echo "  bash gsh fetch"
    exit 1
    ;;
esac