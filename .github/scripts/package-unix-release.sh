#!/usr/bin/env bash
set -euo pipefail

# Run in the downloaded artifact directory with the output ZIP outside it.
archive=$1
executables=(
  launch_openmohaa_base
  launch_openmohaa_spearhead
  launch_openmohaa_breakthrough
  openmohaa
  omohaaded
)

# Artifact downloads reset regular files to 0644.
for executable in "${executables[@]}"; do
  if [[ ! -f "$executable" || -L "$executable" ]]; then
    echo "::error::Expected a regular executable in the artifact at $executable" >&2
    exit 1
  fi
done
chmod 0755 "${executables[@]}"
zip -9 -r "$archive" ./

extracted=$(mktemp -d)
trap 'rm -rf -- "$extracted"' EXIT
# Keep the verifier's umask from masking the archived mode.
(umask 000; unzip -q "$archive" "${executables[@]}" -d "$extracted")
for executable in "${executables[@]}"; do
  if [[ -z $(find "$extracted/$executable" -prune -type f -perm 0755) ]]; then
    echo "::error::Expected mode 0755 after extracting $executable from $archive" >&2
    exit 1
  fi
done
