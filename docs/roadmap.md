# Roadmap

## Milestone 0.1 — Launcher shell
- [x] Establish the public repository and project scope.
- [x] Add a minimal Qt Widgets application.
- [x] Add a Windows CI build.
- [x] Confirm the Windows CI build succeeds.
- [ ] Refine layout and accessibility.

## Milestone 0.2 — Configuration model
- [x] Define a versioned JSON VM configuration format.
- [x] Validate configuration and show clear errors.
- [x] Save and load VM configuration.
- [x] Add a settings dialog for VM name, CPU, memory, and disk size.
- [x] Add automated tests for validation and persistence.
- [ ] Keep hypervisor integration behind an interface.

## Milestone 0.3 — Multi-VM management
- [x] Give each VM a stable unique ID.
- [x] Store multiple VM configurations in one versioned collection.
- [x] Add create, select, edit, and delete operations.
- [x] Migrate the previous single-VM configuration without losing its settings.
- [x] Add tests for multiple VMs, duplicate names, and migration.
- [ ] Verify the full build and test suite in CI.

## Milestone 0.4 — Virtualization foundation
- [ ] Define a backend interface independently of the UI.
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
