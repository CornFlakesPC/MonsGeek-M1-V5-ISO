#!/bin/sh -eux

set -o pipefail

docker run --rm -it \
    -v /dev/bus/usb:/dev/bus/usb \
    -w /qmk_firmware \
    -v /home/dennis/Development/m1v5/qmk_firmware:/qmk_firmware:z \
    -e SKIP_GIT= \
    -e SKIP_VERSION= \
    -e MAKEFLAGS= \
    ghcr.io/qmk/qmk_cli make monsgeek/m1_v5/m1_v5_uk:default:flash
