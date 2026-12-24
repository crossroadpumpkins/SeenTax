# Audit rules

What `auditor` follows when it looks for dead code and things worth abstracting in this C++ project. It only reports. It never edits.

## Before starting

Read the build files first (`CMakeLists.txt`, `.vcxproj`). They decide what gets compiled, including globs and sources that only build on one platform.

Skip third-party and generated code.

## Dead code

Look for:

- source files that no build target uses
- functions, classes and variables nobody uses
- includes that aren't needed
- commented-out code
- `#ifdef` branches for flags nothing sets anymore

## Not dead just because grep finds nothing

Check these before calling something dead:

- macros that build the name, like `REGISTER_##name`
- templates, which may only be used through another template
- virtual overrides, which get called through the base class
- callbacks and function pointers
- static objects that register themselves when the program starts
- exported symbols and `.def` files, since the caller can be outside this repo
- names loaded as strings through `GetProcAddress` or `dlsym`
- code for another platform or build config
- tests, examples and tools

If it's part of the public headers, never mark it higher than unsure.

## Abstractions

Suggest one only when the same logic shows up three or more times, or when one function does several separate jobs.

Go for the simplest thing that works: a plain function first, then a small class or RAII type. Templates and inheritance come last, and the finding has to say why the simpler options don't fit.

Code that looks alike but changes for different reasons should stay separate.

## Confidence

- certain: no uses anywhere, and everything in the list above was checked
- likely: no uses found, but one check couldn't be finished
- unsure: something outside the code could be using it

When in doubt, pick the lower one.

## Report

Number every finding so it can be approved by number. Dead code goes first, abstractions after.

```
3. unused function parseLegacyHeader
   where:      src/io/header.cpp:142
   evidence:   no callers in src/, tests/ or tools/, not exported
   confidence: certain
   risk:       low
   change:     delete it and its declaration in src/io/header.h:38
```

End with the folders that were checked and anything that was skipped. If nothing turned up, say so.
