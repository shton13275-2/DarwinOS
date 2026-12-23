# Roadmap

## Milestone 0.1 — Launcher shell
- [x] Establish the public repository and project scope.
- [x] Add a minimal Qt Widgets application.
- [x] Add a Windows CI build.
- [x] Confirm the Windows CI build succeeds.
- [ ] Refine layout and accessibility.

## Milestone 0.2 — Configuration model
- [x] Define a versioned JSON VM configuration format (schema version 1).
- [x] Validate configuration and show clear errors.
- [x] Save and load one VM configuration.
- [x] Add a settings dialog for VM name, CPU, memory, and disk size.
- [x] Add automated tests for configuration validation and persistence.
- [ ] Keep hypervisor integration behind an interface.

## Milestone 0.3 — VM management
- [ ] Detect supported virtualization backends.
- [ ] Show VM lifecycle state.
- [ ] Add start and stop operations only for supported, permitted environments.

## Longer-term research
- [ ] Evaluate platform constraints and Apple's licensing requirements.
- [ ] Document hardware and host compatibility before attempting macOS integration.

## Non-goals for the prototype
- Reimplementing Apple's boot security or bypassing platform protections.
- Claiming generic PC compatibility for macOS.
- Building a new hypervisor before validating whether an existing supported backend is suitable.
