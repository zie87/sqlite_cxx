set shell := ["bash", "-euo", "pipefail", "-c"]

# Optional extra Meson native file, applied after the compiler's default one (CI uses it to pin compiler versions).
native_file := env("SQLITE_CXX_NATIVE_FILE", "")

# List the available recipes
default:
    @just --list

# Format all C++ sources in place with clang-format
format:
    git ls-files -z -- '*.hxx' '*.cxx' | xargs -0 clang-format -i

# Fail if any C++ source is not formatted (used by CI)
format-check:
    git ls-files -z -- '*.hxx' '*.cxx' | xargs -0 clang-format --dry-run --Werror

# Build and test, e.g. `just build gcc debug [c++20]`; output goes to build/<compiler>/<type>, or build/<compiler>/<type>-<std> for a non-default standard
build compiler="gcc" type="debug" std="c++17":
    #!/usr/bin/env bash
    set -euo pipefail
    case "{{type}}" in
      debug|release) ;;
      *) echo "unknown build type '{{type}}' (expected: debug, release)" >&2; exit 1 ;;
    esac
    case "{{std}}" in
      c++17) dir=build/{{compiler}}/{{type}} ;;
      c++20) dir=build/{{compiler}}/{{type}}-{{std}} ;;
      *) echo "unknown standard '{{std}}' (expected: c++17, c++20)" >&2; exit 1 ;;
    esac
    just _build {{compiler}} "$dir" --buildtype={{type}} -Dcpp_std={{std}}

# Build and test with AddressSanitizer + UBSan, e.g. `just sanitize clang`; output goes to build/<compiler>/sanitize
sanitize compiler="gcc":
    just _build {{compiler}} build/{{compiler}}/sanitize --buildtype=debug -Db_sanitize=address,undefined -Db_lundef=false

# Build and test with gcc and coverage instrumentation, then print a gcovr report; output goes to build/gcc/coverage
coverage:
    #!/usr/bin/env bash
    set -euo pipefail
    dir=build/gcc/coverage
    # Drop counters from earlier runs so the report reflects this run only.
    if [[ -d "$dir" ]]; then find "$dir" -name '*.gcda' -delete; fi
    just _build gcc "$dir" --buildtype=debug -Db_coverage=true
    # Sequential on purpose: parallel gcovr runs race on the temporary .gcov files they write.
    ninja -C "$dir" coverage-text
    ninja -C "$dir" coverage-html
    cat "$dir/meson-logs/coverage.txt"
    echo "HTML report: $dir/meson-logs/coveragereport/index.html"

# Generate the API documentation with Doxygen (fails on warnings); output goes to build/doxygen/html
doxygen:
    #!/usr/bin/env bash
    set -euo pipefail
    export SQLITE_CXX_VERSION=$(sed -n "s/^ *version *: *'\([^']*\)'.*/\1/p" meson.build)
    # Doxygen creates only the last component of OUTPUT_DIRECTORY, not build/ on a fresh checkout.
    mkdir -p build/doxygen
    doxygen tools/Doxyfile
    echo "HTML documentation: build/doxygen/html/index.html"

# Configure <dir> for <compiler> on first use (setup args apply only then), compile, and run the tests
_build compiler dir +setup_args:
    #!/usr/bin/env bash
    set -euo pipefail
    case "{{compiler}}" in
      gcc)   export CC=gcc CXX=g++; toolchain=() ;;
      clang) unset CC CXX; toolchain=(--native-file tools/clang-libcxx.ini) ;;
      *) echo "unknown compiler '{{compiler}}' (expected: gcc, clang)" >&2; exit 1 ;;
    esac
    if [[ -n "{{native_file}}" ]]; then toolchain+=(--native-file "{{native_file}}"); fi
    if [[ ! -f "{{dir}}/build.ninja" ]]; then
      meson setup "{{dir}}" "${toolchain[@]}" {{setup_args}}
    fi
    meson compile -C "{{dir}}"
    meson test -C "{{dir}}" --print-errorlogs
