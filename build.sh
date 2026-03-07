#!/bin/sh -eux

set -o pipefail

export RUNTIME=docker
export SKIP_FLASHING_SUPPORT=1
./util/docker_build.sh monsgeek/m1_v5/m1_v5_uk:default
