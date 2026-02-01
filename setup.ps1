param (
    [string]$Triplet = ""
)

if (-not (Test-Path vcpkg)) {
    Write-Host "Cloning vcpkg..."
    git clone https://github.com/microsoft/vcpkg.git
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if (-not (Test-Path vcpkg\vcpkg.exe)) {
    Write-Host "Bootstrapping vcpkg..."
    .\vcpkg\bootstrap-vcpkg.bat
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if (-not (Test-Path build)) {
    New-Item -ItemType Directory -Path build
}

Write-Host "Configuring CMake..."
$cmakeArgs = @("-S", ".", "-B", "build", "-DCMAKE_TOOLCHAIN_FILE=vcpkg/scripts/buildsystems/vcpkg.cmake")
if ($Triplet) {
    $cmakeArgs += "-DVCPKG_TARGET_TRIPLET=$Triplet"
}

cmake @cmakeArgs