extends SceneTree


var _failures: Array[String]


func _initialize() -> void:
	_run.call_deferred()


func _check(p_passed: bool, p_message: String) -> void:
	if not p_passed:
		_failures.append(p_message)
		push_error(p_message)


func _canvas(p_node: Node) -> Control:
	if p_node.get_class() == "MarkdownLabelCanvas":
		return p_node as Control
	for child: Node in p_node.get_children(true):
		var found: Control = _canvas(child)
		if found != null:
			return found
	return null


func _key(p_code: Key, p_shift: bool = false) -> void:
	var event: InputEventKey = InputEventKey.new()
	event.pressed = true
	event.keycode = p_code
	event.shift_pressed = p_shift
	root.push_input(event, true)


func _click_rendered_text(p_label: MarkdownLabel, p_needle: String, p_character: int) -> void:
	var layout: HTMLLayout = p_label.get_html_layout()
	var rendered: String = layout.get_plain_text()
	var offset: int = rendered.find(p_needle) + p_character
	var rects: Array[Rect2] = layout.get_selection_rects(offset, offset + 1)
	if rects.is_empty():
		_check(false, "Could not locate rendered code character %s" % p_needle)
		return
	var canvas: Control = _canvas(p_label)
	var position: Vector2 = canvas.global_position + rects[0].position + Vector2(rects[0].size.x * 0.2, rects[0].size.y * 0.5)
	var down: InputEventMouseButton = InputEventMouseButton.new()
	down.button_index = MOUSE_BUTTON_LEFT
	down.pressed = true
	down.position = position
	down.global_position = position
	root.push_input(down, true)
	var up: InputEventMouseButton = InputEventMouseButton.new()
	up.button_index = MOUSE_BUTTON_LEFT
	up.position = position
	up.global_position = position
	root.push_input(up, true)


