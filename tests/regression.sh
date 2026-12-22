#!/usr/bin/env bash
set -euo pipefail

ENGINE="${1:-./engine}"
tmp="$(mktemp)"
trap 'rm -f "$tmp"' EXIT

# Start-position move generation regression.
printf 'position startpos\nperft 1\nperft 2\nperft 3\nquit\n' | "$ENGINE" >"$tmp"
grep -Eq '^nodes 20 ' "$tmp"
grep -Eq '^nodes 400 ' "$tmp"
grep -Eq '^nodes 8902 ' "$tmp"

# Checkmate and stalemate must be distinguished at the root.
printf 'position fen 7k/6Q1/6K1/8/8/8/8/8 b - - 0 1\ngo depth 1\nstop\nquit\n' | "$ENGINE" >"$tmp"
grep -Fq 'info depth 0 score mate 0' "$tmp"
grep -Fq 'bestmove 0000' "$tmp"

printf 'position fen 7k/5Q2/6K1/8/8/8/8/8 b - - 0 1\ngo depth 1\nstop\nquit\n' | "$ENGINE" >"$tmp"
grep -Fq 'info depth 0 score cp 0' "$tmp"
grep -Fq 'bestmove 0000' "$tmp"

# Bare kings are an automatic draw, but the engine must still return a legal move.
printf 'position fen 8/8/8/8/8/8/4k3/7K w - - 0 1\ngo depth 1\nstop\nquit\n' | "$ENGINE" >"$tmp"
grep -Fq 'info depth 0 score cp 0' "$tmp"
grep -Eq '^bestmove [a-h][1-8][a-h][1-8][qrbn]?

echo "StockZero regression checks passed."
 "$tmp"

echo "StockZero regression checks passed."
