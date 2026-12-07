#!/bin/bash
# Login node only. Install headers (including measured layout patches) and rebuild benches.
# Does not submit a 592-core job. After this, submit the full list:
#   bash submit_mixable_100.sh    # 426
#   bash submit_err_ok.sh         # 437
#   bash submit_mix100_355.sh     # 355
set -euo pipefail
cd "$(dirname "$0")"
unset LD_PRELOAD
bash build_pinpreload.sh
bash compile_itk.sh
bash compile_benches.sh
echo PREPARE_OK
