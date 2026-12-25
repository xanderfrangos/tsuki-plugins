# Makes the key that signs the Linux package, once. Tsuki only loads files signed with
# the key it was told about, so keep this one: a new key means installing again by hand.
# The key stays in your user folder on this PC, readable only by you. Never commit it.
param([string]$Key = "$HOME\.tsuki-plugins\signing-key.pem", [string]$OpenSsl = 'openssl')
$ErrorActionPreference = 'Stop'
if (Test-Path $Key) { throw "There already is a key in $Key" }
$folder = Split-Path $Key
if (!(Test-Path $folder)) { New-Item -ItemType Directory $folder | Out-Null }
& icacls $folder /inheritance:r /grant:r "${env:USERNAME}:(OI)(CI)F" | Out-Null
if ($LASTEXITCODE) { throw "Could not limit who can read $folder" }
& $OpenSsl genpkey -algorithm Ed25519 -out $Key 2>$null
if ($LASTEXITCODE -or !(Test-Path $Key)) { throw 'openssl could not make a key' }
Write-Host "Made $Key"
