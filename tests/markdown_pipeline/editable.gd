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


func _key(p_code: Key, p_unicode: int = 0, p_shift: bool = false) -> void:
	var event: InputEventKey = InputEventKey.new()
	event.pressed = true
	event.keycode = p_code
	event.unicode = p_unicode
	event.shift_pressed = p_shift
	root.push_input(event, true)


func _run() -> void:
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(760.0, 560.0)
	root.add_child(label)
	await process_frame
	_check(not label.editable, "Editing unexpectedly enabled by default")
	label.text = "# Title\n\nParagraph **bold**\n\n| A | B |\n|--|--|\n| X | Y |"
	label.editable = true
	var edits: Array[int] = []
	label.text_edited.connect(func() -> void: edits.append(1))
	label.select_source(2, 7)
	label.insert_text_at_caret("Changed")
	_check(label.text.begins_with("# Changed"), "Source replacement lost the heading marker")
	_check(label.get_rendered_html().contains("Changed"), "Edited source did not update the actual layout DOM")
	_check(label.get_source_selection() == Vector2i(9, 9), "Replacement caret did not use source offsets")
	_check(label.has_undo(), "Edit did not record undo")
	label.undo()
	_check(label.text.begins_with("# Title") and label.get_selected_source_text() == "Title", "Undo did not restore source and selection")
	label.redo()
	_check(label.text.begins_with("# Changed"), "Redo failed")
	label.editable = false
	var unchanged: String = label.text
	label.insert_text_at_caret("blocked")
	label.undo()
	_check(label.text == unchanged and label.has_undo(), "Read mode changed text or discarded history")
	label.editable = true
	label.undo()
	_check(label.text.begins_with("# Title"), "Mode switch lost undo history")
	label.text = "# Hello\r\n\r\nWorld"
	_check(not label.text.contains("\r") and not label.has_undo(), "External text did not normalize or reset history")
	label.select_source(2, 7)
	label.delete_selection()
	_check(label.text.begins_with("# "), "Deleting selected text implicitly removed unselected markup")
	label.text = "# Title **bold** and *italic* ###"
	label.select_source(2, 2)
	var heading_html: String = label.get_rendered_html()
	_check(heading_html.contains("# Title") and not heading_html.contains("**bold**") and not heading_html.contains("*italic*"), "Heading edit revealed unrelated inline markers")
	for caret_offset: int in range(3, label.text.length() - 4):
		label.select_source(caret_offset, caret_offset)
		_check(not label.get_rendered_html().contains("# Title"), "Heading source appeared away from its first character at offset %d" % caret_offset)
	var heading_selection: int = label.text.find("italic") + 3
	label.select_source(heading_selection, heading_selection + 1)
	_check(not label.get_rendered_html().contains("# Title"), "Heading source appeared for a selection away from its first character")
	label.select_source(2, 3)
	_check(label.get_rendered_html().contains("# Title"), "Selecting the first heading character did not reveal its marker")
	label.select_source(0, 1)
	_check(label.get_rendered_html().contains("# Title"), "Selecting the heading marker did not keep it visible")
	label.text = "- First list item\n- Second list item\n\nAfter the list."
	var list_layout: HTMLLayout = label.get_html_layout()
	var list_plain_text: String = list_layout.get_plain_text()
	var first_item_offset: int = list_plain_text.find("First list item")
	var first_item_rects: Array[Rect2] = list_layout.get_selection_rects(first_item_offset, first_item_offset + 1)
	var second_item_offset: int = list_plain_text.find("Second list item")
	var second_item_rects: Array[Rect2] = list_layout.get_selection_rects(second_item_offset, second_item_offset + 1)
	var after_list_offset: int = list_plain_text.find("After the list.")
	var after_list_rects: Array[Rect2] = list_layout.get_selection_rects(after_list_offset, after_list_offset + 1)
	_check(first_item_rects.size() > 0, "Could not locate the first list item before source reveal")
	_check(second_item_rects.size() > 0, "Could not locate the second list item before source reveal")
	_check(after_list_rects.size() > 0, "Could not locate the paragraph after the list before source reveal")
	var first_item_x: float = first_item_rects[0].position.x if first_item_rects.size() > 0 else 0.0
	var first_item_height: float = first_item_rects[0].size.y if first_item_rects.size() > 0 else 0.0
	var second_item_y: float = second_item_rects[0].position.y if second_item_rects.size() > 0 else 0.0
	var after_list_y: float = after_list_rects[0].position.y if after_list_rects.size() > 0 else 0.0
	label.select_source(label.text.find("First list item") + 2, label.text.find("First list item") + 3)
	var first_item_source_html: String = label.get_rendered_html()
	_check(first_item_source_html.contains(">- </span><span class=\"dockit-source-edit\" style=") and first_item_source_html.contains(">First list item"), "Selecting a list item did not reveal its source marker")
	_check(first_item_source_html.contains("<li><p>Second list item</p></li>"), "Revealing one list item expanded another item")
	list_layout = label.get_html_layout()
	list_plain_text = list_layout.get_plain_text()
	first_item_offset = list_plain_text.find("First list item")
	first_item_rects = list_layout.get_selection_rects(first_item_offset, first_item_offset + 1)
	second_item_offset = list_plain_text.find("Second list item")
	second_item_rects = list_layout.get_selection_rects(second_item_offset, second_item_offset + 1)
	after_list_offset = list_plain_text.find("After the list.")
	after_list_rects = list_layout.get_selection_rects(after_list_offset, after_list_offset + 1)
	_check(first_item_rects.size() > 0 and is_equal_approx(first_item_rects[0].position.x, first_item_x), "Revealing a list item shifted its text to the right")
	_check(first_item_rects.size() > 0 and is_equal_approx(first_item_rects[0].size.y, first_item_height), "Revealing a list item's source changed its line height")
	_check(second_item_rects.size() > 0 and is_equal_approx(second_item_rects[0].position.y, second_item_y), "Revealing a list item changed the following row's line height")
	_check(after_list_rects.size() > 0 and is_equal_approx(after_list_rects[0].position.y, after_list_y), "Revealing a list item removed spacing before the following paragraph")
	label.select_source(label.text.find("Second list item") + 2, label.text.find("Second list item") + 3)
	var second_item_source_html: String = label.get_rendered_html()
	_check(second_item_source_html.contains(">- </span><span class=\"dockit-source-edit\" style=") and second_item_source_html.contains(">Second list item"), "List source reveal did not follow the active item")
	_check(second_item_source_html.contains("<li><p>First list item</p></li>"), "Changing the active list item left the previous item in source mode")
	label.text = "- Parent item\n  - Nested item\n- Parent sibling"
	label.select_source(label.text.find("Parent item") + 2, label.text.find("Parent item") + 3)
	var parent_source_html: String = label.get_rendered_html()
	_check(parent_source_html.contains(">- </span><span class=\"dockit-source-edit\" style=") and parent_source_html.contains(">Parent item"), "Selecting a parent list item did not reveal its source")
	_check(parent_source_html.contains("<ul start=\"1\"><li><p>Nested item</p></li></ul>"), "Revealing a parent item changed its nested list to source")
	label.select_source(label.text.find("Nested item") + 2, label.text.find("Nested item") + 3)
	var nested_source_html: String = label.get_rendered_html()
	_check(nested_source_html.contains(">  - </span><span class=\"dockit-source-edit\" style=") and nested_source_html.contains(">Nested item"), "Selecting a nested item did not reveal the nested item's source")
	_check(nested_source_html.contains("<li><p>Parent item</p><ul"), "Editing a nested item unnecessarily revealed its parent source")
	label.text = "# HeadingTarget\n\nOutside paragraph."
	var outside_source: int = label.text.find("Outside") + 3
	label.select_source(outside_source, outside_source)
	var html_layout: HTMLLayout = label.get_html_layout()
	var rendered_text: String = html_layout.get_plain_text()
	var rendered_target: int = rendered_text.find("HeadingTarget") + 7
	var target_rects: Array[Rect2] = html_layout.get_selection_rects(rendered_target, rendered_target + 1)
	_check(not label.get_rendered_html().contains("# HeadingTarget"), "Heading source was already visible before pointer hit testing")
	if target_rects.size() > 0:
		var label_canvas: Control = _canvas(label)
		var mouse_position: Vector2 = label_canvas.global_position + target_rects[0].position + target_rects[0].size * 0.5
		var mouse_down: InputEventMouseButton = InputEventMouseButton.new()
		mouse_down.button_index = MOUSE_BUTTON_LEFT
		mouse_down.pressed = true
		mouse_down.position = mouse_position
		root.push_input(mouse_down, true)
		var pointer_selection: Vector2i = label.get_source_selection()
		var expected_source: int = label.text.find("HeadingTarget") + 7
		_check(pointer_selection.y >= expected_source and pointer_selection.y <= expected_source + 1, "Mouse hit mapped to the wrong heading source position: %s" % pointer_selection)
		_check(not label.get_rendered_html().contains("# HeadingTarget"), "Mouse hit in the middle of a heading revealed its source marker")
		var mouse_up: InputEventMouseButton = InputEventMouseButton.new()
		mouse_up.button_index = MOUSE_BUTTON_LEFT
		mouse_up.position = mouse_position
		root.push_input(mouse_up, true)
	else:
		_check(false, "Could not locate heading text geometry for pointer hit testing")
	label.text = "# Title **bold** and *italic* ###"
	var bold_source: int = label.text.find("bold")
	label.select_source(bold_source + 2, bold_source + 2)
	var bold_html: String = label.get_rendered_html()
	_check(bold_html.contains("**bold**") and not bold_html.contains("*italic*"), "Bold caret revealed markers from unrelated inline syntax")
	var italic_source: int = label.text.find("italic")
	label.select_source(italic_source + 2, italic_source + 2)
	var italic_html: String = label.get_rendered_html()
	_check(italic_html.contains("*italic*") and not italic_html.contains("**bold**"), "Italic caret revealed markers from unrelated inline syntax")
	label.text = "Plain **bold** and *italic*"
	label.select_source(0, 0)
	var plain_html: String = label.get_rendered_html()
	_check(not plain_html.contains("**bold**") and not plain_html.contains("*italic*"), "Moving the caret away left source markers visible")
	label.text = "Plain ~~strike~~, ==mark==, `code`, and [link](https://example.com)"
	var strike_source: int = label.text.find("strike")
	label.select_source(strike_source + 2, strike_source + 2)
	var strike_html: String = label.get_rendered_html()
	_check(strike_html.contains("~~strike~~") and not strike_html.contains("==mark==") and not strike_html.contains("`code`"), "Strikethrough revealed unrelated inline markers")
	var link_source: int = label.text.find("link")
	label.select_source(link_source + 2, link_source + 2)
	var link_html: String = label.get_rendered_html()
	_check(link_html.contains("[link](https://example.com)") and not link_html.contains("~~strike~~"), "Link selection did not reveal only its own source markers")
	label.text = "| Same | Same |\n|--|--|\n| Same | Same |"
	var last: int = label.text.rfind("Same")
	label.select_source(last, last + 4)
	_check(label.get_selected_text() == "Same", "Table source selection was not exact")
	_check(label.get_rendered_html().contains("dockit-source-edit"), "Table did not expand into editable source")
	label.insert_text_at_caret("End")
	_check(label.text.ends_with("End |"), "Repeated table content was edited at the wrong occurrence")
	label.undo()
	_check(label.text.ends_with("Same |"), "Table edit undo failed")
	label.clear_selection()
	label.text = ""
	label.select_source(0, 0)
	label.insert_text_at_caret("中\r\n文")
	_check(label.text == "中\n文", "Empty document insertion or LF normalization failed")
	label.select_source(0, label.text.length())
	_check(label.get_selected_text() == label.text, "Source select all lost newlines")
	label.text = "A"
	label.select_source(1, 1)
	await process_frame
	await process_frame
	_canvas(label).grab_focus()
	_key(KEY_B, 98)
	_key(KEY_C, 99)
	_check(label.text == "Abc", "Keyboard input did not edit source")
	label.undo()
	_check(label.text == "A", "Continuous typing was not one undo transaction")
	label.redo()
	_key(KEY_ENTER)
	_key(KEY_D, 100)
	_check(label.text == "Abc\nd", "Keyboard Enter did not insert a literal newline")
	label.text = "e" + String.chr(0x301)
	label.select_source(label.text.length(), label.text.length())
	_key(KEY_BACKSPACE)
	_check(label.text.is_empty(), "Backspace split a combining grapheme")
	label.undo()
	_check(label.get_source_selection() == Vector2i(2, 2), "Undoing Backspace did not restore the collapsed caret")
	label.text = "a\n\nb\n\nc"
	for n: int in range(12):
		label.select_source(6, 7)
		label.insert_text_at_caret("c" if n % 2 == 0 else "d")
		_check(label.get_rendered_html().contains("a") and label.get_rendered_html().contains("b"), "Incremental middle edit lost a stable prefix")
	label.text = "\n\nFirst\n\nLast"
	label.select_source(0, 0)
	label.insert_text_at_caret("Start")
	_check(label.text.begins_with("Start\n\nFirst"), "Leading blank source lines were not editable")
	label.text = ""
	label.select_source(0, 0)
	_key(KEY_NONE, 0x4e2d)
	_key(KEY_NONE, 0x6587)
	_check(label.text == "中文", "Unicode input was dropped")
	label.undo()
	_check(label.text.is_empty(), "Continuous Unicode typing did not undo together")
	label.text = "# Empty\n\ntext"
	label.select_all()
	label.delete_selection()
	_check(label.text.is_empty(), "Deleting the entire document failed")
	label.undo()
	_check(label.text == "# Empty\n\ntext", "Whole-document undo failed")
	label.append_text("\nTail")
	_check(not label.has_undo(), "External append retained stale history")
	label.parse_html = true
	label.parse_latex = true
	label.parse_mermaid = true
	label.text = "<div>**literal**</div>\n\n$a_b*c$\n\n$$\na_b*c\n$$\n\n~~~mermaid\ngraph LR\nA-->B\n~~~"
	await process_frame
	var html: String = label.get_rendered_html()
	_check(not html.contains("display-formula") and not html.contains("mermaid-"), "Editing started formula or Mermaid rendering")
	_check(html.contains("&lt;div&gt;") and html.contains("**literal**") and html.contains("a_b*c"), "Literal extensions were parsed or dropped")
	_check(label.parse_html and label.parse_latex and label.parse_mermaid, "Mode override overwrote user settings")
	_check(edits.size() >= 10, "User edits did not emit text_edited")
	label.selection_enabled = false
	label.html_interaction_enabled = true
	_check(not label.selection_enabled and label.html_interaction_enabled, "Effective editing behavior overwrote stored inspector properties")
	label.select_source(0, 5)
	_check(label.get_selected_text() == label.text.substr(0, 5), "Editing did not force effective selection")
	label.editable = false
	_check(not label.selection_enabled and label.html_interaction_enabled, "Mode exit did not restore stored behavior settings")
	label.queue_free()
	await process_frame
	print("Markdown editable regression: %d failures" % _failures.size())
	quit(0 if _failures.is_empty() else 1)
