set shell := ["bash", "-euo", "pipefail", "-c"]

# List the available recipes
default:
    @just --list

# Format all C++ sources in place with clang-format
format:
    git ls-files -z -- '*.hxx' '*.cxx' | xargs -0 clang-format -i

# Configure (if needed), build and test, e.g. `just build gcc debug`; output goes to build/<compiler>/<type>
build compiler="gcc" type="debug":
    #!/usr/bin/env bash
    set -euo pipefail
    case "{{compiler}}" in
      gcc)   cxx=g++ ;;
      clang) cxx=clang++ ;;
      *) echo "unknown compiler '{{compiler}}' (expected: gcc, clang)" >&2; exit 1 ;;
    esac
    case "{{type}}" in
      debug|release) ;;
      *) echo "unknown build type '{{type}}' (expected: debug, release)" >&2; exit 1 ;;
    esac
    dir="build/{{compiler}}/{{type}}"
    if [[ ! -f "$dir/build.ninja" ]]; then
      CXX="$cxx" meson setup "$dir" --buildtype={{type}}
    fi
    meson compile -C "$dir"
    meson test -C "$dir" --print-errorlogs
