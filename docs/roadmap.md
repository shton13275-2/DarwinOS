# Roadmap

## Milestone 0.1 — Launcher shell
- [x] Establish the public repository and project scope.
- [x] Add a minimal Qt Widgets application.
- [x] Add a Windows CI build.

## Milestone 0.2 — Configuration model
- [x] Define a versioned JSON VM configuration format.
- [x] Validate configuration and show clear errors.
- [x] Save and load VM configuration.
- [x] Add automated tests for validation and persistence.

## Milestone 0.3 — Multi-VM management
- [x] Give each VM a stable unique ID.
- [x] Store multiple VM configurations in one versioned collection.
- [x] Add create, select, edit, and delete operations.
- [x] Migrate the previous single-VM configuration without losing its settings.
- [x] Add tests for multiple VMs, duplicate names, and migration.

## Milestone 0.4 — Backend boundary
- [x] Define a backend-independent VM lifecycle state model.
- [x] Define a common virtualization backend interface.
- [x] Add a safe unavailable-backend implementation.
- [x] Route Start requests through the backend interface.
- [x] Test that an unavailable backend never claims a VM started or stopped.
- [ ] Verify the complete Windows build and test suite in CI.
- [ ] Implement a real backend only after confirming a supported host environment.

## Milestone 0.5 — Runtime lifecycle
- [ ] Persist or reconstruct VM runtime status safely.
- [ ] Add asynchronous start/stop operations for a supported backend.
- [ ] Surface backend logs and actionable errors.
- [ ] Prevent conflicting operations on the same VM.

## Longer-term research
- [ ] Evaluate platform constraints and Apple's licensing requirements.
- [ ] Document hardware and host compatibility before attempting macOS integration.

## Non-goals
- Reimplementing Apple's boot security or bypassing platform protections.
- Claiming generic PC compatibility for macOS.
- Building a new hypervisor before validating whether an existing supported backend is suitable.
