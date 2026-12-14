# Native reference job handoff — experimental
The shared Skell Intelligence assistant can emit an unexecuted `reference.compare` handoff for a named, explicitly authorized same-take reference. This local Python worker validates it against a separate human-selected registry and the exact dry, reference, candidate preview and native renderer SHA256 fingerprints. It never uses a transcript as a file path or executable.

Registry JSON schema: `skell.intelligence.local-reference.v1`; fields: `context` (same surface/id/revision as handoff), `referenceId`, `sourceId`, `pairConfirmed: true`, and `files` with dry, reference, preview, renderer objects each containing a relative `file` and 64-character lowercase `sha256`. The registry and files are local-only. Keep them out of git. This adapter assumes a trusted local directory not modified concurrently; the ticket is not authentication or a security sandbox. Exact renderer binary must already have been independently compiled and verified.
```sh
python tools/intelligence_reference_job.py approved-handoff.json local-registry.json --confirm --check-only
python tools/intelligence_reference_job.py approved-handoff.json local-registry.json --confirm --output new-experimental-run
```
Check-only validates identity, path and fingerprints without executing any renderer. Explicit local confirmation and a new output directory are mandatory for actual optimization. The existing optimizer still validates candidate mapping pins, same-take alignment, training selection and independent holdout. Never automatically promote. Eleven local Python routing/validation tests passed against exact committed sources. No native render was performed by these tests. Native UI job creation, actual paired render and real listening validation remain outstanding.
