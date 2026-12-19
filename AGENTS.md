# ULTRA agent guidelines

## Core rules

- Follow C++23 and the C++ Core Guidelines where practical.
- Preserve nearby style; avoid unrelated reformatting.
- Allman braces, two-space indentation; omit braces only for simple one-statement blocks.
- Lowercase `snake_case` for types/functions; place `const` before the type (`const int value`).
- Raw pointers are non-owning unless documented.
- Prefer `unsigned` for natural/count values, `using` over `typedef`, direct/brace initialisation (copy allowed for simple scalars), and in-class brace initialisers for defaults.
- Omit parameter names in declarations unless informative. Public data members are fine for simple aggregate-like types.

## C++ headers

- Use `.h` / `.cc` files; include the matching interface header first in `.cc` files where one exists.
- Use `ULTRA_*_H` include guards; wrap declarations in `namespace ultra` (or a nested namespace).
- Order class sections `public`, `protected`, `private`. Keep templates in headers or included `.tcc` files.
- Include order (matching nearby code when it differs): interface header, project headers, non-standard external, third-party (e.g. Boost), C++ stdlib, C stdlib.

## Contracts and invariants

- Use `Expects(...)` for preconditions and `Ensures(...)` for postconditions.
- Expose `[[nodiscard]] bool is_valid() const` on classes with invariants; constructors and non-const methods preserve them.
- Do not re-check another object's invariant when its public methods already preserve it.

## Comments and documentation

- Keep the MPL banner on source/header files.
- Use Doxygen `///` for API docs: concise, descriptive third-person summary; lowercase `\param` descriptions without trailing periods; `\related` for attached free functions/operators; no `\author`, `\date`, or `\version`.
- Use normal comments sparingly for non-obvious logic.

## Tests

- Use doctest (`TEST_SUITE`, `TEST_CASE`, `SUBCASE`, `CHECK`) under `src/test`.
- Add focused, deterministic tests (explicitly seed randomness) for new behaviour and bug fixes.
- `speed_` tests are not registered with CTest.

## Build and validation

- Configure with `cmake -B build/ src/` or a preset (e.g. `cmake --preset gcc_debug -S src`), build with `cmake --build build/`, and run CTest from `build/`.
- Consider GCC/Clang and sanitiser presets for significant changes.
- Static analysis uses `scan-build`; run `clang-tidy -p build <file>`, never without `build/compile_commands.json`.

## Contribution hygiene

- Keep diffs small and logically coherent; do not mix formatting churn with behaviour changes.
- Do not add AI/tool attribution or `Co-authored-by` trailers to code or commits.
- Follow `misc/gitmessage` for commit messages.

## Workspace hygiene

- Put disposable files under `.agent-tmp/` and temporary experimental builds under `.agent-tmp/build/` (standard/preset builds use `build/`). Do not create other non-project entries in the repo root or modify `.gitignore` for them.
- Remove temporary files you create when done; never remove pre-existing files or directories.
- Before finishing, inspect `git status` and report any leftover temporary files outside `.agent-tmp/`.
