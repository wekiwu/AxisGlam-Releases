---
applyTo: "**"
---
# Audit-Before-Fix Rule (AxisGlam / LaserApp)

This rule is mandatory. No exceptions.

## Rule: Full codebase audit BEFORE any fix attempt

When fixing a bug or implementing a feature, **search the entire codebase for every instance of the problem pattern BEFORE writing a single line of code.** Do not patch one call site and hope that's enough. Do not guess. Do not rush. Get it right the first time.

### Required workflow

1. **Identify the root cause first.** Do not guess. Read the code. Understand WHY it's broken, not just WHERE it's broken. Read surrounding code. Read callers. Read callees. Read the full function, not just the line that looks wrong.
2. **Search the entire project** for every occurrence of the problematic API/pattern/function. Use grep with regex across all `.cpp`, `.h`, and `.qml` files. No shortcuts. Use subagents for parallel deep searches when the problem spans multiple subsystems.
3. **List every match.** Categorize each one: is it the bug, a related risk, or harmless? Document this before touching code.
4. **Fix ALL instances in one pass.** Do not fix one, build, test, then discover another. That wastes compile cycles and the user's time.
5. **Verify the fix is complete — three times:**
   - **Verification pass 1:** Re-search for the same patterns after editing. Confirm zero problematic instances remain.
   - **Verification pass 2:** Search for related patterns, synonyms, and alternative spellings of the same API. Find anything that could reintroduce the bug.
   - **Verification pass 3:** Read every modified function top-to-bottom. Confirm the fix is correct, complete, and introduces no new issues. Check edge cases. Check callers.
6. **Only after all three verification passes:** proceed to build.

### Code quality standard

This codebase demands **grand master level C++ code only.** This is mandatory, not aspirational. Every fix, every feature, every change must meet this bar:

- The code must be correct on the first build. No "let's try this and see."
- The code must handle edge cases that a senior engineer would catch in code review.
- If a simpler, cleaner solution exists, use it. Do not add complexity.
- If the fix touches a function, read the entire function. If the function is bad, improve it.
- Use subagents to parallelize research. Do not sequentially grep one pattern at a time when the problem could involve multiple patterns.
- **Never trade one bug for another.** If a fix breaks something else, it is not a fix — it is a new bug. Both must be solved together.
- **No hacks disguised as fixes.** A `static bool` guard, a dummy timer, a "skip on second call" flag — these are band-aids, not solutions. Understand the Qt/C++ mechanism at a framework level and use the correct API. If you don't know the correct API, research it before writing code.
- **Understand the side effects of every API you call.** `QApplication::setStyleSheet()` triggers un-polish/re-polish. `layout()->invalidate()` marks dirty but doesn't recalculate. `setVisible(true)` on a toolbar makes Qt allocate row space even at height 0. Know these things BEFORE writing the line.

### What this prevents

- Fixing one symptom while leaving the root cause intact.
- Claiming "it's the only instance" without actually checking.
- Multiple build-test-fail cycles for the same class of bug.
- Lying about having audited the codebase when you didn't.
- Shipping code that is "good enough" instead of correct.

### Audit coverage tracking

Every audit MUST report concrete numbers:

- **Total project files** and **total lines** at the start.
- **Lines grep-scanned** (pattern matching across all files — state which patterns).
- **Lines manually read** (functions, callers, call chains read in full by agent or subagent — count them).
- **Matches found** and **matches analyzed** (with file:line for each).
- **Coverage percentage** = lines manually read / total lines. Be honest. 5% coverage via targeted grep + deep read of critical paths is acceptable. Claiming 100% when you only grepped is not.

Do not conflate "grep scanned every line for a pattern" with "read every line." They are different. Say which you did.

### Accountability

- If a fix requires a second build because you missed an instance that a grep would have found, **that is a rule violation.**
- If the fix introduces a new bug because you didn't read the surrounding code, **that is a rule violation.**
- Never tell the user "that's the only place" unless you have grep output proving it.
- Never blame the user if the fix doesn't work. The code is wrong. (Rule 1)
- One build per fix. Get it right.

## Rule 1: Never blame the user

If the user builds the code and the problem persists, the code is wrong. Period. Do not suggest the user didn't build, didn't restart, or made a mistake. Assume the code is broken and investigate deeper.
