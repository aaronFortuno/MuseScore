# Local Cantai audio ownership

Design proposal for a future read-only inventory. Version 0.18 leaves the storage format and cleanup commands unchanged.

## What we can establish today

The local profile stores a partial index in `cantai-favourites.ini`. The table describes logical QSettings keys. A score ID identifies a cache namespace. Copies of a document can share it.

| Evidence | What it establishes | What remains unknown |
| --- | --- | --- |
| `takes/<score>/<fragment>` | Ordered isolated request IDs, registered before submission | Whether rendering succeeded or the score still uses a take |
| `ranges/<score>/<fragment>` | Part, staff, voice and tick bounds | Whether the notes or lyrics still match |
| `content/<take>`, `noOoh/<take>` | Recorded content signature and render option when known | Complete synthesis parameters for older takes |
| `play/<score>/<fragment>` | Explicit choice of a particular layer with file timestamp | Other documents and implicit playback choices |
| `protected/…` and per-score favorite stamps | Explicit retention requests | Unrecorded uses of a file |
| Prepared metadata and WAV inspection | Files, available layers and possible musical matches | Exclusive ownership |

The existing bulk review checks other registered references, explicit choices, protections, favorites and the presence of a verified linked replacement. It considers isolated takes belonging to the open score. The single-WAV command has separate checks. Neither command establishes a complete history of every document. A candidate in the batch renderer is evidence for avoiding duplicate synthesis only.

## First milestone

Build a local, rebuildable SQLite index alongside the current preferences. Start with read-only scans of the audio cache and preferences. Update the index when a score is opened, saved or copied, when a request starts or completes, and when a choice or protection changes. Keep file I/O and transactions off the audio thread. Store no score text, lyrics or audio in the index. Keep local paths private and exclude them from diagnostic exports by default.

| Record | Identity and relationships |
| --- | --- |
| Document | Local document ID, score cache ID, last verified revision and scan time. Preserve separate records for copies with the same cache ID. Ask for clarification if a move and a copy cannot be distinguished. |
| Fragment | Document, part, staff, voice, tick range and content revision. Keep the display hash as a lookup hint. |
| Take | Isolated request ID or a cache-scoped identifier, render parameters, provenance and lifecycle state. Include failed, in-flight and incomplete requests. |
| File | Cache root, relative path, layer, size, timestamp and optional verified byte digest. A numeric WAV filename is only meaningful in its cache namespace. |
| Reference | Many-to-many links from fragment revisions to takes and layers. Retain the source of each link, playback choice, protection, favorite, validation and explicit release. |
| Scan | Which sources were inspected, errors, generation number and completion status. Publish complete snapshots atomically. |

Import existing evidence without changing the INI or WAV files. Retain unresolved references even if the corresponding score is closed, absent or on a disconnected drive. Never infer release from the disappearance of a path. Make scans idempotent and preserve explicit decisions across rescans.

## Decisions for review

1. **Keep** every referenced, protected, favorite, in-flight or incompletely scanned take. A previous version can still be useful for undo. A validated choice in one score cannot release a reference in another.
2. **Unknown** covers legacy files, absent provenance, conflicting IDs, missing metadata and incomplete scans. Show these separately. A file with zero known links starts here.
3. **Possible orphan** requires positive provenance, an explicit release of all known references, a complete inventory and no retention flags. Report evidence and estimated reclaimable bytes. This first milestone offers no removal command.
4. **Duplicate bytes** require a full file digest and byte comparison before proposing consolidation. Matching notes, durations or request signatures cannot establish identical audio. Group duplicates for review without changing filenames or links.

A later removal proposal should require an explicit preview, recheck all references and file identities under a consistent snapshot, reject links outside the cache, and abort on concurrent changes. Quarantine complete takes with a restoration manifest before any permanent removal. Restoration must work after interruption and refuse to overwrite a replacement file.

## Acceptance checks

- Two scores use one take. Releasing it from one still identifies the other as an owner, including after restart.
- A copied score shares its cache ID with the original. A missing or renamed document leaves its bindings intact.
- A score edit makes a take stale. Undo restores it. A failed request never counts as a usable take.
- Two identical WAV files have different owners. The inventory reports duplicate bytes and keeps both references.
- An old WAV with no metadata remains unknown. Corrupt settings, an interrupted scan or a newly protected layer prevent any proposed removal.
