#!/bin/bash
set -e

# Create build directory
mkdir -p build

# Configure CMake
echo "Configuring CMake..."
cmake -S . -B build