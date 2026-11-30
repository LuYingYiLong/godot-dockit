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

An active paragraph or complex block expands to literal source, participates in real layout and returns to preview when left. Lists, tables, images and footnotes use whole-block source editing in this version. ATX heading source selection in reading mode retains its existing first-grapheme trigger. Fine-grained inline markup expansion and structural table editing are not provided yet.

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
