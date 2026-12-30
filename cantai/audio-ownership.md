# Local Cantai audio ownership

Version 0.22.1 adds a separate review and Recycle Bin command for verified lost references in the local Windows profile. Unattributed WAVs and the general cache remain read-only.

The Disk view scans immediate cache namespaces under the current MuseSampler cache, counting each render_cache/chunks directory once. Sizes are logical WAV bytes. Shared files appear in each owning score's totals. The global count does not sum those totals. Multiple versions count only distinct isolated takes with WAV files and a single fragment owner. They may include older revisions.

The reverse lookup separates registered requests, retained takes without a known owner, unreferenced isolated takes and general cache audio. Only the exact CM request format identifies an isolated take. Content and timing metadata alone do not prove ownership or release. The diagnostic list cannot supply IDs to the deletion command. Partial scans are flagged and changed preferences invalidate the report. Scans are point-in-time observations and must be refreshed after changes by other programs.

## Registered scores and link snapshots

The 0.21.9 toolbar cleanup is scoped to the saved full score. It uses positive ownership in this local profile, including a recorded range for a known Cantai part and a content signature. It never uses the reverse lookup's list of unreferenced folders. A missing fragment label alone does not establish ownership. Active takes, all playing parts, explicit choices, snapshots, favorites, protected and shared requests are excluded. The separate selective review still requires a verified linked replacement.

Confirmation submits the exact list for a fresh scan. The planner simulates the missing files while preserving the original request order. The active assignments, clip boundaries, layer signatures and immutable audio must match. A changed inventory, choice or file can stop the run. Each take is checked again before recycling its WAVs. The operation yields between takes and is not atomic. A file already recycled remains in the Windows Recycle Bin if a later step fails. References to unknown copies or other profiles remain outside this model.

A saved score with Cantai fragments adds a display name under `documents/<score>/<document>`. The initial key is the digest of the canonical case-folded path. Version 0.22.8 records the current path digest, physical identity digest and move status under `locations/<score>/<document>`. The physical digest uses the volume serial, file index and creation time on fixed local NTFS volumes with a single hard link. No absolute path is stored here.

A new path with one matching physical identity reuses the original document key, including its link snapshots and SQLite history. Replacing the file in place updates the observed identity. A different file at the original path after a move receives a separate key. Existing document keys are never merged. Multiple registered documents block snapshot changes and removal. Pre-upgrade paths, cross-volume transfers, unavailable identity and ambiguous matches can therefore still require review. The inventory cannot detect unobserved files. Shared score IDs still share the cache namespace and playback preferences.

The inventory counts distinct fragment codes and request IDs per cache namespace. Requests may be unfinished or missing audio. Shared counts include multiple fragment owners and ambiguous document paths. The current score’s take list checks the actual files. Neither view identifies global orphans.

`snapshots/<score>/<timestamp-uuid>` stores versioned JSON with the document digest and per-fragment link evidence. Each isolated link records its choice, range, recorded content signature and the names, byte lengths and modification times of its playing files. These are identity checks, not a byte-for-byte backup. Snapshots retain the entire take until explicitly removed. General cache matches are excluded.

Restoring runs the playback planner before writing choices. It requires the saved links to match and unrelated active assignments to stay intact. The profile stores a return point and explicit playback choices together, then the model rebuilds and checks playback. This does not roll back notes, lyrics, the cache, protections or other scores. External file changes can still race playback. The index cannot protect against manual file deletion or clearing the native cache.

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

## Local inventory in 0.22.0

The Windows build uses the system SQLite library. The database `cantai-inventory.sqlite3` lives alongside the INI. A completed scan records the generation, observation time, document path digests, score and fragment identifiers, isolated take IDs, retention state and relative WAV names with sizes and modification times. The additive origins table stores local display titles, staff and voice numbers and the last known measure span where available. It stores no lyrics, audio or absolute score paths. Older scans can fall back to a fragment code and score ID.

The first scan establishes a baseline. Each later scan updates last-seen markers and preserves earlier owners. A missing INI key cannot erase those owners. Deleting the database loses this evidence. Opening a registered score, completing queue work and inspecting storage can refresh the inventory. File enumeration and writes run off the audio thread. The scanner rechecks preferences and isolated WAV metadata before committing. A failure rolls back the transaction and blocks batch cleanup. The single-file command also checks for conflicting historical owners.

