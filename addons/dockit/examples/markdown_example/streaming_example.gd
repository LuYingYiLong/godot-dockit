extends Control


const DEFAULT_MARKDOWN: String = """# Streaming mixed-layout preview

This scene appends editable Markdown in chunks. Small chunks split HTML tags and cross the Markdown-to-HTML boundary below.

## Markdown before the HTML block

A stream can cross **formatting markers**, `inline code`, links, and a footnote.[^stream] The disclosure below is one HTML block in the same layout.

<details id="stream-details" style="padding: 8px; border: 1px solid #60a5fa; border-radius: 6px;">
<summary>Toggle this disclosure after it appears</summary>
<p>The DOM handle becomes available when the element is parsed. Its <strong>toggle</strong> event reports state, and this <a href="https://godotengine.org/">link</a> reports through <code>link_pressed</code>.</p>
<label><input id="stream-check" type="checkbox"> Mark this streamed control</label>
</details>

## Markdown after the HTML block

This heading and paragraph should return to Markdown after the closing `</details>` tag. Pause at a boundary to flush pending layout, then resume and compare deferred layout with immediate updates.

## Mixed table cells

| Cell content | Rendered as |
| :-- | :-- |
| **Markdown** plus <span style="color: #fbbf24;">styled HTML</span> | Inline mixed content |
| <div style="padding: 8px; border: 1px solid #34d399; background-color: #10251f;"><b>Block HTML</b><br/>inside a table cell</div> | A separate HTML layout object |

## Display math

Inline: $e^{i\\pi} + 1 = 0$

$$
\\int_0^1 x^2\\,dx = \\frac{1}{3}
$$

## Mermaid diagram

~~~mermaid
flowchart LR
	A["Receive chunk"] --> B{"Complete block?"}
	B --> C["Update Markdown layout"]
	B --> D["Keep parsing tail"]
	C --> E["Mixed preview"]
    D --> E
~~~

## Code block

~~~gdscript
func stream_message(label: MarkdownLabel, message: String) -> void:
    label.append_text(message)
~~~

[^stream]: The footnote is parsed while later chunks are still arriving.
"""


@onready var _code_edit: CodeEdit = %CodeEdit
@onready var _markdown_label: MarkdownLabel = %MarkdownLabel
@onready var _start_button: Button = %StartButton
@onready var _pause_button: Button = %PauseButton
@onready var _reset_button: Button = %ResetButton
@onready var _chunk_size: SpinBox = %ChunkSizeSpinBox
@onready var _interval: SpinBox = %IntervalSpinBox
@onready var _max_unstable_lines: SpinBox = %MaxUnstableLinesSpinBox
@onready var _flush_interval: SpinBox = %FlushIntervalSpinBox
@onready var _deferred_layout: CheckBox = %DeferredLayoutCheckBox
@onready var _scroll_follow: CheckBox = %ScrollFollowCheckBox
@onready var _html_interaction: CheckBox = %HTMLInteractionCheckBox
@onready var _progress_bar: ProgressBar = %ProgressBar
@onready var _stream_timer: Timer = %StreamTimer


var _source_text: String
var _next_character: int
var _chunk_count: int
var _started_at_msec: int
var _characters_per_second: float
var _is_streaming: bool
var _is_paused: bool
var _connected_details: HTMLDetailsElement
var _connected_checkbox: HTMLInputElement
var _details_state: String = "not in preview yet"
var _checkbox_state: String = "not in preview yet"
var _layout_state: String = "not rendered yet"
var _preview_html_length: int
var _has_preview_snapshot: bool
var _last_interaction_event: String = "Pause or finish to sync streamed HTML interaction state"


func _ready() -> void:
	_code_edit.text = DEFAULT_MARKDOWN
	_stream_timer.wait_time = _interval.value / 1000.0
	_chunk_size.get_line_edit().caret_blink = true
	_interval.get_line_edit().caret_blink = true
	_max_unstable_lines.get_line_edit().caret_blink = true
	_flush_interval.get_line_edit().caret_blink = true
	_apply_layout_options()


func _on_start_button_pressed() -> void:
	_stream_timer.stop()
	_source_text = _code_edit.text
	_next_character = 0
	_chunk_count = 0
	_started_at_msec = Time.get_ticks_msec()
	_characters_per_second = 0.0
	_is_streaming = true
	_is_paused = false
	_last_interaction_event = "Streaming started"
	_disconnect_preview_dom_state()
	_details_state = "not in preview yet"
	_checkbox_state = "not in preview yet"
	_layout_state = "deferred preview; DOM snapshot syncs on pause or completion"
	_preview_html_length = 0
	_has_preview_snapshot = false
	_markdown_label.clear()
	_apply_layout_options()
	_start_button.disabled = true
	_pause_button.disabled = false
	_pause_button.text = "Pause"
	_update_progress()
	if _source_text.is_empty():
		_finish_stream()
		return
	_stream_timer.start()


func _on_pause_button_pressed() -> void:
	if not _is_streaming:
		return
	_is_paused = not _is_paused
	if _is_paused:
		_stream_timer.stop()
		_markdown_label.flush_pending_layout()
		_sync_preview_dom_state()
		_layout_state = "paused layout snapshot"
		_last_interaction_event = "Paused; pending layout flushed"
		_pause_button.text = "Resume"
	else:
		_disconnect_preview_dom_state()
		_details_state = "awaiting next pause or completion"
		_checkbox_state = "awaiting next pause or completion"
		_layout_state = "streaming; next interaction sync is on pause or completion"
		_last_interaction_event = "Streaming resumed"
		_stream_timer.start()
		_pause_button.text = "Pause"


