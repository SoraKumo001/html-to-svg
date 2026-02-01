# litehtml + Cairo + FreeType Environment

This project sets up a C++ development environment using `litehtml`, `Cairo`, and `FreeType`.

## Prerequisites

- [Git](https://git-scm.com/)
- [CMake](https://cmake.org/)
- Visual Studio (with C++ development workload) or MSVC compiler.

## Setup and Build

1.  **Run the setup script**:
    This script will clone `vcpkg` locally (if not present), bootstrap it, and configure the CMake project.
    ```powershell
    .\setup.ps1
    ```

2.  **Build the project**:
    ```powershell
    cmake --build build
    ```

## Project Structure

- `vcpkg.json`: Dependency manifest.
- `CMakeLists.txt`: CMake configuration.
- `src/main.cpp`: Entry point that initializes all three libraries.
- `setup.ps1`: Automation script for dependencies and configuration.
