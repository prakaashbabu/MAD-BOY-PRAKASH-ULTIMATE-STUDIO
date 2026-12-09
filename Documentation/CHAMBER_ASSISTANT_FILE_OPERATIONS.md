# Chamber Assistant file operations

The Chamber Assistant owns a single configured root directory and provisions four independent work areas on startup:

- `BOSS1/` — Composer briefs, generated plans and track work records.
- `BOSS2/` — Intelligent Core decisions, task plans and approvals.
- `BOSS3/` — Research intake, evidence notes and findings.
- `Shared/` — Material intentionally shared between Office members.

The service currently supports the following internal Office task payloads:

| Payload | Behaviour |
|---|---|
| `LIST` | List the root directory. |
| `LIST:<relative-folder>` | List one folder, non-recursively. |
| `READ:<relative-file>` | Read a supported text file (maximum 1 MiB). |
| `CREATE_DIR:<relative-folder>` | Create a directory inside the configured root. |
| `WRITE:<relative-file>\n<contents>` | Create a new text file; existing files are never overwritten. |

Writes are limited to text/document formats: TXT, Markdown, CSV, JSON, XML, YAML, LOG and INI. Absolute paths, dot segments and parent traversal are rejected. Listing is capped at 250 entries. These operations run only when BOSS-2 dispatches a task to Chamber Assistant.

## Current boundary

The default root is currently selected by the plug-in processor under the user's application-data directory. A user-facing Settings folder picker, persisted custom root selection, import/export, PDF/audio/MIDI ingestion and file-content indexing are not implemented by this change. Those require separate UI, parsing and validation work; this document does not claim otherwise.

## Manual validation

1. Launch the plug-in and inspect the Office Assistant directory.
2. Confirm BOSS1, BOSS2, BOSS3 and Shared are present.
3. Dispatch LIST and LIST:BOSS1 through BOSS-2; confirm deterministic results.
4. Dispatch CREATE_DIR:BOSS1/briefs.
5. Dispatch WRITE:BOSS1/briefs/smoke.md followed by a newline and sample text.
6. Dispatch READ:BOSS1/briefs/smoke.md and confirm the text matches.
7. Confirm WRITE refuses to overwrite the same file.
8. Confirm READ:../outside.txt and CREATE_DIR:../outside are rejected.
9. Run the Windows build and CoreTests before merging. GitHub Actions are intentionally not triggered by this commit.
