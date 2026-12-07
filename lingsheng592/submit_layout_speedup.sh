#!/bin/bash
# Retest only the eight layout-changed operators. Does not start a 426 sweep.
# Default matches the recorded check: 5 runs, no extra warmup drop.
# Official 426 protocol stays on submit_mixable_100.sh (RUNS=100, ITK_BENCH_WARMUP=10).
set -euo pipefail
source "$(cd "$(dirname "$0")" && pwd)/env.sh"
logdir="$HERE/results"
mkdir -p "$logdir"
export REPEATS="${REPEATS:-1}"
export RUNS="${RUNS:-5}"
export ITK_BENCH_WARMUP="${ITK_BENCH_WARMUP:-0}"
export CANDIDATES="${CANDIDATES:-$HERE/layout_speedup_ops.tsv}"
dsub -q q_hpcapp \
  -n itk-layout8 \
  -nl '!cn22976 !cn23018' \
  -R 'cpu=592,mem=65536MB' \
  -T 7200 \
  -oo "$logdir/layout_speedup.out" \
  -eo "$logdir/layout_speedup.err" \
  bash -lc "REPEATS=$REPEATS RUNS=$RUNS ITK_BENCH_WARMUP=$ITK_BENCH_WARMUP CANDIDATES='$CANDIDATES' bash '$HERE/run_mixable_100.sh'"
echo "SUBMITTED layout8 REPEATS=$REPEATS RUNS=$RUNS WARMUP=$ITK_BENCH_WARMUP"