func _run() -> void:
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(760.0, 560.0)
	label.editable = true
	root.add_child(label)
	label.text = "```gdscript\nprint(\"猫<&>\")\n    second_line\n```\n\nAfter the block."
	await process_frame
	await process_frame
	var source: String = label.text
	var html: String = label.get_rendered_html()
	_check(html.contains("<pre><code") and html.contains("print(\"猫&lt;&amp;&gt;\")") and not html.contains("```gdscript"),
		"A fenced code block did not stay rendered with its delimiters hidden")
	_check(label.get_html_layout().get_plain_text().contains("print(\"猫<&>\")"),
		"HTML escaping changed the visible code text")
	_click_rendered_text(label, "print(\"猫<&>\")", 9)
	var expected_source: int = source.find("print") + 9
	var hit: int = label.get_source_selection().y
	_check(hit >= expected_source and hit <= expected_source + 1,
		"Rendered code hit-testing did not map back to the exact source character: %d vs %d" % [hit, expected_source])

	var code_start: int = source.find("print")
	var second_start: int = source.find("second_line")
	var selected_end: int = second_start + "second_line".length()
	label.select_source(code_start, selected_end)
	_canvas(label).grab_focus()
	_key(KEY_TAB)
	await process_frame
	var indented_source: String = "```gdscript\n  print(\"猫<&>\")\n      second_line\n```\n\nAfter the block."
	_check(label.text == indented_source, "Tab did not indent every selected code line while preserving fence syntax")
	_check(label.get_selected_text() == "print(\"猫<&>\")\n      second_line", "Indenting code lines did not preserve the selected code text")
	label.undo()
	await process_frame
	_check(label.text == source and label.get_source_selection() == Vector2i(code_start, selected_end),
		"Undo did not restore the code source and selection after multi-line indentation")
	label.redo()
	await process_frame
	_check(label.text == indented_source, "Redo did not restore multi-line code indentation")
	_key(KEY_TAB, true)
	await process_frame
	_check(label.text == source, "Shift+Tab did not outdent every selected code line")
	label.undo()
	await process_frame
	_check(label.text == indented_source, "Undo did not restore outdented code lines")

	label.text = "```\n- code marker\n> code marker\n```"
	await process_frame
	var list_like_end: int = label.text.find("- code marker") + "- code marker".length()
	label.select_source(list_like_end, list_like_end)
	_canvas(label).grab_focus()
	_key(KEY_ENTER)
	_check(label.text.contains("- code marker\n"), "Enter inside code did not insert a body line")
	_check(not label.text.contains("- code marker\n- "), "Enter treated code content as a Markdown list item")
	var quote_like_end: int = label.text.find("> code marker") + "> code marker".length()
	label.select_source(quote_like_end, quote_like_end)
	_key(KEY_ENTER)
	_check(not label.text.contains("> code marker\n> "), "Enter treated code content as a Markdown quote")

	var protected_source: String = "```gdscript\nvalue\n```"
	label.text = protected_source
	await process_frame
	var value_start: int = protected_source.find("value")
	label.select_source(value_start, value_start)
	_canvas(label).grab_focus()
	_key(KEY_BACKSPACE)
	_check(label.text == protected_source, "Backspace at the first code character removed the opening fence boundary")
	var value_end: int = protected_source.find("value") + "value".length()
	label.select_source(value_end, value_end)
	_key(KEY_DELETE)
	_check(label.text == protected_source, "Delete at the last code character removed the closing fence boundary")
	var one_line_height: float = label.get_html_layout().get_body().query_selector("pre").get_bounding_rect().size.y
	_key(KEY_ENTER)
	var two_line_height: float = label.get_html_layout().get_body().query_selector("pre").get_bounding_rect().size.y
	_check(two_line_height > one_line_height + 5.0, "Enter at the code-body end did not immediately create another visual line")
	var new_line_caret: int = label.get_source_selection().y
	_key(KEY_UP)
	_check(label.get_source_selection().y < new_line_caret, "Up could not leave a newly inserted empty code line")
	_key(KEY_DOWN)
	_check(label.get_source_selection().y == new_line_caret, "Down could not navigate back to the trailing empty code line")
	label.text = "Before\n\n```\n\n```\n\nAfter"
	await process_frame
	label.select_source(0, 0)
	_canvas(label).grab_focus()
	_key(KEY_DOWN)
	_check(label.get_source_selection().y == label.text.find("```\n") + 4,
		"Down from the preceding paragraph did not enter an empty code block")
	_key(KEY_DOWN)
	_check(label.get_source_selection().y == label.text.find("After"),
		"Down could not leave an empty code block for the following paragraph: %s" % str(label.get_source_selection()))
	_key(KEY_UP)
	_check(label.get_source_selection().y == label.text.find("```\n") + 4,
		"Up from the following paragraph did not enter an empty code block: %s" % str(label.get_source_selection()))

	label.text = "```gdscript\n```"
	await process_frame
	var empty_caret: int = label.text.find("\n") + 1
	label.select_source(empty_caret, empty_caret)
	_canvas(label).grab_focus()
	var empty_height: float = label.get_html_layout().get_body().query_selector("pre").get_bounding_rect().size.y
	_key(KEY_ENTER)
	await process_frame
	_check(label.text == "```gdscript\n\n\n```", "Enter in an empty fenced block did not create a second code-body line")
	_check(label.get_source_selection() == Vector2i(empty_caret + 1, empty_caret + 1), "Enter in an empty fenced block did not move the caret to the new line")
	_check(label.get_html_layout().get_body().query_selector("pre").get_bounding_rect().size.y > empty_height + 5.0,
		"Enter in an empty fenced block did not immediately increase its visual line count")
	label.undo()
	await process_frame
	_check(label.text == "```gdscript\n```", "Undo did not remove the line created in an empty code block")
	_check(label.get_source_selection() == Vector2i(empty_caret, empty_caret), "Undo did not restore the empty code block caret")
	label.redo()
	await process_frame
	_check(label.text == "```gdscript\n\n\n```", "Redo did not restore the second empty code-body line")

	label.visible = false
	var empty_label: MarkdownLabel = MarkdownLabel.new()
	empty_label.size = Vector2(360.0, 180.0)
	empty_label.editable = true
	root.add_child(empty_label)
	empty_label.text = "```gdscript\n```"
	await process_frame
	await process_frame
	var empty_layout: HTMLLayout = empty_label.get_html_layout()
	var empty_pre: HTMLElement = empty_layout.get_body().query_selector("pre")
	var empty_pre_rect: Rect2 = empty_pre.get_bounding_rect() if empty_pre != null else Rect2()
	_check(empty_pre != null and empty_pre_rect.size.y > 0.0,
		"An empty code block did not create DOM geometry for its caret stop")
	empty_label.text = "```gdscript\nM\n```"
	await process_frame
	await process_frame
	var normal_pre: HTMLElement = empty_label.get_html_layout().get_body().query_selector("pre")
	var normal_pre_height: float = normal_pre.get_bounding_rect().size.y if normal_pre != null else 0.0
	empty_label.text = "```gdscript\n```"
	await process_frame
	await process_frame
	empty_layout = empty_label.get_html_layout()
	empty_pre = empty_layout.get_body().query_selector("pre")
	empty_pre_rect = empty_pre.get_bounding_rect() if empty_pre != null else Rect2()
	_check(normal_pre_height > 0.0 and absf(empty_pre_rect.size.y - normal_pre_height) <= 1.5,
		"The virtual empty code line did not preserve one actual code-font line height: %s vs %s" % [str(empty_pre_rect.size.y), str(normal_pre_height)])
	var empty_code_line: HTMLElement = empty_layout.get_body().query_selector(".dockit-empty-code-line")
	var empty_code_line_rect: Rect2 = empty_code_line.get_bounding_rect() if empty_code_line != null else Rect2()
	if empty_pre != null and empty_code_line != null:
		var code_padding_left: float = empty_layout.get_computed_style_property(empty_pre, "padding-left").to_float()
		var code_padding_top: float = empty_layout.get_computed_style_property(empty_pre, "padding-top").to_float()
		var code_border_left: float = empty_layout.get_computed_style_property(empty_pre, "border-left-width").to_float()
		var code_border_top: float = empty_layout.get_computed_style_property(empty_pre, "border-top-width").to_float()
		_check(empty_code_line_rect.size.x > 0.0 and empty_code_line_rect.position.x >=
			empty_pre_rect.position.x + code_padding_left + code_border_left - 1.0,
			"The empty code caret anchor collapsed to the panel edge and ignored its original horizontal padding")
		_check(empty_code_line_rect.position.y >= empty_pre_rect.position.y + code_padding_top + code_border_top - 1.0,
			"The empty code caret anchor ignored its original vertical padding")
	if empty_pre != null:
		var empty_canvas: Control = _canvas(empty_label)
		var empty_position: Vector2 = empty_canvas.global_position + empty_pre_rect.get_center()
		var empty_down: InputEventMouseButton = InputEventMouseButton.new()
		empty_down.button_index = MOUSE_BUTTON_LEFT
		empty_down.pressed = true
		empty_down.position = empty_position
		empty_down.global_position = empty_position
		root.push_input(empty_down, true)
		var empty_up: InputEventMouseButton = InputEventMouseButton.new()
		empty_up.button_index = MOUSE_BUTTON_LEFT
		empty_up.position = empty_position
		empty_up.global_position = empty_position
		root.push_input(empty_up, true)
		var empty_body_start: int = empty_label.text.find("\n") + 1
		_check(empty_label.get_source_selection() == Vector2i(empty_body_start, empty_body_start),
			"Clicking an empty code block did not place the caret in its body: got %s, expected %d at %s" % [str(empty_label.get_source_selection()), empty_body_start, str(empty_pre_rect)])
	empty_label.text = "> ```gdscript\n> M\n> ```"
	await process_frame
	await process_frame
	var nested_pre: HTMLElement = empty_label.get_html_layout().get_body().query_selector("pre")
	var nested_pre_height: float = nested_pre.get_bounding_rect().size.y if nested_pre != null else 0.0
	empty_label.text = "> ```gdscript\n> ```"
	await process_frame
	await process_frame
	var nested_empty_pre: HTMLElement = empty_label.get_html_layout().get_body().query_selector("pre")
	var nested_empty_rect: Rect2 = nested_empty_pre.get_bounding_rect() if nested_empty_pre != null else Rect2()
	_check(nested_pre_height > 0.0 and absf(nested_empty_rect.size.y - nested_pre_height) <= 1.5,
		"An empty fenced code block inside a quote did not preserve a code-font line height")
	var nested_empty_canvas: Control = _canvas(empty_label)
	var nested_empty_position: Vector2 = nested_empty_canvas.global_position + nested_empty_rect.get_center()
	var nested_empty_down: InputEventMouseButton = InputEventMouseButton.new()
	nested_empty_down.button_index = MOUSE_BUTTON_LEFT
	nested_empty_down.pressed = true
	nested_empty_down.position = nested_empty_position
	nested_empty_down.global_position = nested_empty_position
	root.push_input(nested_empty_down, true)
	var nested_empty_up: InputEventMouseButton = InputEventMouseButton.new()
	nested_empty_up.button_index = MOUSE_BUTTON_LEFT
	nested_empty_up.position = nested_empty_position
	nested_empty_up.global_position = nested_empty_position
	root.push_input(nested_empty_up, true)
	var nested_empty_body_start: int = empty_label.text.rfind("> ```") + 2
	_check(empty_label.get_source_selection() == Vector2i(nested_empty_body_start, nested_empty_body_start),
		"Clicking an empty fenced code block inside a quote did not map its virtual line to the code body")
	label.visible = true

	label.size = Vector2(360.0, 180.0)
	var scrolled_source: String = ""
	for index: int in range(18):
		scrolled_source += "Earlier paragraph %d keeps the document tall.\n\n" % index
	var scrolled_code: String = "func greet(name: String) -> void:\n\tprint(\"Hello, \", name)"
	scrolled_source += "## Code\n\n```gdscript\n" + scrolled_code + "\n```\n\n"
	for index: int in range(18):
		scrolled_source += "Later paragraph %d keeps the scrollbar range.\n\n" % index
	label.text = scrolled_source
	await process_frame
	await process_frame
	var scroll_bar: VScrollBar = label.get_v_scroll_bar()
	scroll_bar.value = minf(260.0, maxf(0.0, scroll_bar.max_value - scroll_bar.page))
	await process_frame
	var scrolled_code_start: int = label.text.find(scrolled_code)
	label.select_source(scrolled_code_start + scrolled_code.length(), scrolled_code_start + scrolled_code.length())
	_canvas(label).grab_focus()
	for _index: int in range(scrolled_code.length()):
		_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text.contains("```gdscript\n\n```"), "Deleting all code characters did not leave an editable empty code line")
	_check(label.get_source_selection() == Vector2i(scrolled_code_start, scrolled_code_start),
		"Clearing the code body moved the caret away from its empty source line")
	_check(scroll_bar.value > 0.0, "Deleting all code characters unexpectedly scrolled the document to the top")
	var scrolled_empty_body: int = label.text.find("```gdscript") + "```gdscript\n".length()
	var body_line: int = label.text.substr(0, scrolled_empty_body).count("\n")
	var line_count: int = label.text.count("\n") + 1
	var empty_code_layout: HTMLLayout = label.get_html_layout()
	var empty_code_pre: HTMLElement = empty_code_layout.get_body().query_selector("pre")
	var empty_code_rect: Rect2 = empty_code_pre.get_bounding_rect() if empty_code_pre != null else Rect2()
	_check(empty_code_pre != null and empty_code_rect.size.y > 0.0, "Empty code body lost its DOM caret geometry")
	if empty_code_pre != null:
		var mapped_line: float = label.get_source_line_at_scroll_offset(empty_code_rect.get_center().y, line_count)
		var code_open_line: int = label.text.substr(0, label.text.find("```gdscript")).count("\n")
		var code_close_line: int = label.text.find("```gdscript") + "```gdscript".length()
		code_close_line = label.text.substr(0, label.text.find("\n```", code_close_line)).count("\n")
		_check(mapped_line >= float(code_open_line) and mapped_line <= float(code_close_line),
			"Empty code DOM geometry mapped outside its fenced source block: %s" % str(mapped_line))
	_canvas(label).grab_focus()
	_key(KEY_BACKSPACE)
	await process_frame
	_check(not label.text.contains("```gdscript"), "Backspace could not remove the visually empty code block")

	if not _failures.is_empty():
		quit(1)
		return
	print("Markdown fenced code editing regression passed")
	quit(0)
