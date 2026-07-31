# Mini Git Desktop — Design

Date: 2026-07-31
Status: Approved

## 1. Scope

Build the full v1 described in the PRD: a from-scratch Git-like version control
engine in C++17 (object database, staging, commits, branches, checkout, status,
diff, merge) plus a Qt6 desktop UI in the style of GitHub Desktop, with
animated state transitions. Delivered as one repository, built in two layers:

1. `minigit_core` — headless static library implementing the VCS engine.
2. `minigit_desktop` — Qt6 GUI that consumes `minigit_core` directly (no
   subprocess/CLI shelling out).

A `minigit` CLI and a `minigit_tests` (doctest) binary are also built, both
linking `minigit_core`, for debugging and verification.

### Non-goals (deferred, not part of this build)

- Real networking: push/pull/fetch/remotes. The UI's Push/Pull buttons exist
  and animate, wired to a stub that simulates success — a future sub-project
  plugs in real transport.
- Tags, stash, rebase, cherry-pick.
- Byte-compatibility with real Git's binary object/pack format.
- Streaming/chunked I/O for very large files (whole-object in memory is fine
  at this scale).
- Rename detection in diffs; interactive (UI-driven) conflict resolution
  beyond inserting conflict markers into files.
- Full gitignore semantics: only `*`, `?`, and a trailing `/` for dir-only
  patterns are supported (no `**`, no negation).

## 2. Repository layout & on-disk formats

```
<project>/
├── .minigit/
│   ├── objects/<xx>/<38 remaining hex chars>   # zlib-compressed objects
│   ├── refs/heads/<branch-name>                # file containing 40-hex SHA
│   ├── HEAD                                    # "ref: refs/heads/main\n" or raw SHA (detached)
│   ├── index                                   # staging area, plain text
│   └── config                                  # plain key=value lines
└── .minigitignore                              # optional, project root
```

Mini Git is **conceptually** identical to Git (content-addressed objects,
tree of trees, commit DAG, refs, index) but is **not** byte-compatible with
real Git — tree/commit payloads use simple sorted text instead of Git's
binary encoding, which keeps objects human-inspectable (an explicit PRD goal)
and is not a portability requirement.

### Object envelope

Every object is stored as:

```
"<type> <byte-length-of-payload>\0<payload>"
```

`type` ∈ `{blob, tree, commit}`. The SHA-1 of this full envelope (header +
NUL + payload) is the object's 40-hex-char ID. The envelope bytes are
zlib-deflated before being written to
`.minigit/objects/<id[0:2]>/<id[2:]>`.

### Blob payload

Raw bytes of the file, unmodified.

### Tree payload

One line per entry, **sorted by name** (so identical directory contents
always hash identically):

```
<mode> <type> <sha1>\t<name>\n
```

`mode` is `100644` (file) or `040000` (directory); `type` is `blob` or
`tree`.

### Commit payload

```
tree <sha1>
parent <sha1>          # zero lines for a root commit, one for a normal
                        # commit, two for a merge commit
author <name> <email> <unix-timestamp>
message

<message body, may be multi-line>
```

### Index (`.minigit/index`)

Plain text, one staged file per line, sorted by path:

```
<mode> <sha1> <size> <mtime> <path>
```

### Refs / HEAD / config

- `refs/heads/<name>`: 40-hex commit SHA + newline.
- `HEAD`: `ref: refs/heads/<name>\n` (attached) or a raw 40-hex SHA
  (detached).
- `config`: plain `key=value` lines (`user.name`, `user.email`,
  `core.defaultBranch`).

### `.minigitignore`

Line-based, `#` comments and blank lines skipped. Each remaining line is a
glob pattern matched against the path relative to the repo root, supporting
`*` (any run of chars except `/`), `?` (one char), and a trailing `/`
meaning "match this directory and everything under it".

## 3. Core module architecture

`Utils/`
- `SHA1`: from-scratch RFC 3174 implementation — `sha1(bytes) -> 40-hex string`.
- `Compression`: thin zlib wrapper — `compress(bytes) -> bytes`,
  `decompress(bytes, expectedSize) -> bytes`.
- `FileUtils`: read/write whole file, ensure directory exists, recursive
  directory listing, path joining.
- `IgnoreMatcher`: loads `.minigitignore`, `isIgnored(relPath) -> bool`.

`Core/`
- `ObjectStore`: `writeObject(type, payload) -> id`,
  `readObject(id) -> {type, payload}`, `exists(id) -> bool`. Owns
  compression + hashing + storage path layout.
- `Blob`: helper to build a blob payload from file bytes.
- `Tree`: `TreeEntry{mode, type, sha, name}`;
  `build(vector<TreeEntry>) -> payload` (sorts, serializes);
  `parse(payload) -> vector<TreeEntry>`.
- `Commit`: `CommitData{tree, parents[], authorName, authorEmail,
  timestamp, message}`; `serialize`/`parse`; `create(repo, data) -> id`.
- `Index`: in-memory map of `path -> {mode, sha, size, mtime}`;
  `load()`, `save()`, `add(path)`, `remove(path)`, `clear()`, `list()`.
- `Refs`: `resolveRef(name) -> optional<sha>`, `updateRef(name, sha)`,
  `listBranches()`, `createBranch(name, startPoint)`, `deleteBranch(name)`,
  `getHead()` / `setHead()` (attached-branch or detached-SHA).
