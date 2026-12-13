#!/usr/bin/env bash
# Builds the Pianoteq module for the Ableton Move (aarch64), in Docker.
#
# Usage:  ./scripts/build.sh
#
# Output:
#   dist/pianoteq/              the directory that goes onto the Move
#     dsp.so                    the module
#     lib/*.so                  inert stand-ins for libraries Pianoteq links but
#                               a headless host never uses (the Move lacks them)
#     module.json, help.json
#   dist/pianoteq-module.tar.gz the same, for a GitHub release
#
# Pianoteq itself is not part of the build: see README.md.
set -euo pipefail
cd "$(dirname "$0")/.."
REPO="$(pwd)"
. scripts/docker.sh

ID=pianoteq
IMAGE="$(builder_image "$REPO")"
rm -rf dist
run_docker run --rm -v "$(docker_path "$REPO")":/work "$IMAGE" bash /work/scripts/in-docker/build.sh
cp src/pianoteq/module.json src/pianoteq/help.json "dist/$ID/"
( cd dist && tar -czf "$ID-module.tar.gz" "$ID/" )
echo "==> dist/$ID/ and dist/$ID-module.tar.gz"
