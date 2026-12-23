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
- [x] Verify the complete Windows build and test suite in CI (Run #76).
- [ ] Implement a real backend only after confirming a supported host environment.

## Milestone 0.5 — Runtime lifecycle
- [x] Define the state machine, conflict rules, logging requirements, and crash-recovery policy in [runtime-lifecycle.md](runtime-lifecycle.md).
- [x] Add runtime snapshot model and versioned persistence with conservative crash recovery.
- [x] Add tests for active-state recovery and bounded log storage.
- [x] Add lifecycle coordinator with per-VM operation locking and operation IDs.
- [x] Define asynchronous backend completion so implementations do not block the UI thread.
- [x] Connect runtime state and timestamped logs to the Start/Stop UI controls.
- [x] Add fake-backend tests for successful start/stop and duplicate start prevention.
- [x] Add fake-backend tests for backend failures, backend-confirmed restart eligibility, and stale completions.
- [x] Verify the updated Windows build and test suite in CI (Run #76).

## Milestone 0.6 — Real backend integration
- [x] Research candidate backends and document host/guest and licensing constraints in [backend-selection.md](backend-selection.md).
- [ ] Confirm a supported host OS and hardware environment.
- [ ] Select an existing virtualization backend suitable for that host.
- [x] Add initial host capability detection (OS, architecture, Windows-visible CPU virtualization capability).
- [ ] Detect Windows optional-feature availability and add actionable setup errors.
- [ ] Add VM boot media and storage configuration only when required by the selected backend.
- [ ] Verify start, stop, and guest shutdown on a real host.

## Longer-term research
- [ ] Evaluate platform constraints and Apple's licensing requirements.
- [ ] Document hardware and host compatibility before attempting macOS integration.

## Non-goals
- Reimplementing Apple's boot security or bypassing platform protections.
- Claiming generic PC compatibility for macOS.
- Building a new hypervisor before validating whether an existing supported backend is suitable.
