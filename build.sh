#!/usr/bin/env bash
# Builds extra_teams_2026.dll (twilight.extra-teams-2026, src/extra_teams.cpp) and extra_teams_2025.dll
# (twilight.extra-teams-2025, src/extra_teams_2025.cpp) with LLVM clang for x86_64-pc-windows-msvc. Arg 1: the Swofty SDK include folder
# (packages/sdk/include in https://github.com/Swofty-Developments/SwoftyLauncher). YEARS="2026" builds one of them.
set -euo pipefail
cd "$(dirname "$0")"
SDK="${1:?usage: ./build.sh /path/to/SwoftyLauncher/packages/sdk/include}"
mkdir -p out
for Y in ${YEARS:-2025 2026}; do
  clang++ --target=x86_64-pc-windows-msvc -std=c++23 -O2 -Wall -Wextra -D_CRT_SECURE_NO_WARNINGS -DXT_YEAR=$Y \
      -fms-runtime-lib=static -I"$SDK" -shared -o out/extra_teams_$Y.dll "src/$([ $Y = 2025 ] && echo extra_teams_2025.cpp || echo extra_teams.cpp)"
  rm -f out/extra_teams_$Y.lib out/extra_teams_$Y.exp
  echo built out/extra_teams_$Y.dll
done
