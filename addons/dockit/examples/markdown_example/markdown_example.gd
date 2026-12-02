extends Control


const DEFAULT_MARKDOWN: String = """# Markdown Preview Lab

Edit the source and watch the preview update. Scroll either pane to follow the matching source block.

[![MarkdownLabel icon](uid://babn27hd7j422)](https://markdown.com.cn)

## Markdown basics

### Emphasis
*Italic*, **bold**, ***bold italic***, ~~strikethrough~~, and ==highlight==.

### Lists
- First item
- Second item
  - Nested item
- [x] A completed task
- [ ] A task to do

1. First step
2. Second step
   1. Nested step

### Quote
> A useful preview makes long documents easier to edit.
>
> - Lists work inside block quotes
> - So does **emphasis**

### Table
| Feature | Syntax | Preview |
| :-- | :--: | --: |
| Math | LaTeX | Yes |
| Diagrams | Mermaid | Yes |
| Editing | Markdown | Live |

### HTML inside table cells
| Content | CSS layout |
| :-- | :-- |
| **Markdown** and <span style="color: #60a5fa; font-size: 22px">styled HTML</span> | <div style="padding: 12px; border: 2px solid #60a5fa; border-radius: 8px">A real HTML box inside a Markdown cell</div> |

## LaTeX

Inline math: $E = mc^2$ and $a^2 + b^2 = c^2$.

$$
\\int_{0}^{\\infty} e^{-x^2}\\,dx = \\frac{\\sqrt{\\pi}}{2}
$$

A second display formula:

$$
\\frac{d}{dx}\\left(\\sin x\\right)=\\cos x
$$

## Mermaid

~~~mermaid
flowchart LR
	A["Edit Markdown"] --> B{"Choose a block"}
	B --> C["LaTeX formula"]
	B --> D["Mermaid diagram"]
	C --> E["Live preview"]
    D --> E
~~~

## Code

~~~gdscript
func greet(name: String) -> void:
	print("Hello, ", name)
~~~

## HTML in Markdown

<details open>
  <summary>HTML block inside the preview</summary>
  <div style="padding: 10px; border: 1px solid #696969; border-radius: 6px; background-color: #292929;">
    <strong>Embedded HTML</strong><br />
	<span style="color: #8be9a8;">This content is rendered by the HTML layout.</span>
  </div>
</details>

The paragraph after this block is Markdown again.

## Line breaks and shared HTML containers

These two source lines
form one paragraph by default.

This line ends with a backslash.\\
This line starts after a hard break.

<div style="padding: 8px; border: 1px solid #696969;">
This text starts inside the container.

**This Markdown paragraph is still inside the same container.**
</div>

The paragraph after the closing tag is outside the container.

## Links and footnotes

[Godot Dockit](https://godotengine.org/) renders this document locally.

A footnote reference.[^preview]

[^preview]: The source and preview panes track the corresponding document position.

---

Keep editing to try different Markdown, LaTeX, and Mermaid syntax.
"""


@onready var _code_edit: CodeEdit = %CodeEdit
@onready var _markdown_label: MarkdownLabel = %MarkdownLabel
@onready var _preview_timer: Timer = %PreviewTimer
@onready var _undo_button: Button = %UndoButton
@onready var _redo_button: Button = %RedoButton
@onready var _edit_status_label: Label = %EditStatusLabel


var _code_scroll_bar: VScrollBar
var _preview_scroll_bar: VScrollBar
var _preview_theme: Theme
var _updating_preview: bool
var _syncing_scroll: bool
var _last_edit_source: String


func _ready() -> void:
	_code_scroll_bar = _code_edit.get_v_scroll_bar()
	_preview_scroll_bar = _markdown_label.get_v_scroll_bar()
	if _code_scroll_bar != null:
		_code_scroll_bar.value_changed.connect(_on_code_scroll_changed)
	if _preview_scroll_bar != null:
		_preview_scroll_bar.value_changed.connect(_on_preview_scroll_changed)

	_code_edit.caret_blink = true
	_code_edit.text = DEFAULT_MARKDOWN
	_update_preview()
	_update_edit_status()


func _on_code_edit_text_changed() -> void:
	if not _updating_preview:
		_preview_timer.start()


func _on_preview_timer_timeout() -> void:
	_update_preview()


func _update_preview() -> void:
	_updating_preview = true
	_markdown_label.text = _code_edit.text
	_updating_preview = false
	call_deferred("_sync_preview_from_code")


func _on_code_scroll_changed(_value: float) -> void:
	if not _updating_preview and not _syncing_scroll:
		_sync_preview_from_code()


func _on_preview_scroll_changed(_value: float) -> void:
	if not _updating_preview and not _syncing_scroll:
		_sync_code_from_preview()


