#!/bin/bash
# Submit one-round retest of mixable_candidates.tsv (426 float-vs-double ops).
# Integer and same-both-sides ops are listed in integer_functions.tsv and are not run.
# ITK_BENCH_WARMUP drops the first N of RUNS (RUNS=100 and WARMUP=10 averages the last 90).
set -euo pipefail
source "$(cd "$(dirname "$0")" && pwd)/env.sh"
logdir="$HERE/results"
mkdir -p "$logdir"
export REPEATS="${REPEATS:-1}"
export RUNS="${RUNS:-100}"
# Drop the first 10 of 100 so the recorded mean is the last 90.
export ITK_BENCH_WARMUP="${ITK_BENCH_WARMUP:-10}"
RESULTS_ARG=""
if [[ -n "${RESULTS:-}" ]]; then
  mkdir -p "$RESULTS"
  RESULTS_ARG="RESULTS='$RESULTS'"
fi
# 100 inner runs ≈ day-scale; allow 72h wallclock.
dsub -q q_hpcapp \
  -n itk-mix100 \
  -nl '!cn22976 !cn23018' \
  -R 'cpu=592,mem=65536MB' \
  -T 259200 \
  -oo "$logdir/mixable100.out" \
  -eo "$logdir/mixable100.err" \
  bash -lc "REPEATS=$REPEATS RUNS=$RUNS ITK_BENCH_WARMUP=$ITK_BENCH_WARMUP $RESULTS_ARG bash '$HERE/run_mixable_100.sh'"
echo "SUBMITTED mixable100 REPEATS=$REPEATS RUNS=$RUNS WARMUP=$ITK_BENCH_WARMUP logdir=$logdir"
