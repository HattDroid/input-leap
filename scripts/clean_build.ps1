
# The following packets need to be installed via Chocolatey in order to run this script:
# cmake, openssl, aqt (version 3.1.17), InnoSetup
# Qt needs to be installed either manually or by running:
# aqt install-qt windows desktop 6.4.2 win64_msvc2019_64 -O C:\Qt
# or
# aqt install-qt windows desktop 5.15.2 win64_msvc2019_64 -O C:\Qt
# Note that Powershell may need to be restarted in order to changes to take effect.

# run from the top of the source tree, one level up from this script
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)

function Fail($message) {
    Write-Output $message
    Pop-Location
    exit 1
}

$bonjour_path = '.\deps\BonjourSDKLike'

New-Item -Force -ItemType Directory -Path .\deps | Out-Null
Invoke-WebRequest 'https://github.com/nelsonjchen/mDNSResponder/releases/download/v2019.05.08.1/x64_RelWithDebInfo.zip' -OutFile 'deps\BonjourSDKLike.zip'
# a third party's file, built into the program: only the known one (as in CI)
$hash = (Get-FileHash deps\BonjourSDKLike.zip -Algorithm SHA256).Hash
if ($hash -ne 'AAD489258D047E396A43EFFF4270571C82E7DA5D33CBA1710B784B66FD4011F9') {
    Remove-Item deps\BonjourSDKLike.zip
    Fail "BonjourSDKLike.zip has changed (SHA-256 $hash), not using it"
}
if (Test-Path -LiteralPath $bonjour_path) {
    Remove-Item -LiteralPath $bonjour_path -Recurse
}

# CMake configuration expects this to be absolute path
$bonjour_path = -join((Get-Location).Path, '\', $bonjour_path);

Expand-Archive .\deps\BonjourSDKLike.zip -DestinationPath .\deps\BonjourSDKLike
Remove-Item deps\BonjourSDKLike.zip

# the newest Visual Studio of any edition (Community, Professional,
# Enterprise, Build Tools), from the tool its installer provides
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs_year = ''
if (Test-Path -LiteralPath $vswhere) {
    $vs_year = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property catalog_productLineVersion
}
switch ($vs_year) {
    '2022' { $vs_version = 'Visual Studio 17 2022' }
    '2019' { $vs_version = 'Visual Studio 16 2019' }
    default { Fail "Could not find Visual Studio 2019 or 2022 with the C++ tools" }
}

Write-Output "Using $vs_version";

$build_type = 'Release';
if ($env:B_BUILD_TYPE -ne $null) {
    $build_type = $env:B_BUILD_TYPE;
}
$qt_major_version = '6';
if ($env:B_QT_MAJOR_VERSION -ne $null) {
    $qt_major_version = $env:B_QT_MAJOR_VERSION;
}
$qt_root = (Resolve-Path C:\Qt\$qt_major_version*\* 2>$null).Path;
if ($env:B_QT_ROOT -ne $null) {
    $qt_root = $env:B_QT_ROOT;
} elseif ($qt_root -eq $null) {
    Fail "Could not find Qt and B_QT_ROOT is not provided"
}

Write-Output "Using Qt at $qt_root";

# Inno Setup's installer doesn't put it on PATH
$iscc = (Get-Command ISCC -ErrorAction SilentlyContinue).Source
if (-not $iscc) {
    $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
}
if (-not (Test-Path -LiteralPath $iscc)) {
    Fail "Could not find Inno Setup 6 (ISCC.exe)"
}

if (Test-Path -LiteralPath build) {
    Remove-Item -LiteralPath build -Recurse;
}
New-Item -Force -ItemType Directory -Path .\build | Out-Null
pushd build

try {
    $env:BONJOUR_SDK_HOME="$bonjour_path"
    cmake .. -G "$vs_version" -A x64 `
        "-DCMAKE_BUILD_TYPE=$build_type" `
        "-DCMAKE_PREFIX_PATH=$qt_root" `
        "-DQT_DEFAULT_MAJOR_VERSION=$qt_major_version" `
        -DDNSSD_LIB="$bonjour_path\Lib\x64\dnssd.lib" `
        -DCMAKE_INSTALL_PREFIX=qvkvm-install
    if ($LASTEXITCODE) { throw "cmake configure failed ($LASTEXITCODE)" }

    cmake --build . --parallel --config $build_type --target install
    if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }
    & $iscc /Qp installer-inno\qvkvm.iss
    if ($LASTEXITCODE) { throw "installer failed ($LASTEXITCODE)" }
} finally {
    popd
    Pop-Location
}
