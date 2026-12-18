#!/system/bin/sh
# The AddressSanitizer test build's wrap script (docs/port/ANDROID_DIAGNOSTICS_ASAN.md,
# "The AddressSanitizer build"; android/app/build.gradle -PicoAsan=true).
# Android runs it in place of the app's process in a debuggable app: the
# sanitizer's runtime is preloaded, its reports go to files/asan/asan.<pid>
# in the app's own data folder, and files/asan/options.txt there (when it is
# present) adds options, one a line (tools/phone_asan_sweep.py writes
# halt_on_error=0 into it for --keep-going). ICO_HEAP_ASAN_FREE=1: the
# game's allocator marks released blocks too (ico2/fumi/ios/memory.c, which
# this build compiles with ICO_HEAP_ASAN), so a read of one is a report.
HERE="$(cd "$(dirname "$0")" && pwd)"
DATA=/data/data/com.defnf.icopc/files/asan
mkdir -p "$DATA"
export ASAN_OPTIONS="log_to_syslog=false:allow_user_segv_handler=1:detect_stack_use_after_return=0:abort_on_error=1:detect_leaks=0:log_path=$DATA/asan:include_if_exists=$DATA/options.txt"
export ICO_HEAP_ASAN_FREE=1
export LD_PRELOAD="$HERE/libclang_rt.asan-aarch64-android.so"
exec "$@"
