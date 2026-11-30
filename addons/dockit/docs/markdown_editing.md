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

Paragraphs and ATX headings stay rendered while editing. The delimiters for the inline construct under the caret or selection appear in place, while unrelated emphasis, links, and other inline syntax remain rendered. Heading markers appear only when the caret is at the first grapheme or a marker, or the selection includes either. A caret in the middle of a heading or a selection confined to its later text does not reveal heading markers. Inline and heading markers stay stable during pointer selection and are reevaluated on release. Lists reveal source one item at a time: only the item containing the caret or intersected by the selection shows its Markdown marker and text; other items stay rendered. A parent item can show its source while nested list items remain rendered, and nested items can be edited independently. Revealing an item preserves its inherited line height and paragraph spacing. Tables, images, code blocks, and footnotes still expand to source as whole blocks. Structural table editing is not provided.

Both `editable` and `source_markup_selection_enabled` temporarily disable HTML, LaTeX and Mermaid rendering without overwriting the stored parsing properties. HTML and formulas remain literal text; Mermaid uses an ordinary code block. Editing does not activate links or embedded HTML controls.

Editing supports source selection, keyboard navigation, word navigation using the configured word selection mode, grapheme deletion, IME composition, clipboard operations, text drag and drop, and undo/redo. Enter inserts an LF without automatic list continuation; Tab keeps focus navigation. Pasted CRLF and CR line endings normalize to LF. Deletion and replacement affect only selected source characters and do not repair Markdown syntax.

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
