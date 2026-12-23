# DarwinOS Lite

A lightweight launcher prototype and experimental platform for managing a macOS virtual machine in environments where virtualization is supported and permitted.

> **Status:** Early prototype. This project does not currently boot or run macOS. The first milestone is a small Windows launcher UI; virtualization integration will be evaluated separately and must respect Apple's software license and supported-host requirements.

## Current goals

- Build a minimal launcher UI with Qt 6.
- Display virtual-machine configuration and runtime status.
- Keep the launcher independent from any specific hypervisor at first.
- Add CI so changes can be compiled without a local development PC.

## Project structure

```
DarwinOS/
├── .github/workflows/ build.yml
├── docs/roadmap.md
├── src/main.cpp
└── CMakeLists.txt
```

## Build

Requirements: CMake 3.21+, a C++17 compiler, and Qt 6 Widgets.

```sh
cmake -S . -B build
cmake --build build --config Release
```

## Scope and limitations

DarwinOS Lite starts as a launcher and VM-management experiment, not a replacement for Apple's boot chain, XNU, or macOS. Actual macOS virtualization depends on Apple's licensing terms and compatible Apple hardware/software. No compatibility bypasses are part of this project.

## Contributing

Issues and pull requests are welcome. Please keep changes focused on the current milestone and document platform-specific assumptions.
