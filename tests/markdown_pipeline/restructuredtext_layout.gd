extends SceneTree


var _failures: Array[String]
var _touch_down_events: int
var _touch_up_events: int
var _touch_pointer_type: StringName
var _invalid_events: int
var _invalid_was_cancelable: bool
var _submit_events: int
var _formdata_events: int
var _formdata_entries: Array[Dictionary]
var _reset_events: int


func _initialize() -> void:
	_run.call_deferred()


func _check(p_passed: bool, p_message: String) -> void:
	if not p_passed:
		_failures.append(p_message)
		push_error(p_message)


func _prevent_default(p_event: HTMLEvent) -> void:
	p_event.prevent_default()


func _on_touch_down(event: HTMLPointerEvent) -> void:
	_touch_down_events += 1
	_touch_pointer_type = event.pointer_type


func _on_touch_up(event: HTMLPointerEvent) -> void:
	_touch_up_events += 1
	_touch_pointer_type = event.pointer_type


func _on_invalid(p_event: HTMLEvent) -> void:
	_invalid_events += 1
	_invalid_was_cancelable = p_event.cancelable


func _on_submit(_event: HTMLEvent) -> void:
	_submit_events += 1


func _on_formdata(p_event: HTMLFormDataEvent) -> void:
	_formdata_events += 1
	_formdata_entries = p_event.form_data


func _on_reset(_event: HTMLEvent) -> void:
	_reset_events += 1


func _settle() -> void:
	await process_frame
	await process_frame


