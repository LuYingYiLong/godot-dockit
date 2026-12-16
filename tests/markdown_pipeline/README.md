# Markdown pipeline regression

Build the debug extension first. Make `addons/dockit` available under this test project (a local directory junction to the repository's `addons/dockit` is sufficient), and create `.godot/extension_list.cfg` containing `res://addons/dockit/dockit.gdextension`.

Run Godot 4.7.2 with:

```powershell
godot --headless --path tests/markdown_pipeline --script run.gd
```

The suite checks StyleBox conversions, nine-patch resources, Markdown/HTML tables, shared stylesheets, code indentation, and streaming. A nonzero exit code indicates a failed check.

Run `--script html_layout.gd` in the same project to check HTML geometry, text,
selection and hit-test equivalence against fresh layouts, scrollbar disappearance,
intrinsic measurement reuse, and paint-only hover statistics. This suite sets an
explicit root viewport size so synthetic input is routed in headless mode.
It also covers range values, modal dialogs, slot fallback text, CSS animation,
asynchronous images served over loopback, and screen/print layout isolation.

In debug builds, set `DOCKIT_HTML_LAYOUT_REFERENCE=1` before launching the HTML
suite to use the complete calculation reference path. Its `HTML layout signature`
must match the normal run. Optimization-specific counter assertions are disabled
for the reference run; behavior assertions remain enabled.

Run `--script mixed_dom.gd` to check cross-block HTML containers, soft and hard
breaks, Unicode/entity source positions, DOM identity, local updates, and streamed
output against fresh full construction. `DOCKIT_MARKDOWN_FULL_BUILD=1` selects the
full-construction reference path. The suite toggles this variable for reference
snapshots, so its normal entry point should run with the variable unset.

<!-- MarkdownLabel WYSIWYG editing is temporarily disabled; these tests are retained for later reactivation
Run `--script edit_reparse.gd` to delete the bold markers in the full Markdown
example, then compare source reveal, rendered text and selection geometry at
every source line against a freshly parsed document, including nested lists.

Run `--script structural_edit.gd` to check precise table-cell source mapping,
rendered cell editing, table row/column commands and undo, source-mode toggling,
and Tab/Enter cell navigation.

Run `--script code_block_edit.gd` to check direct editing of top-level fenced
code, character-to-source hit testing, multi-line indentation, undo/redo, Enter
inside code, empty block line metrics, and protection of the hidden fence boundaries.
-->

<!-- MarkdownLabel WYSIWYG editing is temporarily disabled; this test is retained for later reactivation
Run `--script blockquote_edit.gd` to check nested quote prefix reveal, caret-row
behavior during multi-line selections, and source mapping through three quote levels.
-->

Run `--script blockquote_paint.gd` to check nested StyleBox colors in the rendered
pixels.

With HTMLLayout statistics enabled, `markdown_parse_count` counts parsed candidate
groups, and `markdown_retained_node_count` / `markdown_rebuilt_node_count` count
reused or changed reconciliation nodes. Self-contained raw HTML can share the
ordinary local block update path. Cross-block raw HTML containers still require a
complete candidate parse to preserve HTML tree construction semantics; ordinary
Markdown updates parse only changed independent blocks.

<!-- MarkdownLabel WYSIWYG editing is temporarily disabled; this test is retained for later reactivation
Run `--script paragraph_edit.gd` to check structural Enter at heading and list boundaries, paired inline formatting, quote depth, code indentation, selection replacement, insertion-point geometry, and source/caret restoration through undo and redo.
-->

Run `--script source_markup_selection.gd` to check that selected headings reveal
their Markdown markers without changing the selected source interval.
