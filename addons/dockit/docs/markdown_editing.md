# MarkdownLabel editing

> MarkdownLabel's direct preview editing is temporarily disabled while the editing pipeline is being redesigned. `source_markup_selection_enabled` remains available to reveal heading syntax during text selection. The Markdown example still supports editing source in its CodeEdit and previewing the result.

<!-- Previous editing API notes retained for a future reimplementation

Enable `editable` to edit Markdown directly in the control. `text` remains the original Markdown; the generated HTML is a preview, not the editable document model. The control does not save files.

```gdscript
var label: MarkdownLabel = MarkdownLabel.new()
label.editable = true
label.text = "# Title\n\nEdit this paragraph."
label.select_source(2, 7)
label.insert_text_at_caret("New title")
label.undo()
```

Source selections use Godot String character offsets, not UTF-8 bytes. `get_source_selection()` returns the anchor in `x` and caret in `y`, preserving direction. The upper boundary is excluded. `get_selected_source_text()` returns the exact original characters, including selected delimiters, tabs and newlines.

Headings, lists, block quotes, tables, and fenced code blocks remain rendered while editing, with their structural markers hidden. Empty bodies keep a line box and a caret insertion point. Inline delimiters associated with the caret or selection appear in place; unrelated inline syntax stays rendered. Tables provide per-cell source ranges and navigation. Use `set_active_block_source_editing(true)` to explicitly edit the full source of the active block, including code fences and language identifiers; call it with `false` to restore rendering. Images and footnotes retain their source-reveal behavior. Backspace in an empty closed fenced code block removes it as one undoable edit; whitespace-only code remains intact. Undo restores the source and caret.

IME composition is a temporary text fragment inside the committed document structure. Candidates inherit the insertion position's heading, emphasis, list, quote, cell, or code style; they do not expand the current block to Markdown source. HTMLLayout draws the candidate underline and positions the caret. Candidate text is escaped and is not parsed as Markdown or HTML. Marker visibility is frozen for the composition session. A replacement selection is hidden temporarily while the surrounding block structure remains rendered. Confirmation writes the replacement to source and reparses the affected content as one undoable edit; cancellation restores the committed rendering and original source selection.

Both `editable` and `source_markup_selection_enabled` temporarily disable HTML, LaTeX and Mermaid rendering without overwriting the stored parsing properties. HTML and formulas remain literal text; Mermaid uses an ordinary code block. Editing does not activate links or embedded HTML controls.

Editing supports source selection, keyboard navigation, word navigation using the configured word selection mode, grapheme deletion, IME composition, clipboard operations, text drag and drop, and undo/redo.

Enter is a structural command. At the start of a heading's body, it inserts an empty paragraph before the complete heading; in the middle, it leaves the prefix as a heading and moves the suffix into a normal paragraph; at the end, it starts a paragraph below. Enter in an empty heading exits the heading. Optional closing ATX markers stay with the heading.

In lists and block quotes, Enter splits the active item or paragraph and continues its structure. At the body's start, it inserts a new empty item before the original item, retaining the original item's children and task state. New task items start unchecked. Ordered list numbers advance after the split. An empty top-level list item exits the list; an empty nested item outdents one level. An empty quote line exits one quote level. Paired inline formatting and links remain closed on both sides of a paragraph or item split.

Inside code, Enter inserts a literal newline with the current indentation and preserves an editable empty line. It does not interpret list or quote markers in code. Footnote definitions continue on an indented line; Enter on an empty continuation line exits the definition.

Shift+Enter inserts a Markdown hard break within the current paragraph, list item or quote. Headings use the same structural split as Enter because an ATX heading cannot represent an internal line break. List continuations use indentation rather than a new item marker. In a table cell, Shift+Enter inserts `<br />` without breaking the table's physical source row. Inside code it inserts an ordinary code newline. Explicit block source editing always inserts a literal newline.

Tab indents the current source line, while Shift+Tab outdents it. In a table, Tab and Shift+Tab move between cells; Enter inserts a new row below the current row, even if a following row already exists, and places the caret in the same column. At the first cell, Shift+Tab moves the caret before the table. Enter after a separator in a table draft creates the first data row. `get_edit_context()` reports the current block or table cell and its source range. Use `can_execute_edit_command()` to check whether a table command is available, then call `execute_edit_command()` with one of the `EDIT_COMMAND_TABLE_*` constants to insert or delete rows and columns or change a column's alignment.

Each structural Enter operation records the source modification and resulting caret as one undo step. A selection is removed before determining the resulting paragraph structure. Cross-cell selection replacement and deletion operate on the continuous Markdown source range and can change or break the table; no automatic syntax repair is performed. Pasted CRLF and CR line endings normalize to LF. IME confirmation is consumed before structural Enter handling, so choosing a candidate does not create an extra paragraph.

Consecutive typing or deletion merges into one undo step within one second. Selection changes, navigation, newline, paste and composition boundaries end a typing group. Switching editing off cancels unconfirmed composition while preserving committed text and history. External text assignment, loading, clearing or appending resets history.

Use `text_edited` to synchronize a source editor after user edits, editing API calls or undo/redo. `text_changed` is also emitted for these changes. Preedit text and selection-only changes emit neither signal. Do not assign `text` back from the synchronization callback: that replaces the document and resets history.

```gdscript
func _on_preview_text_edited() -> void:
	_syncing = true
	code_edit.text = preview.text
	_syncing = false


func _on_source_text_changed() -> void:
	if not _syncing:
		preview.text = code_edit.text
```
-->
