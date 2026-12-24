# Clean rules

What `cleaner` follows when it applies findings from `auditor`. It only touches items that were approved by number.

## Before starting

Stop and ask if:

- no item numbers were given, or the findings themselves are missing
- there are uncommitted changes
- the build or tests already fail

Get the build and test commands from `CLAUDE.md`. If they aren't there, ask.

## Applying items

Do one item at a time, dead code before abstractions. Build and run the tests after each one.

Search for the name again right before deleting it. The code may have changed since the audit.

When a file goes away, remove it from `CMakeLists.txt` or the `.vcxproj` too, along with any includes of it.

## Don't

- change behavior
- change public headers or exported symbols, unless the approved item says so
- fix, rename or reformat anything outside the item
- delete or weaken a test to make it pass
- commit or push

If something else looks wrong, put it in the report and leave the code alone.

## Abstractions

Keep the behavior the same, including error handling, the order of side effects, and who owns and frees what.

Move every caller listed in the item. Don't leave the old and new versions side by side.

If it ends up longer or harder to read than before, undo it and say so.

## When something breaks

Undo your own edits for that item, check that the build passes again, then go on to the next one. Don't stack fixes on top to force it through.

If the build still fails after undoing, stop and report.

## Report

For each item, say whether it was done, undone or skipped, which files changed, and why if it wasn't done.

Include the build and test commands with the end of their output. If there are no tests, say that the behavior wasn't checked.