func _run() -> void:
	var label: RestructuredtextLabel = RestructuredtextLabel.new()
	label.size = Vector2(620.0, 520.0)
	get_root().add_child(label)
	label.rst_text = """.. _intro:

RST Heading
===========

A paragraph with **bold**, *italic*, ``literal``, and `Link <https://example.org>`_.

.. note:: Important note body.

.. code-block:: gdscript

    func greet():
        print("hello")

.. _table:

+---+---+
| A | B |
+===+===+
| C | D |
+---+---+

Footnote reference [1]_.

.. [1] Footnote definition.
"""
	await process_frame
	await process_frame
	var rendered_html: String = label.get_rendered_html()
	_check(rendered_html.contains("<h1") and rendered_html.contains("<table") and rendered_html.contains("Footnote definition"), "RST rendered HTML did not expose the current layout DOM")
	var html_layout: HTMLLayout = label.get_html_layout()
	_check(html_layout != null and html_layout.get_body() != null, "RestructuredtextLabel did not expose its live HTMLLayout")
	label.select_all()
	var selected_text: String = label.get_selected_text()
	_check(label.get_rendered_block_count() >= 7, "RST blocks did not reach the shared HTML renderer")
	_check(selected_text.contains("RST Heading") and selected_text.contains("Important note body"), "RST block text is missing from selection")
	_check(selected_text.contains("bold") and selected_text.contains("literal") and selected_text.contains("Link"), "RST inline markup was not converted to selectable DOM text")
	_check(selected_text.contains("    print(\"hello\")"), "RST code block indentation was lost")
	_check(selected_text.contains("A") and selected_text.contains("B") and selected_text.contains("C") and selected_text.contains("D"), "RST table cell text is missing")
	_check(label.has_anchor("intro") and label.has_anchor("table"), "RST target anchors were not exposed by HTMLLayout")
	_check(label.scroll_to_anchor("table"), "RST table anchor did not have a layout offset")
	label.size.y = 120.0
	await process_frame
	await process_frame
	var signal_scroll_values: Array[float] = []
	label.link_pressed.connect(func(_uri: String) -> void: signal_scroll_values.append(label.get_v_scroll_bar().value))
	label.get_v_scroll_bar().value = 0.0
	label.activate_link_uri("#rst-footnote-def-1")
	_check(not signal_scroll_values.is_empty() and signal_scroll_values[0] > 0.0, "RST footnote anchor was not scrolled into view before link_pressed")
	var base_height: float = label.get_content_height()
	var stylesheet: CSSStyleSheet = CSSStyleSheet.new()
	stylesheet.css_text = ".rst-admonition-note { margin-bottom: 64px; }"
	label.stylesheet = stylesheet
	await process_frame
	await process_frame
	var styled_height: float = label.get_content_height()
	_check(styled_height > base_height + 30.0, "RST author stylesheet did not affect internal HTML layout")
	_check(label.has_anchor("intro") and label.get_rendered_block_count() >= 7, "RST DOM queries became stale after stylesheet changes")
	stylesheet.css_text = ".rst-admonition-note { margin-bottom: 96px; }"
	await process_frame
	await process_frame
	var reloaded_style_height: float = label.get_content_height()
	_check(reloaded_style_height > styled_height + 20.0, "Editing an assigned CSSStyleSheet did not reapply its rules")
	var theme: Theme = Theme.new()
	var header_panel: StyleBoxFlat = StyleBoxFlat.new()
	header_panel.set_content_margin(SIDE_TOP, 72.0)
	theme.set_stylebox(&"admonition_note_header_panel", &"RestructuredtextLabel", header_panel)
	label.theme = theme
	await process_frame
	await process_frame
	_check(label.get_content_height() > reloaded_style_height + 50.0, "RST admonition header StyleBox did not reach its HTML title element")
	label.rst_text = "x".repeat(180)
	label.autowrap_mode = TextServer.AUTOWRAP_ARBITRARY
	await process_frame
	await process_frame
	var wrapped_height: float = label.get_content_height()
	label.autowrap_mode = TextServer.AUTOWRAP_OFF
	await process_frame
	await process_frame
	_check(wrapped_height > label.get_content_height() + 10.0, "RST autowrap mode was not mapped to HTML layout")
	_check(label.html_interaction_enabled, "RST HTML interaction should be enabled by default")
	var body: HTMLElement = label.get_html_layout().get_body()
	_check(body.set_inner_html("<details id=\"rst-disclosure\"><summary>More</summary><p>Content</p></details>") == OK, "RST DOM edit failed")
	await process_frame
	await process_frame
	var disclosure: HTMLDetailsElement = body.query_selector("#rst-disclosure") as HTMLDetailsElement
	_check(disclosure != null and not disclosure.open, "RST disclosure did not start closed")
	if disclosure != null:
		var summary: HTMLElement = disclosure.query_selector("summary")
		var canvas: Control = label.get_node("RSTScrollContainer/RSTMarginContainer/RSTDocumentCanvas") as Control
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
		await process_frame
		await process_frame
		_check(disclosure.open, "RST summary click did not open details")
	_check(body.set_inner_html("<button id=\"rst-tab-first\">First</button><button id=\"rst-tab-second\">Second</button>") == OK,
		"RST keyboard navigation DOM update failed")
	await _settle()
	var first_button: HTMLElement = body.query_selector("#rst-tab-first")
	var second_button: HTMLElement = body.query_selector("#rst-tab-second")
	var document_canvas: Control = label.get_node("RSTScrollContainer/RSTMarginContainer/RSTDocumentCanvas") as Control
	document_canvas.grab_focus()
	var tab_key: InputEventKey = InputEventKey.new()
	tab_key.keycode = KEY_TAB
	tab_key.pressed = true
	get_root().push_input(tab_key, true)
	await _settle()
	_check(first_button.matches(":focus"), "RST Tab did not enter the first HTML focusable element")
	get_root().push_input(tab_key, true)
	await _settle()
	_check(second_button.matches(":focus"), "RST Tab did not move to the next HTML focusable element")
	var shift_tab: InputEventKey = InputEventKey.new()
	shift_tab.keycode = KEY_TAB
	shift_tab.shift_pressed = true
	shift_tab.pressed = true
	get_root().push_input(shift_tab, true)
	await _settle()
	_check(first_button.matches(":focus"), "RST Shift+Tab did not move to the previous HTML focusable element")
	_check(body.set_inner_html("<button id='rst-before-dialog'>Before</button><dialog id='rst-dialog'><button id='rst-dialog-action'>Inside</button></dialog>") == OK,
		"RST modal-dialog DOM update failed")
	await _settle()
	var rst_dialog: HTMLDialogElement = body.query_selector("#rst-dialog") as HTMLDialogElement
	var rst_dialog_action: HTMLElement = body.query_selector("#rst-dialog-action")
	if rst_dialog != null and rst_dialog_action != null:
		_check(rst_dialog.show_modal() == OK, "RST host did not open a modal dialog")
		await _settle()
		_check(rst_dialog_action.matches(":focus"), "RST host did not focus the modal dialog's first control")
		_check(rst_dialog.add_event_listener("cancel", _prevent_default) == OK, "RST dialog cancel listener could not be attached")
		var escape_down: InputEventKey = InputEventKey.new()
		escape_down.keycode = KEY_ESCAPE
		escape_down.pressed = true
		var escape_up: InputEventKey = InputEventKey.new()
		escape_up.keycode = KEY_ESCAPE
		get_root().push_input(escape_down, true)
		get_root().push_input(escape_up, true)
		await _settle()
		_check(rst_dialog.is_modal(), "Preventing the RST dialog cancel event did not keep it open")
		rst_dialog.remove_event_listener("cancel", _prevent_default)
		get_root().push_input(escape_down, true)
		get_root().push_input(escape_up, true)
		await _settle()
		_check(not rst_dialog.is_modal(), "RST host did not close a modal dialog on Escape")
		_check(not rst_dialog_action.matches(":focus"), "Closed RST dialog retained DOM focus")
	_check(body.set_inner_html("<button id='rst-touch-target'>Touch</button>") == OK, "RST touch target DOM update failed")
	await _settle()
	var touch_target: HTMLElement = body.query_selector("#rst-touch-target")
	touch_target.add_event_listener("pointerdown", _on_touch_down)
	touch_target.add_event_listener("pointerup", _on_touch_up)
	var touch_clicks: Array[int] = [0,]
	touch_target.add_event_listener("click", func(_event: HTMLEvent) -> void: touch_clicks[0] += 1)
	var touch_position: Vector2 = document_canvas.get_global_transform_with_canvas() * touch_target.get_bounding_rect().get_center()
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
	_check(_touch_down_events == 1 and _touch_up_events == 1 and touch_clicks[0] == 1 and
		touch_target.matches(":focus"), "RST host did not focus and activate the touch target")
	_check(_touch_pointer_type == &"touch", "RST touch pointer events did not report the touch pointer type")
	_check(body.set_inner_html("<form><input id='rst-required' name='value' required><button id='rst-submit'>Submit</button><button id='rst-reset' type='reset'>Reset</button></form>") == OK,
		"RST form interaction DOM update failed")
	await _settle()
	var rst_form: HTMLFormElement = body.query_selector("form") as HTMLFormElement
	var rst_required: HTMLInputElement = body.query_selector("#rst-required") as HTMLInputElement
	var rst_submit: HTMLElement = body.query_selector("#rst-submit")
	var rst_reset: HTMLElement = body.query_selector("#rst-reset")
	label.select_all()
	rst_form.add_event_listener("submit", _on_submit)
	rst_form.add_event_listener("formdata", _on_formdata)
	rst_form.add_event_listener("reset", _on_reset)
	rst_required.add_event_listener("invalid", _on_invalid)
	var rst_click_events: Array[int] = [0,]
	rst_submit.add_event_listener("click", func(_event: HTMLEvent) -> void: rst_click_events[0] += 1)
	var form_point: Vector2 = document_canvas.get_global_transform_with_canvas() * rst_submit.get_bounding_rect().get_center()
	var form_down: InputEventMouseButton = InputEventMouseButton.new()
	form_down.button_index = MOUSE_BUTTON_LEFT
	form_down.pressed = true
	form_down.position = form_point
	var form_up: InputEventMouseButton = InputEventMouseButton.new()
	form_up.button_index = MOUSE_BUTTON_LEFT
	form_up.position = form_point
	get_root().push_input(form_down, true)
	get_root().push_input(form_up, true)
	await _settle()
	_check(rst_click_events[0] == 1, "RST click event was not dispatched to the submitter")
	_check(_invalid_events == 1 and _submit_events == 0, "RST host did not run form validation before submit")
	_check(not _invalid_was_cancelable, "RST invalid event was incorrectly cancelable")
	_check(rst_required.matches(":focus"), "RST host did not focus the first invalid form control")
	rst_required.value = "valid"
	rst_form.add_event_listener("submit", _prevent_default)
	get_root().push_input(form_down, true)
	get_root().push_input(form_up, true)
	await _settle()
	_check(_submit_events == 1 and _formdata_events == 0, "Canceled RST submit did not stop before formdata")
	rst_form.remove_event_listener("submit", _prevent_default)
	get_root().push_input(form_down, true)
	get_root().push_input(form_up, true)
	await _settle()
	_check(_submit_events == 2 and _formdata_events == 1, "RST host did not complete the form submit event sequence")
	_check(_formdata_entries.size() == 1 and _formdata_entries[0].name == "value" and
		_formdata_entries[0].value == "valid", "RST formdata event did not expose collected entries")
	rst_required.value = "changed"
	var reset_point: Vector2 = document_canvas.get_global_transform_with_canvas() * rst_reset.get_bounding_rect().get_center()
	form_down.position = reset_point
	form_up.position = reset_point
	get_root().push_input(form_down, true)
	get_root().push_input(form_up, true)
	await _settle()
	_check(_reset_events == 1 and rst_required.value.is_empty(), "RST host did not dispatch reset and restore form defaults")
	rst_required.value = "keep"
	rst_form.add_event_listener("reset", _prevent_default)
	get_root().push_input(form_down, true)
	get_root().push_input(form_up, true)
	await _settle()
	_check(_reset_events == 2 and rst_required.value == "keep", "Canceled RST reset changed its form controls")
	rst_form.remove_event_listener("reset", _prevent_default)
	label.rst_text = "Stable heading\n==============\n\nFirst paragraph"
	await _settle()
	var stable_heading: HTMLElement = label.get_html_layout().get_body().query_selector("h1")
	_check(stable_heading != null, "RST heading was not rendered")
	label.rst_text = "Stable heading\n==============\n\nUpdated paragraph"
	await _settle()
	_check(label.get_html_layout().get_body().query_selector("h1") == stable_heading,
		"RST source update replaced an unchanged DOM element")
	label.clear_document()
	await process_frame
	_check(label.get_selected_text().is_empty() and label.get_rendered_block_count() == 0, "Clearing RST left stale HTML content")
	label.queue_free()
	await process_frame
	print("Restructuredtext layout regression: %d failures" % _failures.size())
	quit(0 if _failures.is_empty() else 1)
