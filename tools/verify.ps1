# Runs the native unit tests and then builds the ESP32-C3 firmware.
$ErrorActionPreference = 'Stop'
& "$PSScriptRoot\test-native.ps1"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
pio run -e esp32c3
exit $LASTEXITCODE
