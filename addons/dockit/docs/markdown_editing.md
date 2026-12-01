# MarkdownLabel editing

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

Paragraphs and ATX headings stay rendered while editing. Empty paragraph insertion points receive a real caret position and inherit the paragraph line height without adding a source character. The delimiters for the inline construct under the caret or selection appear in place, while unrelated emphasis, links, and other inline syntax remain rendered. Heading markers appear only when the caret is at the first grapheme or a marker, or the selection includes either. A caret in the middle of a heading or a selection confined to its later text does not reveal heading markers. Inline and heading markers stay stable during pointer selection and are reevaluated on release. Lists reveal source one item at a time: only the item containing the caret or intersected by the selection shows its Markdown marker and text; other items stay rendered. A parent item can show its source while nested list items remain rendered, and nested items can be edited independently. Revealing an item preserves its inherited line height and paragraph spacing. Tables remain laid out as tables and each cell has an exact source range. Block quotes remain rendered. Top-level fenced code blocks stay rendered as code while the caret and selection map directly to their body source characters, including escaped HTML characters and per-line indentation. Enter, IME composition, selection, undo/redo, and Tab/Shift+Tab operate on the code body; ordinary keyboard navigation and deletion stop at the hidden fence boundaries. Fence and language edits are available through `set_active_block_source_editing(true)`, which temporarily shows the full source of the block at the caret; call it with `false` to restore its preview. Nested list/quote code blocks and indented code blocks still expand to source. Images and footnote definitions also expand to source as whole blocks. When the code body has no rendered characters, Backspace removes a closed fenced code block as one undoable edit; whitespace-only code remains intact. Undo restores the original source and caret.

Both `editable` and `source_markup_selection_enabled` temporarily disable HTML, LaTeX and Mermaid rendering without overwriting the stored parsing properties. HTML and formulas remain literal text; Mermaid uses an ordinary code block. Editing does not activate links or embedded HTML controls.

Editing supports source selection, keyboard navigation, word navigation using the configured word selection mode, grapheme deletion, IME composition, clipboard operations, text drag and drop, and undo/redo. Enter in a paragraph creates a new paragraph; Enter at the end of an ATX heading starts a paragraph below it, while Enter inside a heading moves the suffix into body text. Shift+Enter inserts a Markdown hard break in body text. Enter continues unordered and ordered lists, task lists, block quotes, fenced code indentation, and footnote definitions. Ordered list numbers advance and new task items start unchecked. Enter on an empty list item removes its marker and exits the list. Tab indents the current source line, while Shift+Tab outdents it. In a table, Tab and Shift+Tab move between cells; Enter moves to the same column in the next row and creates a row when needed. At the first cell, Shift+Tab moves the caret before the table. `get_edit_context()` reports the current block or table cell and its source range. Use `can_execute_edit_command()` to check whether a table command is available, then call `execute_edit_command()` with one of the `EDIT_COMMAND_TABLE_*` constants to insert or delete rows and columns or change a column's alignment. These commands each create one undo step. Cross-cell selection replacement and deletion operate on the continuous Markdown source range and can change or break the table; no automatic syntax repair is performed. Pasted CRLF and CR line endings normalize to LF. Deletion and replacement affect only selected source characters.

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
