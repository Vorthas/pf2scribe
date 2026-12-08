---
name: architecture-review-and-class-diagrams
description: Generating architecture review and UML class diagrams as HTML output.  Use when user asks for an updated class diagram or uses the improve-codebase-architecture skill.  This skill specifies where to save the HTML output.
---

# tools/improvements
The `tools/improvements` directory is where all HTML output from running the improve-codebase-architecture should go to.

# Existing HTML Output Files
Any existing HTML files with the same prefix (either "architecture-review" or "class-diagram") as what would be newly saved should be moved to `tools/improvements/archived` before saving the new HTML files.

# File Name Convention
All HTML files should be named in the following format:

`architecture-review-YYYY-MM-DD-(latest change in three words or less).html`

`class-diagram-YYYY-MM-DD-(latest change in three words or less).html`

For example:

`architecture-review-2026-12-06-after-mythic.html`
`class-diagram-2026-12-06-after-mythic.html`
