#!/bin/sh
# SPDX-License-Identifier: MIT
#
# Linux entry point for the shared textfetch verification script.

set -eu
script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
exec sh "$script_dir/verify.sh" "$@"
