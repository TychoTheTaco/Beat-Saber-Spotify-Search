# Exit immediately if any command fails
$ErrorActionPreference = "Stop"

$env:ANDROID_NDK_HOME = (qpm ndk resolve -q)

python tools/build_and_run.py --clean --build-only --build-type release
