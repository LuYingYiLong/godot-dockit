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

	label.text = "```gdscript\n```"
	await process_frame
	var empty_caret: int = label.text.find("\n") + 1
	label.select_source(empty_caret, empty_caret)
	_canvas(label).grab_focus()
	_key(KEY_ENTER)
	await process_frame
	_check(label.text == "```gdscript\n\n```", "Enter in an empty fenced block did not create a code-body line")
	_check(label.get_source_selection() == Vector2i(empty_caret, empty_caret), "Enter in an empty fenced block left the caret on the hidden closing fence")
	label.undo()
	await process_frame
	_check(label.text == "```gdscript\n```", "Undo did not remove the line created in an empty code block")
	_check(label.get_source_selection() == Vector2i(empty_caret, empty_caret), "Undo did not restore the empty code block caret")
	label.redo()
	await process_frame
	_check(label.text == "```gdscript\n\n```", "Redo did not restore the empty code-body line")

	label.visible = false
	var empty_label: MarkdownLabel = MarkdownLabel.new()
	empty_label.size = Vector2(360.0, 180.0)
	empty_label.editable = true
	root.add_child(empty_label)
	empty_label.text = "```gdscript\n```"
	await process_frame
	await process_frame
	var empty_layout: HTMLLayout = empty_label.get_html_layout()
	var empty_plain_text: String = empty_layout.get_plain_text()
	var empty_rects: Array[Rect2] = empty_layout.get_selection_rects(0, empty_plain_text.length())
	_check(empty_plain_text.length() == 1 and empty_rects.size() > 0 and empty_rects[0].size.x > 0.0,
		"An empty code block did not create a hittable caret stop")
	if not empty_rects.is_empty():
		var empty_canvas: Control = _canvas(empty_label)
		var empty_position: Vector2 = empty_canvas.global_position + empty_rects[0].position + empty_rects[0].size * 0.5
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
			"Clicking an empty code block did not place the caret in its body: got %s, expected %d at %s" % [str(empty_label.get_source_selection()), empty_body_start, str(empty_rects[0])])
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
	var empty_code_offset: int = empty_code_layout.get_plain_text().find(" ", empty_code_layout.get_plain_text().find("Code\n") + "Code\n".length())
	var empty_code_rects: Array[Rect2] = empty_code_layout.get_selection_rects(empty_code_offset, empty_code_offset + 1)
	_check(not empty_code_rects.is_empty(), "Empty code body lost its rendered placeholder geometry")
	if not empty_code_rects.is_empty():
		var mapped_line: float = label.get_source_line_at_scroll_offset(empty_code_rects[0].get_center().y, line_count)
		_check(is_equal_approx(mapped_line, float(body_line)),
			"Empty code placeholder mapped to source line %s instead of body line %d" % [str(mapped_line), body_line])
	_canvas(label).grab_focus()
	_key(KEY_BACKSPACE)
	await process_frame
	_check(not label.text.contains("```gdscript"), "Backspace could not remove the visually empty code block")

	if not _failures.is_empty():
		quit(1)
		return
	print("Markdown fenced code editing regression passed")
	quit(0)
