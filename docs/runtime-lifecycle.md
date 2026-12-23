# Runtime lifecycle design (Milestone 0.5)

This milestone makes VM lifecycle operations safe and observable before a real hypervisor is connected.

## Goals

- Keep the UI responsive while backend start/stop work is in progress.
- Represent each VM with an explicit lifecycle state.
- Reject duplicate or conflicting operations for the same VM.
- Record timestamped backend messages for diagnosis.
- Recover conservatively after an application restart. A saved `Running` value is never proof that a guest is still running.

## State model

```text
Stopped -> Starting -> Running -> Stopping -> Stopped
    |          |          |           |
    +----------+----------+-----------+-> Error
```

`Unsupported` means no backend can manage the VM. `Unknown` means the previous runtime could not be verified after restart. Only a backend may confirm `Running` or `Stopped` after querying the host process/hypervisor.

## Operation rules

1. Start is accepted only from `Stopped` (or a backend-verified recoverable state).
2. Stop is accepted only from `Running`.
3. While `Starting` or `Stopping`, another lifecycle request for that VM is rejected.
4. Every accepted operation gets an operation ID so stale completion callbacks cannot overwrite newer state.
5. Backend work runs asynchronously; completion is delivered back to the UI thread.
6. Backend output is appended to a bounded per-VM log with timestamps.
7. Errors retain a human-readable message and do not silently transition to `Running`.

## Persistence and crash recovery

Persist only diagnostic metadata: VM ID, last observed state, last transition time, and recent log entries. On application startup, any previously `Starting`, `Running`, or `Stopping` VM becomes `Unknown` until the backend verifies the actual host process. Never auto-start a VM during recovery.

If writing a runtime snapshot fails, the controller emits a persistence-failure notification and the launcher displays a warning. The in-memory lifecycle state remains available, but it must not be mistaken for durable state.

## Implementation order

- [x] Add runtime snapshot model and versioned persistence.
- [x] Add lifecycle coordinator with per-VM operation locking.
- [x] Add asynchronous backend completion and operation IDs.
- [x] Add bounded timestamped logs to the UI.
- [x] Add fake-backend tests for success, failure, duplicate requests, stale completions, restart recovery, and persistence failures.
- [x] Surface runtime snapshot write failures in the launcher.
- [ ] Connect a real backend only after a supported host and its required executable/API are confirmed.

## Out of scope

- Implementing a hypervisor from scratch.
- Claiming macOS guest support on unsupported hardware or hosts.
- Bypassing Apple's platform security or licensing requirements.
