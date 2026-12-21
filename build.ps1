param([switch]$Standard, [switch]$Diagnostic, [switch]$Ps4Log, [ValidateSet('Xbox','Switch','DS4','PS3','XboxOG','Hori','DInput','SInput','GameCube')][string]$ForceMode, [string]$CliPath)
$ErrorActionPreference = 'Stop'
if (!$CliPath) {
    $cmd = Get-Command arduino-cli.exe -ErrorAction SilentlyContinue
    if ($cmd) { $CliPath = $cmd.Source }
    else {
        $candidates = @("$env:ProgramFiles\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe", "$env:LOCALAPPDATA\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe")
        $CliPath = $candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    }
}
if (!$CliPath -or !(Test-Path -LiteralPath $CliPath)) { throw 'Arduino CLI not found. See README.md; install it or pass -CliPath.' }
if ($Standard -and ($Diagnostic -or $ForceMode -or $Ps4Log)) { throw "-Standard cannot be combined with diagnostic or forced-mode builds." }
if ($Ps4Log -and ($Diagnostic -or $ForceMode)) { throw "-Ps4Log is standalone." }
if ($Diagnostic -and $ForceMode) { throw 'Choose either -Diagnostic or -ForceMode.' }
$build = Join-Path $PSScriptRoot 'build'
$sketch = Join-Path $PSScriptRoot 'OpenPuck'
New-Item -ItemType Directory -Force $build | Out-Null
$uf2 = Join-Path $build 'OpenPuck.uf2'
$generated = Join-Path $build 'OpenPuck.ino.uf2'
foreach ($f in @($uf2,$generated)) { if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Force } }
$flags = ''
$cryptoArgs = @()
$checkArgs = @('--cli', $CliPath)
if (!$Diagnostic -and !$ForceMode) {
    $crypto = Join-Path $PSScriptRoot 'third_party/OpenPuckMbedTLS'
    $cryptoArgs = @('--library', $crypto)
} else {
    $checkArgs += '--without-mbedtls'
}
# Use the same preflight as make, before compiling either variant.
$pythonCmd = Get-Command py -CommandType Application -ErrorAction SilentlyContinue
$pythonPrefix = @()
if ($pythonCmd) { $pythonPrefix = @('-3') }
else {
    $pythonCmd = Get-Command python3 -CommandType Application -ErrorAction SilentlyContinue
    if (!$pythonCmd) { $pythonCmd = Get-Command python -CommandType Application -ErrorAction SilentlyContinue }
}
if (!$pythonCmd) { throw 'Python 3.10+ not found. See README.md.' }
$checker = Join-Path $PSScriptRoot 'tools/check_dependencies.py'
& $pythonCmd.Source @pythonPrefix $checker @checkArgs
if ($LASTEXITCODE -ne 0) { throw "Dependency check failed ($LASTEXITCODE). See README.md." }
$link = '-Wl,--wrap=tud_vendor_control_xfer_cb -Wl,--wrap=tud_descriptor_string_cb'
if (!$Diagnostic -and !$ForceMode) { $flags += ' -DPORT_PS4_LOG=1'; $link += ' -Wl,--wrap=dcd_event_handler' }
if ($Standard) { $flags += " -DPORT_NO_DIAGNOSTICS=1" }
if ($Diagnostic) { $flags += ' -DPORT_DIAG_CDC=1' }
$modes = @{Xbox=1; Switch=4; DS4=8; PS3=9; XboxOG=10; Hori=2; DInput=11; SInput=12; GameCube=14}
if ($ForceMode) { $flags += " -DPORT_FORCE_MODE=$($modes[$ForceMode])" }
& $CliPath compile --fqbn 'rp2040:rp2040:rpipico:freq=120,usbstack=tinyusb,flash=2097152_65536' --build-path $build --build-property "build.extra_flags=$($flags.Trim())" --build-property "compiler.c.elf.extra_flags=$link" @cryptoArgs $sketch
if ($LASTEXITCODE -ne 0) { throw "Compile failed ($LASTEXITCODE). No new UF2 is available." }
if (!(Test-Path -LiteralPath $generated)) { throw 'Build did not create OpenPuck.ino.uf2.' }
Move-Item -LiteralPath $generated -Destination $uf2 -Force
$file = Get-Item -LiteralPath $uf2
Write-Host "UF2: $($file.FullName) ($($file.Length) bytes)"
