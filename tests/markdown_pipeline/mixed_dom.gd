extends SceneTree


var _failures: Array[String]
var _hover_events: int
var _focus_events: int
var _keydown_events: int
var _click_events: int
var _touch_down_events: int
var _touch_up_events: int
var _touch_cancel_events: int
var _touch_pointer_type: StringName
var _touch_capture_target: HTMLElement
var _touch_capture_start: Vector2
var _touch_capture_moves: Array[Vector2]
var _submitted_entries: Array[Dictionary]
var _formdata_entries: Array[Dictionary]
var _formdata_initial_value: Variant
var _form_submit_events: int
var _submit_dom_events: int
var _formdata_events: int
var _invalid_events: int
var _invalid_was_cancelable: bool


func _initialize() -> void:
	get_root().size = Vector2i(800, 800)
	_run.call_deferred()


func _check(p_passed: bool, p_message: String) -> void:
	if not p_passed:
		_failures.append(p_message)
		push_error(p_message)


func _prevent_click(p_event: HTMLEvent) -> void:
	p_event.prevent_default()


func _on_mouse_over(_event: HTMLMouseEvent) -> void:
	_hover_events += 1


func _on_focus(_event: HTMLEvent) -> void:
	_focus_events += 1


func _on_key_down(_event: HTMLKeyboardEvent) -> void:
	_keydown_events += 1


func _on_click(_event: HTMLMouseEvent) -> void:
	_click_events += 1


func _on_touch_down(event: HTMLPointerEvent) -> void:
	_touch_down_events += 1
	_touch_pointer_type = event.pointer_type


func _on_touch_up(event: HTMLPointerEvent) -> void:
	_touch_up_events += 1
	_touch_pointer_type = event.pointer_type


func _on_touch_cancel(_event: HTMLPointerEvent) -> void:
	_touch_cancel_events += 1


func _capture_touch(event: HTMLPointerEvent) -> void:
	_touch_capture_start = event.position
	_touch_capture_target.set_pointer_capture(event.pointer_id)


func _record_touch_move(event: HTMLPointerEvent) -> void:
	_touch_capture_moves.append(event.position)


func _on_form_submitted(_form: HTMLFormElement, p_entries: Array[Dictionary], _submitter: HTMLElement) -> void:
	_form_submit_events += 1
	_submitted_entries = p_entries


func _on_submit_event(_event: HTMLEvent) -> void:
	_submit_dom_events += 1


func _on_formdata_event(p_event: HTMLFormDataEvent) -> void:
	_formdata_events += 1
	_formdata_entries = p_event.form_data
	if not p_event.form_data.is_empty():
		var entries: Array[Dictionary] = p_event.form_data
		_formdata_initial_value = entries[0]["value"]
		var entry: Dictionary = entries[0]
		entry["value"] = "changed by formdata"
		entries[0] = entry
		p_event.form_data = entries


func _on_invalid_event(p_event: HTMLEvent) -> void:
	_invalid_events += 1
	_invalid_was_cancelable = p_event.cancelable


func _click_at(p_position: Vector2) -> void:
	var down: InputEventMouseButton = InputEventMouseButton.new()
	down.button_index = MOUSE_BUTTON_LEFT
	down.pressed = true
	down.position = p_position
	var up: InputEventMouseButton = InputEventMouseButton.new()
	up.button_index = MOUSE_BUTTON_LEFT
	up.position = p_position
	get_root().push_input(down, true)
	get_root().push_input(up, true)
	await _settle()


