if (-not (Test-Path build)) {
    New-Item -ItemType Directory -Path build
}

Write-Host "Configuring CMake..."
cmake -S . -B build