func _sync_preview_from_code() -> void:
	if _code_scroll_bar == null or _preview_scroll_bar == null:
		return

	var line_count: int = maxi(_code_edit.get_line_count(), 1)
	var source_line: float = clampf(_code_scroll_bar.value, 0.0, float(line_count - 1))
	var target_offset: float
	if _markdown_label.has_method("get_scroll_offset_for_source_line"):
		target_offset = float(_markdown_label.call("get_scroll_offset_for_source_line", source_line, line_count))
	else:
		target_offset = _scroll_fraction(_code_scroll_bar) * _scrollable_range(_preview_scroll_bar)

	_syncing_scroll = true
	_preview_scroll_bar.value = target_offset
	_syncing_scroll = false


func _sync_code_from_preview() -> void:
	if _code_scroll_bar == null or _preview_scroll_bar == null:
		return

	var line_count: int = maxi(_code_edit.get_line_count(), 1)
	var target_line: float
	if _markdown_label.has_method("get_source_line_at_scroll_offset"):
		target_line = float(_markdown_label.call("get_source_line_at_scroll_offset", _preview_scroll_bar.value, line_count))
	else:
		target_line = _scroll_fraction(_preview_scroll_bar) * float(line_count - 1)

	_syncing_scroll = true
	_code_scroll_bar.value = clampf(target_line, 0.0, float(line_count - 1))
	_syncing_scroll = false


func _scroll_fraction(scroll_bar: VScrollBar) -> float:
	var scroll_range: float = _scrollable_range(scroll_bar)
	if scroll_range <= 0.0:
		return 0.0
	return clampf(scroll_bar.value / scroll_range, 0.0, 1.0)


func _scrollable_range(scroll_bar: VScrollBar) -> float:
	return maxf(0.0, scroll_bar.max_value - scroll_bar.page)


func _on_markdown_label_link_pressed(uri: String) -> void:
	print("Link pressed: " + uri)


func _on_edit_check_button_toggled(enabled: bool) -> void:
	_preview_timer.stop()
	if _markdown_label.text != _code_edit.text:
		_update_preview()
	_markdown_label.editable = enabled
	_update_edit_status()


func _on_preview_text_edited() -> void:
	# 同步源码编辑器时不将相同文本回写预览，以保留选区和撤销历史
	_preview_timer.stop()
	_updating_preview = true
	var caret_line: int = _code_edit.get_caret_line()
	var caret_column: int = _code_edit.get_caret_column()
	_code_edit.text = _markdown_label.text
	_code_edit.set_caret_line(mini(caret_line, _code_edit.get_line_count() - 1))
	_code_edit.set_caret_column(caret_column)
	_updating_preview = false


func _on_reset_button_pressed() -> void:
	_code_edit.text = DEFAULT_MARKDOWN
	_update_preview()
	_update_edit_status()


func _on_undo_button_pressed() -> void:
	_markdown_label.undo()


func _on_redo_button_pressed() -> void:
	_markdown_label.redo()


func _on_markdown_edit_state_changed(_offset: int) -> void:
	_update_edit_status()


func _on_markdown_selection_changed(_anchor: int, _caret: int) -> void:
	_update_edit_status()


func _on_markdown_context_changed(_context: Dictionary) -> void:
	_update_edit_status()


func _on_undo_redo_state_changed(can_undo: bool, can_redo: bool) -> void:
	_undo_button.disabled = not _markdown_label.editable or not can_undo
	_redo_button.disabled = not _markdown_label.editable or not can_redo


func _on_edit_committed(change: MarkdownEditChange) -> void:
	_last_edit_source = str(change.get_data().get("source", ""))
	_update_edit_status()


func _update_edit_status() -> void:
	if not _markdown_label.editable:
		_edit_status_label.text = "Read mode"
		_undo_button.disabled = true
		_redo_button.disabled = true
		return
	var selection: Vector2i = _markdown_label.get_source_selection()
	var offset: int = mini(selection.y, _markdown_label.text.length())
	var prefix: String = _markdown_label.text.substr(0, offset)
	var line: int = prefix.count("\n") + 1
	var column: int = prefix.length() - prefix.rfind("\n") - 1
	var context: Dictionary = _markdown_label.get_edit_context()
	var kind: String = str(context.get("kind", "source"))
	var source_suffix: String = " · " + _last_edit_source if not _last_edit_source.is_empty() else ""
	_edit_status_label.text = "Ln %d, Col %d · %s%s" % [line, column + 1, kind, source_suffix]
	_undo_button.disabled = not _markdown_label.has_undo()
	_redo_button.disabled = not _markdown_label.has_redo()
