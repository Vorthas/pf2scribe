---
name: architecture-review-and-class-diagrams
description: Where architecture reviews and class diagrams are saved (tools/improvements/: HTML for the user, a plain-text candidate list for agents), how they are named and archived. Use when running improve-codebase-architecture, updating a class diagram, or looking up a past review's candidates.
---

# tools/improvements
All output of improve-codebase-architecture and every class diagram goes in `tools/improvements/`. Before saving a new one, move the existing files with the same prefix ("architecture-review" or "class-diagram", the `.txt` companion included) to `tools/improvements/archived/`.

# File names

`architecture-review-YYYY-MM-DD-(latest change in three words or less).html`, with its candidate list beside it as the same name ending in `.txt`

`class-diagram-YYYY-MM-DD-(latest change in three words or less).html`

For example:

`architecture-review-2026-12-06-after-mythic.html`
`architecture-review-2026-12-06-after-mythic.txt`
`class-diagram-2026-12-06-after-mythic.html`

# The candidate list
Each architecture review gets a plain-text candidate list, written with the HTML: the same candidates, in the same order and words, without the diagrams. To look up a past review's candidates, read the list, not the HTML.

```
Architecture review: <project>, <date> (<what it follows>)
HTML: <file name of the review>

1 · <candidate title>
Strength: Strong | Worth exploring | Speculative
Shared with the sister project: no | yes (<which files>)
Files: <path:lines>; <path:lines>; ...
Problem: <as in the review>
Solution: <as in the review>
Notes: <caveats, decisions the review mentions; omit when none>
Status: open

2 · ...

Top recommendation: <as in the review>
```

Status is `open`, `done YYYY-MM-DD (<plan file>)` or `rejected YYYY-MM-DD (<reason>)`. When a candidate's plan records its result, or the user turns a candidate down, update its Status line.