func _try_drag_selected_text(p_label: MarkdownLabel, p_enabled: bool) -> Dictionary:
	p_label.drag_and_drop_selection_enabled = p_enabled
	p_label.text = "Selected Markdown text for dragging"
	await _settle()
	p_label.select_all()
	var paragraph: HTMLElement = p_label.get_html_layout().get_body().query_selector("p")
	var canvas: Control = p_label.get_node("_MarkdownScroll/_MarkdownMargin/_MarkdownCanvas") as Control
	var start_position: Vector2 = canvas.get_global_transform_with_canvas() * paragraph.get_bounding_rect().get_center()
	var down: InputEventMouseButton = InputEventMouseButton.new()
	down.button_index = MOUSE_BUTTON_LEFT
	down.pressed = true
	down.position = start_position
	down.global_position = start_position
	get_root().push_input(down, true)
	var motion: InputEventMouseMotion = InputEventMouseMotion.new()
	motion.position = start_position + Vector2(48.0, 0.0)
	motion.global_position = motion.position
	motion.relative = Vector2(48.0, 0.0)
	motion.button_mask = MOUSE_BUTTON_MASK_LEFT
	get_root().push_input(motion, true)
	await process_frame
	var result: Dictionary = {
		"dragging": get_root().gui_is_dragging(),
		"data": get_root().gui_get_drag_data(),
	}
	var up: InputEventMouseButton = InputEventMouseButton.new()
	up.button_index = MOUSE_BUTTON_LEFT
	up.position = motion.position
	up.global_position = motion.position
	get_root().push_input(up, true)
	await _settle()
	return result


func _settle() -> void:
	await process_frame
	await process_frame


func _label(p_text: String) -> MarkdownLabel:
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(400.0, 600.0)
	label.parse_html = true
	label.parse_latex = true
	get_root().add_child(label)
	label.text = p_text
	return label


func _compare(p_label: MarkdownLabel, p_source: String, p_context: String) -> void:
	OS.set_environment("DOCKIT_MARKDOWN_FULL_BUILD", "1")
	var reference: MarkdownLabel = _label(p_source)
	reference.soft_break_mode = p_label.soft_break_mode
	await _settle()
	OS.set_environment("DOCKIT_MARKDOWN_FULL_BUILD", "0")
	_check(p_label.get_rendered_html() == reference.get_rendered_html(), p_context + ": DOM differs from full construction")
	p_label.select_all()
	reference.select_all()
	_check(p_label.get_selected_text() == reference.get_selected_text(), p_context + ": copied text differs")
	_check(absf(p_label.get_content_height() - reference.get_content_height()) < 1.0, p_context + ": content height differs")
	var line_count: int = p_source.split("\n", true).size()
	for line: int in range(line_count):
		var actual_y: float = p_label.get_scroll_offset_for_source_line(float(line), line_count)
		var expected_y: float = reference.get_scroll_offset_for_source_line(float(line), line_count)
		_check(absf(actual_y - expected_y) < 1.0, p_context + ": source mapping differs at line %d" % line)
	reference.queue_free()
	await process_frame