- `Repository`: top-level façade — `init(path)`, `open(path)`, wires
  ObjectStore + Index + Refs together, `buildTreeFromIndex() -> treeSha`
  (recursively groups flat index paths into a tree of trees),
  `commit(message, author) -> commitId`, `log() -> vector<CommitInfo>`
  (walks first-parent from HEAD; merge commits' second parent is not
  auto-followed in the linear log).
- `Checkout`: restores the working directory from a tree, recursively;
  refuses to clobber uncommitted changes unless forced. Used for both
  branch checkout and detached-HEAD commit checkout.
- `StatusEngine`: computes three sets — **staged** (index vs HEAD tree:
  Added/Modified/Deleted), **unstaged** (working dir vs index:
  Modified/Deleted), **untracked** (in working dir, not in index, not
  matched by `.minigitignore`).
- `DiffEngine`: Myers diff over line arrays (`split on '\n'`), producing an
  edit script of Equal/Insert/Delete. Files with a NUL byte in the first
  8000 bytes are treated as binary and reported as "Binary files differ"
  instead of line-diffed.
- `Merge`: `findMergeBase(a, b)` (ancestor-set intersection over parent
  links); `merge(branchName) -> MergeResult{UpToDate, FastForward, Success,
  Conflicts[paths]}`. Fast-forwards when possible; otherwise does a
  path-by-path three-way merge (take theirs if only theirs changed, take
  ours if only ours changed, conflict-marker both if both changed the same
  path) and writes `<<<<<<<`/`=======`/`>>>>>>>` markers into the working
  file and index for each conflicting path. No auto-resolution beyond that;
  the merge commit itself is left to the user to create after resolving.

### Error handling

Exceptions (`std::runtime_error`, or a purpose-named subclass such as
`CheckoutError`) for unrecoverable conditions (corrupt object, missing
repository, I/O failure). `std::optional` for expected "not found" lookups
(e.g. resolving a ref that doesn't exist yet). The CLI and the Qt UI each
catch at their own top-level boundary and present a friendly message; the
core library never prints or exits the process.

## 4. CLI (`minigit`)

Thin wrapper over `Repository`/`Core` used for debugging and as a working
reference for the GUI's calls into the same API. Subcommands: `init`,
`add <paths...|.>`, `commit -m <msg>`, `status`, `log`, `branch
[list|create|delete] <name>`, `checkout <branch|commit>`, `diff [path]`,
`merge <branch>`.

## 5. Qt6 Desktop UI (`minigit_desktop`)

GitHub Desktop-style three-pane shell:

- **Sidebar**: repository info, branch switcher, nav to History / Branches /
  Settings.
- **Changes panel**: checkbox list of working-directory files with
  Modified/Added/Deleted badges, "Stage"/"Discard" actions, commit message
  box + Commit button.
- **History view**: a custom-painted commit graph (not a plain list) —
  nodes and connecting lines drawn on a `QGraphicsScene`/`QPainter`
  surface, laid out by generation/branch column, matching PRD section 15/23's
  branching diagrams visually.
- **Branch manager**: list + Create/Delete/Rename/Checkout.
- **Diff/file viewer**: side-by-side or unified colored +/- line view driven
  by `DiffEngine`.

### Visual differentiation & animation (explicit "make it not generic" requirements)

- Dark theme with a single accent color (not GitHub's exact palette — a
  distinct identity), consistent spacing/typography scale.
- Staging a file animates it (via `QPropertyAnimation`) from the "changes"
  list into the "staged" list rather than just re-rendering the list.
- Committing shows a short animated progress/success state (pulsing ring or
  checkmark morph) on the Commit button.
- New commits animate into the history graph (node fades/scales in, the
  connecting line draws itself) rather than an instant re-layout.
- Branch switching cross-fades the Changes panel content.
- Push/Pull buttons exist and run a real animated progress → success/failure
  sequence; the underlying operation is a stub (no networking exists yet)
  that succeeds after a short simulated delay — this keeps the UI complete
  and gives the future networking sub-project a clear seam to plug into.

The UI talks directly to `minigit_core` C++ classes in-process — never
shells out to the `minigit` CLI or to real `git`.

## 6. Testing

`doctest` (pulled via CMake `FetchContent`), one test file per core class
(`test_sha1`, `test_objectstore`, `test_index`, `test_tree`, `test_commit`,
`test_refs`, `test_status`, `test_diff`, `test_merge`, `test_checkout`) plus
one end-to-end integration test that runs `init → add → commit → branch →
checkout → merge` against a temp directory. The GUI is verified manually
(no automated UI tests in this pass).

## 7. Build system

Single top-level `CMakeLists.txt`, C++17:

- `minigit_core` (static lib): `Utils/*`, `Core/*`; links system zlib.
- `minigit` (executable): CLI, links `minigit_core`.
- `minigit_desktop` (executable): Qt6 Widgets app, links `minigit_core` +
  `Qt6::Widgets`.
- `minigit_tests` (executable): doctest, links `minigit_core`.

## 8. Build order

1. `Utils` (SHA1, compression, file utils) + their tests.
2. `ObjectStore`, `Blob`, `Tree`, `Commit` + tests — object database
   complete and independently verifiable.
3. `Index`, `Refs`, `Repository` (init/add/commit/log) + tests.
4. `Checkout`, `StatusEngine`, `IgnoreMatcher` + tests.
5. `DiffEngine`, `Merge` + tests.
6. `minigit` CLI wrapping all of the above.
7. `minigit_desktop` Qt6 UI, wired to `minigit_core`, with animations added
   once the static layout/behavior works.