A lost link becomes a review candidate only when no registered owner or retention remains, the prior ownership evidence includes a known document, range and content signature, and the WAV set passes checks against the stored metadata. A changed file or ambiguous document can prevent classification. A metadata match cannot prove byte identity. Even an apparently orphaned take may belong to another profile. The shared or historical group overlaps the registered total.

## Location review and cleanup in 0.22.9

The Locations view includes every document digest in the local SQLite history, even after its active reference disappears. It distinguishes legacy entries, files identified during a previous observation, verified moves and history-only records. A shared ID remains a conflict. The view displays digests and snapshot counts. It cannot infer an old path or merge documents from a title match.

An orphan candidate now requires one registered document with a recorded path digest and a physical identity digest for **each** former score. A missing, malformed or ambiguous location blocks selection even if the historical WAV metadata matches. Opening a score at its original path can supply the missing evidence. These records describe past observations. They cannot establish that the source file still exists today or exclude references in another profile.

The source filter partitions candidates by score ID. A take that previously belonged to multiple scores goes into a separate group. Changing scope clears selection. The C++ checks run independently of the visible filter, both at preview and after confirmation.

## Reviewing lost links in 0.22.1

The command accepts only IDs from the current verified orphan set. Every historical owner must have matching file metadata and a single document digest still present in the profile. Current playback, including additional divisi parts, excludes a take. The confirmation shows former owners and totals. A second scan compares the selection, files, preferences and origins, then checks the playback plan with all selected takes omitted.

Each take requires the confirmed SQLite generation and a fresh inspection of its files. The process rechecks the profile and file identity before each move. Files move individually to the Windows Recycle Bin. If interrupted, restore all moved layers to their original locations before retrying. Other profiles and unregistered copies remain outside this check. Manual restoration does not recreate a missing INI reference.

## Longer-term inventory design

The following model describes additional evidence needed before global removal or deduplication can be considered.

| Record | Identity and relationships |
| --- | --- |
| Document | Local document ID, score cache ID, last verified revision and scan time. Preserve separate records for copies with the same cache ID. Ask for clarification if a move and a copy cannot be distinguished. |
| Fragment | Document, part, staff, voice, tick range and content revision. Keep the display hash as a lookup hint. |
| Take | Isolated request ID or a cache-scoped identifier, render parameters, provenance and lifecycle state. Include failed, in-flight and incomplete requests. |
| File | Cache root, relative path, layer, size, timestamp and optional verified byte digest. A numeric WAV filename is only meaningful in its cache namespace. |
| Reference | Many-to-many links from fragment revisions to takes and layers. Retain the source of each link, playback choice, protection, favorite, validation and explicit release. |
| Scan | Which sources were inspected, errors, generation number and completion status. Publish complete snapshots atomically. |

Import existing evidence without changing the INI or WAV files. Retain unresolved references even if the corresponding score is closed, absent or on a disconnected drive. Never infer release from the disappearance of a path. Make scans idempotent and preserve explicit decisions across rescans.

## Requirements for any future removal

1. **Keep** every referenced, protected, favorite, in-flight or incompletely scanned take. A previous version can still be useful for undo. A validated choice in one score cannot release a reference in another.
2. **Unknown** covers legacy files, absent provenance, conflicting IDs, missing metadata and incomplete scans. Show these separately. A file with zero known links starts here.
3. **Permanent removal** would require positive provenance, an explicit release of all known references, a complete inventory and no retention flags. The inventory never empties the Windows Recycle Bin.
4. **Duplicate bytes** require a full file digest and byte comparison before proposing consolidation. Matching notes, durations or request signatures cannot establish identical audio. Group duplicates for review without changing filenames or links.

A later removal proposal should require an explicit preview, recheck all references and file identities under a consistent snapshot, reject links outside the cache, and abort on concurrent changes. Quarantine complete takes with a restoration manifest before any permanent removal. Restoration must work after interruption and refuse to overwrite a replacement file.

## Long-term acceptance checks

- Two scores use one take. Releasing it from one still identifies the other as an owner, including after restart.
- A copied score shares its cache ID with the original. A missing or renamed document leaves its bindings intact.
- A score edit makes a take stale. Undo restores it. A failed request never counts as a usable take.
- Two identical WAV files have different owners. The inventory reports duplicate bytes and keeps both references.
- An old WAV with no metadata remains unknown. Corrupt settings, an interrupted scan or a newly protected layer prevent any proposed removal.