func _run() -> void:
	var issue_source: String = "<div id=\"scope\" style=\"color:red\"> Content Line 1\nContent Line 2\n\nContent Line 3\n</div>\n\nOutside **Markdown**"
	var label: MarkdownLabel = _label(issue_source)
	await _settle()
	var layout: HTMLLayout = label.get_html_layout()
	var body: HTMLElement = layout.get_body()
	var scope: HTMLElement = body.query_selector("#scope")
	_check(scope != null and scope.get_text_content().contains("Content Line 3"), "Issue #5: third line escaped its div")
	_check(scope != null and scope.query_selector("p") != null, "Issue #5: Markdown paragraph was not parsed inside div")
	_check(body.get_children().size() == 2, "Issue #5: outside paragraph was assigned to the div")
	_check(label.get_rendered_html().contains("Outside <strong>Markdown</strong>"), "Markdown after a closed HTML container was lost")
	await _compare(label, issue_source, "Issue #5")
	var inline_html_source: String = "Inline <span id='inline-raw'>HTML</span> remains nested.\n\nTail paragraph."
	var inline_html_label: MarkdownLabel = _label(inline_html_source)
	await _settle()
	var inline_html_layout: HTMLLayout = inline_html_label.get_html_layout()
	var inline_span: HTMLElement = inline_html_layout.get_body().query_selector("#inline-raw")
	_check(inline_span != null, "Self-contained raw inline HTML was not parsed")
	var inline_parent: HTMLNode
	if inline_span != null:
		inline_parent = inline_span.get_parent_node()
	inline_html_label.text = inline_html_source.replace("Tail paragraph.", "Updated tail paragraph.")
	await _settle()
	var retained_inline_span: HTMLElement = inline_html_layout.get_body().query_selector("#inline-raw")
	_check(retained_inline_span == inline_span, "Local Markdown update replaced an unchanged raw inline element")
	if retained_inline_span != null:
		_check(retained_inline_span.get_parent_node() == inline_parent, "Local Markdown update moved inline HTML out of its paragraph")
	if inline_parent != null:
		_check((inline_parent as HTMLElement).get_tag_name() == "p", "Raw inline HTML lost its paragraph parent")
	inline_html_label.queue_free()
	var drag_label: MarkdownLabel = _label("Drag selected text")
	var drag_result: Dictionary = await _try_drag_selected_text(drag_label, true)
	_check(drag_result.dragging and drag_result.data == "Selected Markdown text for dragging",
		"drag_and_drop_selection_enabled did not provide the selected text as drag data")
	var disabled_drag_result: Dictionary = await _try_drag_selected_text(drag_label, false)
	_check(not disabled_drag_result.dragging and disabled_drag_result.data == null,
		"Disabling drag_and_drop_selection_enabled still started a drag")
	drag_label.queue_free()
	var updated: String = issue_source.replace("Content Line 3", "Updated third line")
	label.text = updated
	await _settle()
	_check(label.get_html_layout() == layout, "Editing replaced the HTMLLayout instance")
	_check(body.query_selector("#scope") == scope, "Editing text replaced its compatible container")
	await _compare(label, updated, "Edited container")
	label.text = "<details id=\"issue-6\"><summary>More</summary><p>Hidden content</p></details>"
	await _settle()
	var details: HTMLDetailsElement = label.get_html_layout().get_body().query_selector("#issue-6") as HTMLDetailsElement
	_check(details != null and not details.open, "Issue #6: details did not start closed")
	if details != null:
		details.open = true
		await _settle()
		_check(details.open, "Issue #6: runtime toggle was lost during reflow")
		label.text += "\n\nAn adjacent paragraph"
		await _settle()
		_check(details.open, "Issue #6: adjacent Markdown update reset details state")
		label.text = label.text.replace("<details id=\"issue-6\">", "<details id=\"issue-6\" open>")
		await _settle()
		_check(details.open, "Issue #6: source attribute update did not apply")
		details.open = false
		await _settle()
		var summary: HTMLElement = details.query_selector("summary")
		summary.add_event_listener("focus", _on_focus)
		summary.add_event_listener("keydown", _on_key_down)
		summary.add_event_listener("click", _on_click)
		var canvas: Control = label.get_node("_MarkdownScroll/_MarkdownMargin/_MarkdownCanvas") as Control
		var point: Vector2 = canvas.get_global_transform_with_canvas() * summary.get_bounding_rect().get_center()
		var mouse_down: InputEventMouseButton = InputEventMouseButton.new()
		mouse_down.button_index = MOUSE_BUTTON_LEFT
		mouse_down.pressed = true
		mouse_down.position = point
		var mouse_up: InputEventMouseButton = InputEventMouseButton.new()
		mouse_up.button_index = MOUSE_BUTTON_LEFT
		mouse_up.position = point
		get_root().push_input(mouse_down, true)
		get_root().push_input(mouse_up, true)
		await _settle()
		_check(details.open, "Issue #6: clicking summary did not open details")
		_check(_focus_events > 0, "Clicking summary did not focus the DOM element")
		_check(summary.matches(":focus"), "Clicking summary did not preserve DOM focus state")
		_check(not summary.matches(":focus-visible"), "Pointer focus incorrectly showed the keyboard focus ring")
		_check(summary.add_event_listener("click", _prevent_click) == OK, "Issue #6: click listener could not be attached")
		get_root().push_input(mouse_down, true)
		get_root().push_input(mouse_up, true)
		await _settle()
		_check(details.open, "Issue #6: preventDefault did not cancel the disclosure action")
		summary.remove_event_listener("click", _prevent_click)
		details.open = false
		var keydown_before: int = _keydown_events
		var key_down: InputEventKey = InputEventKey.new()
		key_down.keycode = KEY_SPACE
		key_down.pressed = true
		var key_up: InputEventKey = InputEventKey.new()
		key_up.keycode = KEY_SPACE
		get_root().push_input(key_down, true)
		get_root().push_input(key_up, true)
		await _settle()
		_check(_click_events > 2, "Keyboard Space did not dispatch click")
		_check(_keydown_events > keydown_before, "Focused summary did not receive keydown")
		_check(details.open, "Keyboard Space did not activate the focused summary")
		_check(summary.matches(":focus-visible"), "Keyboard input did not enable focus-visible")
		label.html_interaction_enabled = false
		get_root().push_input(mouse_down, true)
		get_root().push_input(mouse_up, true)
		await _settle()
		_check(details.open, "Disabled HTML interaction still toggled details")
		label.html_interaction_enabled = true
	label.text = "<button id=\"tab-first\">First</button><button id=\"tab-second\">Second</button>"
	await _settle()
	var tab_first: HTMLElement = label.get_html_layout().get_body().query_selector("#tab-first")
	var tab_second: HTMLElement = label.get_html_layout().get_body().query_selector("#tab-second")
	var tab_canvas: Control = label.get_node("_MarkdownScroll/_MarkdownMargin/_MarkdownCanvas") as Control
	tab_canvas.grab_focus()
	var tab_key: InputEventKey = InputEventKey.new()
	tab_key.keycode = KEY_TAB
	tab_key.pressed = true
	get_root().push_input(tab_key, true)
	await _settle()
	_check(tab_first.matches(":focus"), "Tab did not enter the first DOM focusable element")
	get_root().push_input(tab_key, true)
	await _settle()
	_check(tab_second.matches(":focus"), "Tab did not move DOM focus to the next element")
	var shift_tab: InputEventKey = InputEventKey.new()
	shift_tab.keycode = KEY_TAB
	shift_tab.shift_pressed = true
	shift_tab.pressed = true
	get_root().push_input(shift_tab, true)
	await _settle()
	_check(tab_first.matches(":focus"), "Shift+Tab did not move DOM focus to the previous element")
	label.text = "<button id='before-dialog'>Before</button><dialog id='shared-dialog'><button id='dialog-action'>Inside</button></dialog>"
	await _settle()
	var shared_dialog: HTMLDialogElement = label.get_html_layout().get_body().query_selector("#shared-dialog") as HTMLDialogElement
	var dialog_action: HTMLElement = label.get_html_layout().get_body().query_selector("#dialog-action")
	if shared_dialog != null and dialog_action != null:
		_check(shared_dialog.show_modal() == OK, "Markdown host did not open a modal dialog")
		await _settle()
		_check(dialog_action.matches(":focus"), "Markdown host did not focus the modal dialog's first control")
		_check(shared_dialog.add_event_listener("cancel", _prevent_click) == OK, "Markdown dialog cancel listener could not be attached")
		var escape_down: InputEventKey = InputEventKey.new()
		escape_down.keycode = KEY_ESCAPE
		escape_down.pressed = true
		var escape_up: InputEventKey = InputEventKey.new()
		escape_up.keycode = KEY_ESCAPE
		get_root().push_input(escape_down, true)
		get_root().push_input(escape_up, true)
		await _settle()
		_check(shared_dialog.is_modal(), "Preventing the dialog cancel event did not keep it open")
		shared_dialog.remove_event_listener("cancel", _prevent_click)
		get_root().push_input(escape_down, true)
		get_root().push_input(escape_up, true)
		await _settle()
		_check(not shared_dialog.is_modal(), "Markdown host did not close a modal dialog on Escape")
		_check(not dialog_action.matches(":focus"), "Closed Markdown dialog retained DOM focus")
	else:
		_check(false, "Markdown dialog DOM was not available")
	label.text = "<form><input id='required-field' name='field' required><button id='submit-button'>Submit</button></form>"
	await _settle()
	var form: HTMLFormElement = label.get_html_layout().get_body().query_selector("form") as HTMLFormElement
	var required_field: HTMLInputElement = label.get_html_layout().get_body().query_selector("#required-field") as HTMLInputElement
	var submit_button: HTMLElement = label.get_html_layout().get_body().query_selector("#submit-button")
	form.add_event_listener("submit", _on_submit_event)
	form.add_event_listener("formdata", _on_formdata_event)
	required_field.add_event_listener("invalid", _on_invalid_event)
	var form_canvas: Control = label.get_node("_MarkdownScroll/_MarkdownMargin/_MarkdownCanvas") as Control
	var submit_position: Vector2 = form_canvas.get_global_transform_with_canvas() * submit_button.get_bounding_rect().get_center()
	await _click_at(submit_position)
	_check(_invalid_events == 1 and _submit_dom_events == 0, "Shared host did not validate required fields before submit")
	_check(not _invalid_was_cancelable, "invalid event was incorrectly cancelable")
	_check(required_field.matches(":focus"), "Shared host did not focus the first invalid form control")
	required_field.value = "valid"
	await _click_at(submit_position)
	_check(_submit_dom_events == 1 and _formdata_events == 1, "Shared host did not complete the form submit event sequence")
	_check(_formdata_entries.size() == 1 and _formdata_entries[0].name == "field" and
		_formdata_initial_value == "valid" and _formdata_entries[0].value == "changed by formdata",
		"formdata event did not expose editable collected entries")
	label.text = "<button id='touch-target'>Touch</button>"
	await _settle()
	var touch_target: HTMLElement = label.get_html_layout().get_body().query_selector("#touch-target")
	touch_target.add_event_listener("pointerdown", _on_touch_down)
	touch_target.add_event_listener("pointerup", _on_touch_up)
	touch_target.add_event_listener("pointercancel", _on_touch_cancel)
	touch_target.add_event_listener("click", _on_click)
	var touch_canvas: Control = label.get_node("_MarkdownScroll/_MarkdownMargin/_MarkdownCanvas") as Control
	var touch_position: Vector2 = touch_canvas.get_global_transform_with_canvas() * touch_target.get_bounding_rect().get_center()
	var touch_clicks_before: int = _click_events
	var screen_down: InputEventScreenTouch = InputEventScreenTouch.new()
	screen_down.index = 0
	screen_down.position = touch_position
	screen_down.pressed = true
	var screen_up: InputEventScreenTouch = InputEventScreenTouch.new()
	screen_up.index = 0
	screen_up.position = touch_position
	get_root().push_input(screen_down, true)
	get_root().push_input(screen_up, true)
	await _settle()
	_check(_touch_down_events == 1 and _touch_up_events == 1, "Markdown host did not route touch as pointer events")
	_check(_touch_pointer_type == &"touch", "Touch pointer events did not report the touch pointer type")
	_check(_click_events == touch_clicks_before + 1 and touch_target.matches(":focus"),
		"Touch activation did not focus and click the primary target")
	screen_down.position = touch_position
	get_root().push_input(screen_down, true)
	screen_up.position = touch_position
	screen_up.canceled = true
	get_root().push_input(screen_up, true)
	await _settle()
	_check(_touch_cancel_events == 1 and _click_events == touch_clicks_before + 1,
		"Canceled touch incorrectly activated its target")
	touch_target.add_event_listener("pointerdown", _capture_touch)
	touch_target.add_event_listener("pointermove", _record_touch_move)
	_touch_capture_target = touch_target
	_touch_capture_moves.clear()
	screen_up.canceled = false
	get_root().push_input(screen_down, true)
	var touch_delta: Vector2 = Vector2(80.0, 45.0)
	var screen_drag: InputEventScreenDrag = InputEventScreenDrag.new()
	screen_drag.index = 0
	screen_drag.position = touch_position + touch_delta
	screen_drag.relative = touch_delta
	get_root().push_input(screen_drag, true)
	screen_up.position = touch_position + touch_delta
	get_root().push_input(screen_up, true)
	await _settle()
	_check(not _touch_capture_moves.is_empty() and
		_touch_capture_moves.back().is_equal_approx(_touch_capture_start + touch_delta),
		"Captured Markdown touch movement used coordinates from a different layout space")
	var native_html_label: HTMLLabel = HTMLLabel.new()
	native_html_label.size = Vector2(400.0, 300.0)
	get_root().add_child(native_html_label)
	native_html_label.text = "<details id=\"native-details\"><summary id=\"native-summary\">Native host</summary><p>Content</p></details>"
	await _settle()
	var native_details: HTMLDetailsElement = native_html_label.query_selector("#native-details") as HTMLDetailsElement
	var native_summary: HTMLElement = native_html_label.query_selector("#native-summary")
	var native_canvas: Control = native_html_label.get_node("_HTMLScroll/_HTMLContent/_HTMLCanvas") as Control
	var native_point: Vector2 = native_canvas.get_global_transform_with_canvas() * native_summary.get_bounding_rect().get_center()
	var native_click_count: Array[int] = [0,]
	native_summary.add_event_listener("click", func(_event: HTMLEvent) -> void: native_click_count[0] += 1)
	var native_mouse_down: InputEventMouseButton = InputEventMouseButton.new()
	native_mouse_down.button_index = MOUSE_BUTTON_LEFT
	native_mouse_down.pressed = true
	native_mouse_down.position = native_point
	var native_mouse_up: InputEventMouseButton = InputEventMouseButton.new()
	native_mouse_up.button_index = MOUSE_BUTTON_LEFT
	native_mouse_up.position = native_point
	get_root().push_input(native_mouse_down, true)
	get_root().push_input(native_mouse_up, true)
	await _settle()
	_check(native_details.open and native_click_count[0] == 1, "HTMLLabel delegated summary click exactly once")
	_check(native_summary.matches(":focus") and not native_summary.matches(":focus-visible"), "HTMLLabel pointer focus state was incorrect")
	native_details.open = false
	var native_key_down: InputEventKey = InputEventKey.new()
	native_key_down.keycode = KEY_SPACE
	native_key_down.pressed = true
	var native_key_up: InputEventKey = InputEventKey.new()
	native_key_up.keycode = KEY_SPACE
	get_root().push_input(native_key_down, true)
	get_root().push_input(native_key_up, true)
	await _settle()
	_check(native_details.open and native_click_count[0] == 2, "HTMLLabel keyboard activation did not use the shared click path")
	_check(native_summary.matches(":focus-visible"), "HTMLLabel keyboard focus state was not visible")
	native_html_label.form_submitted.connect(_on_form_submitted)
	native_html_label.text = "<form><input name='value' value='ok'><button id='submit-form' type='submit'>Submit</button></form>"
	await _settle()
	var native_form: HTMLFormElement = native_html_label.query_selector("form") as HTMLFormElement
	native_form.add_event_listener("formdata", _on_formdata_event)
	var native_submit_button: HTMLElement = native_html_label.query_selector("#submit-form")
	var submit_point: Vector2 = native_canvas.get_global_transform_with_canvas() * native_submit_button.get_bounding_rect().get_center()
	var submit_down: InputEventMouseButton = InputEventMouseButton.new()
	submit_down.button_index = MOUSE_BUTTON_LEFT
	submit_down.pressed = true
	submit_down.position = submit_point
	var submit_up: InputEventMouseButton = InputEventMouseButton.new()
	submit_up.button_index = MOUSE_BUTTON_LEFT
	submit_up.position = submit_point
	get_root().push_input(submit_down, true)
	get_root().push_input(submit_up, true)
	await _settle()
	_check(_form_submit_events == 1 and _formdata_events == 2 and _submitted_entries[0].value == "changed by formdata",
		"HTMLLabel did not preserve formdata event edits in its submission signal")
	native_html_label.queue_free()
	label.text = "<input id=\"shared-checkbox\" type=\"checkbox\">"
	await _settle()
	var checkbox: HTMLInputElement = label.get_html_layout().get_body().query_selector("#shared-checkbox") as HTMLInputElement
	_check(checkbox != null and not checkbox.checked, "Shared checkbox did not start unchecked")
	if checkbox != null:
		var checkbox_canvas: Control = label.get_node("_MarkdownScroll/_MarkdownMargin/_MarkdownCanvas") as Control
		var checkbox_point: Vector2 = checkbox_canvas.get_global_transform_with_canvas() * checkbox.get_bounding_rect().get_center()
		var checkbox_down: InputEventMouseButton = InputEventMouseButton.new()
		checkbox_down.button_index = MOUSE_BUTTON_LEFT
		checkbox_down.pressed = true
		checkbox_down.position = checkbox_point
		var checkbox_up: InputEventMouseButton = InputEventMouseButton.new()
		checkbox_up.button_index = MOUSE_BUTTON_LEFT
		checkbox_up.position = checkbox_point
		_check(checkbox.add_event_listener("mouseover", _on_mouse_over) == OK, "Checkbox mouseover listener could not be attached")
		var checkbox_motion: InputEventMouseMotion = InputEventMouseMotion.new()
		checkbox_motion.position = checkbox_point
		get_root().push_input(checkbox_motion, true)
		await _settle()
		_check(_hover_events > 0, "Shared hover path did not dispatch mouseover")
		get_root().push_input(checkbox_down, true)
		get_root().push_input(checkbox_up, true)
		await _settle()
		_check(checkbox.checked, "Shared checkbox click did not toggle input")
		label.text += "\n\nAdjacent text"
		await _settle()
		_check(checkbox.checked, "Adjacent source update reset checkbox state")
		_check(checkbox.add_event_listener("click", _prevent_click) == OK, "Checkbox click listener could not be attached")
		get_root().push_input(checkbox_down, true)
		get_root().push_input(checkbox_up, true)
		await _settle()
		_check(checkbox.checked, "preventDefault did not cancel checkbox toggle")
		checkbox.remove_event_listener("click", _prevent_click)
	label.text = "first\nsecond\n\nthird  \nfourth\\\nfifth"
	await _settle()
	var html: String = label.get_rendered_html()
	_check(html.contains("first\nsecond"), "Default soft break was not preserved as HTML whitespace")
	_check(html.count("<br") == 2, "Explicit hard breaks were not emitted")
	label.soft_break_mode = MarkdownLabel.SOFT_BREAK_LINE_BREAK
	await _settle()
	_check(label.get_rendered_html().count("<br") == 3, "Visible soft-break mode was not applied")
	await _compare(label, label.text, "Soft-break option")
	label.soft_break_mode = MarkdownLabel.SOFT_BREAK_SPACE
	label.text = "<div style=\"white-space:pre-wrap\">One\nTwo\n\nThree\n</div>\n\n~~~gdscript\nfunc greet():\n\tprint(\"Hello\")\n~~~"
	await _settle()
	label.select_all()
	_check(label.get_selected_text().contains("\tprint"), "Code block tab was lost")
	_check(label.get_rendered_html().contains("One\nTwo"), "HTML source whitespace was changed")
	label.soft_break_mode = MarkdownLabel.SOFT_BREAK_LINE_BREAK
	await _settle()
	_check(not label.get_rendered_html().contains("One<br"), "Soft-break mode changed raw HTML")
	await _compare(label, label.text, "Raw whitespace and code")

	var sources: Array[String] = [
		issue_source,
		"<details open><summary>More</summary>\n\nA **bold** paragraph.\n\n<div>Nested\n\nInner paragraph\n</div>\n\n</details>\n\n# After",
		"<div><section>\n\nRepeated 中文 &amp; repeated\n\n</section></div>\n\nLast",
		"<table><tr><td>First\n\nSecond\n</td></tr></table>\n\nAfter",
		"<div><p>Broken</div>\n\nOutside",
		"<!-- a comment\n\nwith blank lines -->\n\nAfter",
		"<style>p {color:red;}\n\n</style>\n\n# Styled\n\nText",
		"<pre>one\n\tindented\n\nthree</pre>\n\n<textarea>one\n\ntwo</textarea>",
		"# Prefix\n\nParagraph **with** a [link](https://example.com).\n\n|A|B|\n|--|--|\n|One|Two|\n\n- First\n- Second\n\n~~~gdscript\nfunc greet():\n\tpass\n~~~",
		"A note.[^old]\n\n[^old]: Old note\n\nA second note.[^next]\n\n[^next]: Next note",
		"# Windows\n\nFirst  \nSecond\n\n<div>One\n\nTwo\n</div>",
	]
	for source: String in sources:
		var stream: MarkdownLabel = _label("")
		stream.streaming_enabled = true
		var step: int = maxi(1, source.length() / 9)
		var offset: int
		while offset < source.length():
			var chunk: String = source.substr(offset, step)
			stream.append_text(chunk)
			stream.flush_pending_layout()
			offset += chunk.length()
			await process_frame
			await _compare(stream, stream.text, "Partial %s" % stream.text.left(24))
		stream.finish_stream()
		await _settle()
		await _compare(stream, source, "Streamed %s" % source.left(24))
		stream.queue_free()

	var stable_source: String = "# Stable\n\nFirst paragraph\n\nSecond paragraph"
	label.soft_break_mode = MarkdownLabel.SOFT_BREAK_SPACE
	label.streaming_enabled = true
	label.text = stable_source
	await _settle()
	layout = label.get_html_layout()
	var heading: HTMLElement = layout.get_body().query_selector("h1")
	layout.set_layout_statistics_enabled(true)
	layout.reset_layout_statistics()
	label.append_text("\n\nNew paragraph")
	label.flush_pending_layout()
	await _settle()
	_check(layout.get_body().query_selector("h1") == heading, "Appending a paragraph replaced the stable heading")
	var stats: Dictionary = layout.get_layout_statistics()
	_check(stats.markdown_parse_count <= 2, "Appending parsed the stable prefix again")
	_check(stats.markdown_retained_node_count > 0, "Appending did not retain stable DOM nodes")
	await _compare(label, label.text, "Pure Markdown fast path")

	label.text = "<div id=\"dup\" title=\"Repeated 中文\">Repeated 中文 &amp; repeated\n\nRepeated 中文 &amp; repeated\n</div>"
	await _settle()
	var paragraph: HTMLElement = label.get_html_layout().get_body().query_selector("#dup p")
	var paragraph_y: float = paragraph.get_bounding_rect().position.y
	var mapped_y: float = label.get_scroll_offset_for_source_line(2.0, 4)
	_check(mapped_y >= paragraph_y - 1.0, "Repeated text or HTML attributes captured another line's source mapping")
	label.select_all()
	var selected: String = label.get_selected_text()
	var highlight: Array[Rect2] = label.get_html_layout().get_selection_rects(0, selected.length())
	_check(not highlight.is_empty(), "Selected DOM text had no highlight geometry")
	label.text = "Footnote.[^new]\n\n[^new]: A new note"
	await _settle()
	var marker: HTMLElement = label.get_html_layout().get_body().query_selector(".dockit-footnote-ref")
	_check(marker != null and marker.get_text_content() == "1", "Replacing a document retained old footnote numbering")
	await _compare(label, label.text, "Replaced footnotes")
	# 先预热公式字体，再检查连续替换不会累积退役纹理
	label.text = "$x^{0123456789}$"
	await _settle()
	label.text = "Formula cleared"
	await _settle()
	var resources_before: int = int(Performance.get_monitor(Performance.OBJECT_RESOURCE_COUNT))
	for number: int in range(12):
		label.text = "$x^%d$" % number
		await _settle()
		label.text = "Formula cleared"
		await _settle()
	var resources_after: int = int(Performance.get_monitor(Performance.OBJECT_RESOURCE_COUNT))
	_check(resources_after <= resources_before + 2, "Replacing formulas accumulated retired texture resources")
	label.queue_free()
	await process_frame
	OS.set_environment("DOCKIT_MARKDOWN_FULL_BUILD", "0")
	print("Markdown mixed DOM regression: %d failures" % _failures.size())
	quit(0 if _failures.is_empty() else 1)