func _on_reset_button_pressed() -> void:
	_stream_timer.stop()
	_markdown_label.clear()
	_source_text = _code_edit.text
	_next_character = 0
	_chunk_count = 0
	_is_streaming = false
	_is_paused = false
	_characters_per_second = 0.0
	_disconnect_preview_dom_state()
	_details_state = "not in preview yet"
	_checkbox_state = "not in preview yet"
	_layout_state = "preview cleared"
	_preview_html_length = 0
	_has_preview_snapshot = false
	_last_interaction_event = "Preview cleared"
	_start_button.disabled = false
	_pause_button.disabled = true
	_pause_button.text = "Pause"
	_progress_bar.value = 0.0


func _on_stream_timer_timeout() -> void:
	if not _is_streaming or _is_paused:
		return
	
	var chunk_length: int = mini(int(_chunk_size.value), _source_text.length() - _next_character)
	var chunk: String = _source_text.substr(_next_character, chunk_length)
	_markdown_label.append_text(chunk)
	_next_character += chunk.length()
	_chunk_count += 1
	_update_progress()
	if _next_character >= _source_text.length():
		_finish_stream()


func _on_interval_changed(value: float) -> void:
	_stream_timer.wait_time = maxf(value / 1000.0, 0.001)


func _on_layout_option_changed(_value: float) -> void:
	_apply_layout_options()


func _on_deferred_layout_toggled(enabled: bool) -> void:
	_markdown_label.deferred_layout_enabled = enabled


func _on_scroll_follow_toggled(enabled: bool) -> void:
	_markdown_label.scroll_following = enabled


func _on_html_interaction_toggled(enabled: bool) -> void:
	_markdown_label.html_interaction_enabled = enabled
	_last_interaction_event = "HTML interaction enabled" if enabled else "HTML interaction disabled"


func _on_preview_link_pressed(uri: String) -> void:
	_last_interaction_event = "Link signal: " + uri


func _on_stream_details_toggled(is_open: bool) -> void:
	_details_state = "open" if is_open else "closed"
	_last_interaction_event = "Details toggle event: " + ("open" if is_open else "closed")


func _on_stream_checkbox_changed(_event: HTMLEvent) -> void:
	_checkbox_state = "checked" if _connected_checkbox != null and _connected_checkbox.checked else "unchecked"
	_last_interaction_event = "Checkbox change event"


func _apply_layout_options() -> void:
	_markdown_label.deferred_layout_enabled = _deferred_layout.button_pressed
	_markdown_label.max_unstable_lines = int(_max_unstable_lines.value)
	_markdown_label.layout_flush_interval_msec = int(_flush_interval.value)
	_markdown_label.scroll_following = _scroll_follow.button_pressed


func _finish_stream() -> void:
	_stream_timer.stop()
	_markdown_label.finish_stream()
	_is_streaming = false
	_is_paused = false
	_sync_preview_dom_state()
	_layout_state = "final layout flushed"
	_start_button.disabled = false
	_pause_button.disabled = true
	_pause_button.text = "Pause"
	_update_progress()
	_last_interaction_event = "Stream complete; final layout flushed"


func _sync_preview_dom_state() -> void:
	# 读取布局访问器会触发待处理排版，因此只在暂停和完成时同步 DOM
	var preview_html: String = _markdown_label.get_rendered_html()
	_preview_html_length = preview_html.length()
	_has_preview_snapshot = true
	var layout: HTMLLayout = _markdown_label.get_html_layout()
	if layout == null:
		_details_state = "not in preview yet"
		_checkbox_state = "not in preview yet"
		return

	var details: HTMLDetailsElement = layout.get_element_by_id("stream-details") as HTMLDetailsElement
	if details == null:
		_details_state = "not in preview yet"
		_connected_details = null
	else:
		_details_state = "open" if details.open else "closed"
		if details != _connected_details:
			_connected_details = details
			_connected_details.toggled.connect(_on_stream_details_toggled)

	var checkbox: HTMLInputElement = layout.get_element_by_id("stream-check") as HTMLInputElement
	if checkbox == null:
		_checkbox_state = "not in preview yet"
		_connected_checkbox = null
	else:
		_checkbox_state = "checked" if checkbox.checked else "unchecked"
		if checkbox != _connected_checkbox:
			_connected_checkbox = checkbox
			_connected_checkbox.add_event_listener("change", _on_stream_checkbox_changed)


func _disconnect_preview_dom_state() -> void:
	if _connected_details != null and _connected_details.toggled.is_connected(_on_stream_details_toggled):
		_connected_details.toggled.disconnect(_on_stream_details_toggled)
	if _connected_checkbox != null:
		_connected_checkbox.remove_event_listener("change", _on_stream_checkbox_changed)
	_connected_details = null
	_connected_checkbox = null


func _update_progress() -> void:
	var total_characters: int = _source_text.length()
	_progress_bar.value = 100.0 if total_characters == 0 else 100.0 * float(_next_character) / float(total_characters)
	var elapsed_msec: int = maxi(Time.get_ticks_msec() - _started_at_msec, 1)
	_characters_per_second = 1000.0 * float(_next_character) / float(elapsed_msec)
