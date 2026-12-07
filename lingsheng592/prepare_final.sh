#!/bin/bash
# Login node only. Install headers (including measured layout patches) and rebuild benches.
# Does not submit a 592-core job. After this, submit the 426 mixable list:
#   bash submit_mixable_100.sh
set -euo pipefail
cd "$(dirname "$0")"
unset LD_PRELOAD
bash build_pinpreload.sh
bash compile_itk.sh
bash compile_benches.sh
echo PREPARE_OK
