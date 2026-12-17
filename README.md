# OpenNevada - Open Source Video Editor

OpenNevada is a lightweight, open-source video editing software inspired by Sony Vegas Pro. It's designed to be compatible with modern graphics cards and drivers while providing a streamlined editing experience.

## Features

- Timeline-based editing interface
- Support for multiple video formats
- GPU acceleration for modern graphics cards
- Cross-platform compatibility (Windows, Linux, macOS)
- Modular architecture for easy extensibility

## System Requirements

- Windows 10/11, Linux, or macOS
- Modern graphics card with OpenGL 3.3+ support
- 4GB RAM minimum (8GB recommended)
- 2GB available disk space

## Building

### Prerequisites

- CMake 3.16 or higher
- Qt 5.15 or higher
- FFmpeg development libraries
- C++17 compatible compiler

### Building on Windows

```bash
mkdir build
cd build
cmake ..
cmake --build .
```

### Building on Linux

```bash
mkdir build
cd build
cmake ..
make
```

## License

This project is licensed under the MIT License - see the LICENSE file for details.

## Acknowledgments

- Inspired by Sony Vegas Pro
- Uses FFmpeg for media processing
- Qt framework for UI components
