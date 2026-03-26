#!/bin/sh -eux

set -o pipefail

export SKIP_FLASHING_SUPPORT=1
./util/docker_cmd.sh qmk compile -kb monsgeek/m1_v5/m1_v5_uk -km default --compiledb
