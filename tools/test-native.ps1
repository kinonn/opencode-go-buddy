# Runs the native PlatformIO test environment with the MinGW toolchain
# installed by 'pio platform install windows_x86'. On machines where gcc is
# already on PATH this wrapper still works.
$mingw = Join-Path $env:USERPROFILE '.platformio\packages\toolchain-gccmingw32\bin'
if (Test-Path $mingw) {
    $env:PATH = "$mingw;$env:PATH"
}
pio test -e native @args
exit $LASTEXITCODE
