# Rules
1. Edit only the repo-relative paths in your card and the exceptions in TASK_CARDS.md under Card conventions.
2. Contracts, fakes, tooling, manifests, workspace membership, lockfiles, lint policy, fixtures and acceptance tests are protected.
   Foundation, Strong preparation and integration owners have only their listed exceptions.
   Any blocked card may create or update BLOCKED.md at the root.
3. Read BLOOD_CHEATSHEET.md and run blood guide language.
4. Use blood map --sig 'std.text.eq_fold' or a fully qualified glob for public APIs.
   Inspect source for private definitions, tests and missing results.
5. Use the card's starter and compile after small changes.
6. Run python3 tools/gate <path> (py -3 tools/gate <path> on Windows) and the card's extra checks.
   Paste the last five lines.
7. Never delete, skip or weaken acceptance tests.
8. After three identical errors or an ownership conflict write BLOCKED.md and stop.
9. Match Phase, Event and Action exhaustively.

10. Never paste, type or grab keys on the real desktop from a test.
11. No AGPL or GPL code, copied or translated.

# Commands
blood check            types and ownership
blood test core/text   one package
python3 tools/gate core/text   local checks for the assigned card
