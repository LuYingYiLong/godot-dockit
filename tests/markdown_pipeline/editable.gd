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


func _pointer_position(p_label: MarkdownLabel, p_text: String, p_fraction: float) -> Vector2:
	var layout: HTMLLayout = p_label.get_html_layout()
	var offset: int = layout.get_plain_text().find(p_text)
	if offset < 0:
		return Vector2(-1.0, -1.0)
	var rects: Array[Rect2] = layout.get_selection_rects(offset, offset + 1)
	if rects.is_empty():
		return Vector2(-1.0, -1.0)
	var canvas: Control = _canvas(p_label)
	var rect: Rect2 = rects[0]
	return canvas.global_position + rect.position + Vector2(rect.size.x * p_fraction, rect.size.y * 0.5)


func _push_mouse_button(p_position: Vector2, p_pressed: bool) -> void:
	var event: InputEventMouseButton = InputEventMouseButton.new()
	event.button_index = MOUSE_BUTTON_LEFT
	event.pressed = p_pressed
	event.position = p_position
	event.global_position = p_position
	root.push_input(event, true)


func _push_mouse_motion(p_position: Vector2) -> void:
	var event: InputEventMouseMotion = InputEventMouseMotion.new()
	event.position = p_position
	event.global_position = p_position
	event.relative = Vector2(1.0, 0.0)
	event.button_mask = MOUSE_BUTTON_MASK_LEFT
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
	_check(heading_html.contains("<h1") and not heading_html.contains("# Title") and not heading_html.contains("**bold**") and not heading_html.contains("*italic*"), "Heading edit revealed unrelated inline markers")
	for caret_offset: int in range(3, label.text.length() - 4):
		label.select_source(caret_offset, caret_offset)
		_check(not label.get_rendered_html().contains("# Title"), "Heading source appeared away from its first character at offset %d" % caret_offset)
	var heading_selection: int = label.text.find("italic") + 3
	label.select_source(heading_selection, heading_selection + 1)
	_check(not label.get_rendered_html().contains("# Title"), "Heading source appeared for a selection away from its first character")
	label.select_source(2, 3)
	_check(not label.get_rendered_html().contains("# Title"), "Selecting the first heading character exposed its hidden structural marker")
	label.select_source(0, 1)
	_check(not label.get_rendered_html().contains("# Title"), "Selecting a hidden heading marker expanded the heading to source")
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
	_check(first_item_source_html.contains("<li><p>First list item</p></li>") and not first_item_source_html.contains("dockit-source-edit"), "Selecting a list item did not keep it rendered")
	_check(first_item_source_html.contains("<li><p>First list item</p></li>") and not first_item_source_html.contains("dockit-source-edit"), "Selecting a list item did not keep it rendered")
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
	_check(second_item_source_html.contains("<li><p>Second list item</p></li>") and not second_item_source_html.contains("dockit-source-edit"), "Moving the selection to the second item exposed structural source")
	_check(second_item_source_html.contains("<li><p>First list item</p></li>"), "Changing the active list item left the previous item in source mode")
	label.text = "- Parent item\n  - Nested item\n- Parent sibling"
	label.select_source(label.text.find("Parent item") + 2, label.text.find("Parent item") + 3)
	var parent_source_html: String = label.get_rendered_html()
	_check(parent_source_html.contains("<li><p>Parent item</p><ul") and not parent_source_html.contains("dockit-source-edit"), "Selecting a parent list item did not keep it rendered")
	_check(parent_source_html.contains("<ul start=\"1\"><li><p>Nested item</p></li></ul>"), "Revealing a parent item changed its nested list to source")
	label.select_source(label.text.find("Nested item") + 2, label.text.find("Nested item") + 3)
	var nested_source_html: String = label.get_rendered_html()
	_check(nested_source_html.contains("<li><p>Nested item</p></li>") and not nested_source_html.contains("dockit-source-edit"), "Selecting a nested list item did not keep it rendered")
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
	label.text = "Plain alpha beta gamma"
	await process_frame
	await process_frame
	label.select_source(1, 1)
	var projection_layout: HTMLLayout = label.get_html_layout()
	projection_layout.set_layout_statistics_enabled(true)
	projection_layout.reset_layout_statistics()
	label.select_source(12, 12)
	var projection_stats: Dictionary = projection_layout.get_layout_statistics()
	_check(projection_stats.layout_count == 0 and projection_stats.style_count == 0 and projection_stats.geometry_count == 0,
		"Caret movement with an unchanged Markdown source projection rebuilt layout or geometry")
	_check(label.get_source_selection() == Vector2i(12, 12), "Paint-only caret movement did not update the source selection")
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
	label.text = "Before[^note] after.\n\n[^note]: First line\n    continuation line"
	await process_frame
	await process_frame
	var footnote_reference_start: int = label.text.find("[^note]")
	label.select_source(footnote_reference_start + 3, footnote_reference_start + 3)
	var footnote_reference_html: String = label.get_rendered_html()
	_check(footnote_reference_html.contains("[^note]") and not footnote_reference_html.contains("class=\"dockit-footnote-ref\""), "Editing a footnote reference did not replace the generated number with its source token")
	_check(label.get_html_layout().get_plain_text().contains("[^note]"), "Revealed footnote reference was not part of the editable text map")
	var footnote_definition_start: int = label.text.find("[^note]:")
	label.select_source(footnote_definition_start + 3, footnote_definition_start + 3)
	var footnote_definition_html: String = label.get_rendered_html()
	_check(footnote_definition_html.contains("[^note]: First line\n    continuation line"), "Editing a footnote definition did not reveal its complete source, including continuation indentation")
	_check(label.get_html_layout().get_plain_text().contains("[^note]: First line\n    continuation line"), "Revealed footnote definition source was missing from the text map")
	var continuation_source_start: int = label.text.find("continuation")
	label.select_source(continuation_source_start, continuation_source_start + "continuation".length())
	_check(label.get_selected_text() == "continuation", "Footnote continuation selection did not map to its exact source range")
	label.insert_text_at_caret("updated")
	_check(label.text.contains("    updated line"), "Editing a footnote continuation changed the wrong source range or dropped its indentation")
	_check(label.get_rendered_html().contains("[^note]: First line\n    updated line"), "Edited footnote continuation did not stay in source mode")
	var updated_continuation_source: int = label.text.find("updated")
	label.select_source(0, 0)
	await process_frame
	await process_frame
	var footnote_layout: HTMLLayout = label.get_html_layout()
	var footnote_plain_text: String = footnote_layout.get_plain_text()
	var rendered_continuation_start: int = footnote_plain_text.find("updated line")
	var continuation_rects: Array[Rect2] = footnote_layout.get_selection_rects(rendered_continuation_start, rendered_continuation_start + 1)
	if continuation_rects.size() > 0:
		var footnote_canvas: Control = _canvas(label)
		var continuation_position: Vector2 = footnote_canvas.global_position + continuation_rects[0].position + continuation_rects[0].size * 0.5
		var continuation_mouse_down: InputEventMouseButton = InputEventMouseButton.new()
		continuation_mouse_down.button_index = MOUSE_BUTTON_LEFT
		continuation_mouse_down.pressed = true
		continuation_mouse_down.position = continuation_position
		root.push_input(continuation_mouse_down, true)
		var continuation_selection: Vector2i = label.get_source_selection()
		_check(continuation_selection.y >= updated_continuation_source and continuation_selection.y <= updated_continuation_source + 1, "Rendered footnote continuation hit mapped to the wrong source offset: %s" % continuation_selection)
		var continuation_mouse_up: InputEventMouseButton = InputEventMouseButton.new()
		continuation_mouse_up.button_index = MOUSE_BUTTON_LEFT
		continuation_mouse_up.position = continuation_position
		root.push_input(continuation_mouse_up, true)
	else:
		_check(false, "Could not locate rendered footnote continuation for source hit testing")
	label.size = Vector2(420.0, 560.0)
	label.text = "Reference paragraph[^note].\n\n[^note]: Footnote body."
	await process_frame
	await process_frame
	var navigation_reference_start: int = label.text.find("[^note]")
	var navigation_definition_start: int = label.text.find("[^note]:")
	var navigation_layout: HTMLLayout = label.get_html_layout()
	var navigation_plain_text: String = navigation_layout.get_plain_text()
	var reference_number_offset: int = navigation_plain_text.find("1")
	var reference_number_rects: Array[Rect2] = navigation_layout.get_selection_rects(reference_number_offset, reference_number_offset + 1)
	if reference_number_rects.size() > 0:
		var navigation_canvas: Control = _canvas(label)
		var reference_number_position: Vector2 = navigation_canvas.global_position + reference_number_rects[0].position + reference_number_rects[0].size * 0.5
		var reference_number_mouse_down: InputEventMouseButton = InputEventMouseButton.new()
		reference_number_mouse_down.button_index = MOUSE_BUTTON_LEFT
		reference_number_mouse_down.pressed = true
		reference_number_mouse_down.position = reference_number_position
		root.push_input(reference_number_mouse_down, true)
		var reference_caret: int = label.get_source_selection().y
		_check(reference_caret >= navigation_reference_start and reference_caret <= navigation_reference_start + "[^note]".length(), "Clicking a generated footnote reference mapped outside its source token: %d" % reference_caret)
		_check(label.get_rendered_html().contains("[^note]"), "Clicking a generated footnote reference did not reveal its source token")
		var reference_number_mouse_up: InputEventMouseButton = InputEventMouseButton.new()
		reference_number_mouse_up.button_index = MOUSE_BUTTON_LEFT
		reference_number_mouse_up.position = reference_number_position
		root.push_input(reference_number_mouse_up, true)
	else:
		_check(false, "Could not locate the generated footnote reference for source hit testing")
	label.select_source(0, 0)
	navigation_layout = label.get_html_layout()
	navigation_plain_text = navigation_layout.get_plain_text()
	var footnote_backref_offset: int = navigation_plain_text.rfind("1.")
	var footnote_backref_rects: Array[Rect2] = navigation_layout.get_selection_rects(footnote_backref_offset, footnote_backref_offset + 1)
	if footnote_backref_rects.size() > 0:
		var navigation_canvas: Control = _canvas(label)
		var footnote_backref_position: Vector2 = navigation_canvas.global_position + footnote_backref_rects[0].position + footnote_backref_rects[0].size * 0.5
		var footnote_backref_mouse_down: InputEventMouseButton = InputEventMouseButton.new()
		footnote_backref_mouse_down.button_index = MOUSE_BUTTON_LEFT
		footnote_backref_mouse_down.pressed = true
		footnote_backref_mouse_down.position = footnote_backref_position
		root.push_input(footnote_backref_mouse_down, true)
		var definition_caret: int = label.get_source_selection().y
		_check(definition_caret >= navigation_definition_start and definition_caret <= navigation_definition_start + "[^note]".length(), "Clicking a generated footnote back-reference mapped outside its definition marker: %d" % definition_caret)
		_check(label.get_rendered_html().contains("[^note]: Footnote body."), "Clicking a generated footnote back-reference did not reveal its definition source")
		var footnote_backref_mouse_up: InputEventMouseButton = InputEventMouseButton.new()
		footnote_backref_mouse_up.button_index = MOUSE_BUTTON_LEFT
		footnote_backref_mouse_up.position = footnote_backref_position
		root.push_input(footnote_backref_mouse_up, true)
	else:
		_check(false, "Could not locate the generated footnote back-reference for source hit testing")
	label.select_source(label.text.find("Reference") + 5, label.text.find("Reference") + 5)
	_canvas(label).grab_focus()
	_key(KEY_DOWN)
	var footnote_down_caret: int = label.get_source_selection().y
	_check(footnote_down_caret >= navigation_definition_start and footnote_down_caret <= label.text.length(), "Down navigation from a footnote reference skipped the footnote source range: %d" % footnote_down_caret)
	_key(KEY_UP)
	var footnote_up_caret: int = label.get_source_selection().y
	_check(footnote_up_caret < navigation_definition_start and footnote_up_caret <= navigation_reference_start + "[^note]".length(), "Up navigation from a footnote definition did not return to the preceding paragraph: %d" % footnote_up_caret)
	var linked_image_markup: String = "[![MarkdownLabel icon](uid://babn27hd7j422)](https://markdown.com.cn)"
	label.text = "Before " + linked_image_markup + " after"
	label.select_source(0, 0)
	var normal_image_html: String = label.get_rendered_html()
	_check(normal_image_html.contains("<img") and not normal_image_html.contains(linked_image_markup), "Inline image did not render normally when its source was inactive")
	var image_uri_source: int = label.text.find("uid://babn27hd7j422")
	label.select_source(image_uri_source + 2, image_uri_source + 2)
	var image_source_html: String = label.get_rendered_html()
	_check(image_source_html.contains(linked_image_markup) and not image_source_html.contains("<img"), "Revealing a linked image source left its image rendered or dropped part of its Markdown token")
	_check(label.get_html_layout().get_plain_text().contains(linked_image_markup), "Revealed image source was not mapped as navigable text")
	label.text = "Before\n\n" + linked_image_markup + "\n\nAfter"
	await process_frame
	await process_frame
	var image_start: int = label.text.find(linked_image_markup)
	label.select_source(label.text.find("Before") + 2, label.text.find("Before") + 2)
	_canvas(label).grab_focus()
	_key(KEY_DOWN)
	var image_navigation_caret: int = label.get_source_selection().y
	_check(image_navigation_caret >= image_start and image_navigation_caret <= image_start + linked_image_markup.length(), "Down navigation skipped the inline image source token")
	label.text = "| Same | Same |\n|--|--|\n| Same | Same |"
	var last: int = label.text.rfind("Same")
	label.select_source(last, last + 4)
	_check(label.get_selected_text() == "Same", "Table source selection was not exact")
	_check(label.get_rendered_html().contains("<table") and not label.get_rendered_html().contains("dockit-source-edit"), "Table did not remain structurally rendered during cell editing")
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
	var heading_click_source: String = "# Markdown Preview Lab\n\nEdit the source and watch the preview update. Scroll either pane to follow the matching source block.\n\n## Markdown basics\n\n### Emphasis\n*Italic*, **bold**, ***bold italic***, ~~strikethrough~~, and ==highlight==."
	label.text = heading_click_source
	label.select_source(label.text.length(), label.text.length())
	await process_frame
	var heading_click_position: Vector2 = _pointer_position(label, "own", 0.9)
	_push_mouse_button(heading_click_position, true)
	_push_mouse_button(heading_click_position, false)
	_check(label.get_source_selection() == Vector2i(8, 8),
		"Clicking Markdown o|w did not preserve source boundary 8")
	_key(KEY_DELETE)
	_check(label.text.begins_with("# Markdon Preview Lab"), "Delete at o|w did not remove w")
	label.undo()
	_key(KEY_BACKSPACE)
	_check(label.text.begins_with("# Markdwn Preview Lab"), "Backspace at o|w did not remove o")
	var formatted_context: String = "Intro.\n\n*Italic*, **bold**, ***bold italic***, ~~strikethrough~~, and ==highlight==.\n\nFollowing paragraph stays editable."
	label.text = formatted_context
	var formatted_bold_start: int = formatted_context.find("**bold**")
	await process_frame
	await process_frame
	var bold_click_position: Vector2 = _pointer_position(label, "bold", 0.5)
	_push_mouse_button(bold_click_position, true)
	_push_mouse_button(bold_click_position, false)
	var bold_click_caret: int = label.get_source_selection().y
	_check(bold_click_caret >= formatted_bold_start + 2 and bold_click_caret <= formatted_bold_start + 6,
		"Clicking rendered bold text mapped outside its source content: %d" % bold_click_caret)
	_canvas(label).grab_focus()
	while label.get_source_selection().y > formatted_bold_start:
		var previous_bold_caret: int = label.get_source_selection().y
		_key(KEY_LEFT)
		_check(label.get_source_selection().y == previous_bold_caret - 1,
			"Keyboard navigation into a hidden opener lost its source boundary: %s" % label.get_source_selection())
	_check(label.get_source_selection() == Vector2i(formatted_bold_start, formatted_bold_start),
		"Could not navigate from rendered bold text to its opening source markers: %s" % label.get_source_selection())
	for marker_index: int in range(2):
		_key(KEY_DELETE)
		formatted_context = formatted_context.erase(formatted_bold_start, 1)
		_check(label.text == formatted_context and label.get_source_selection() == Vector2i(formatted_bold_start, formatted_bold_start),
			"Deleting an opening bold marker moved the source caret or changed another character")
		var opening_marker_reference: MarkdownLabel = MarkdownLabel.new()
		opening_marker_reference.size = label.size
		opening_marker_reference.text = formatted_context
		opening_marker_reference.editable = true
		root.add_child(opening_marker_reference)
		opening_marker_reference.select_source(formatted_bold_start, formatted_bold_start)
		await process_frame
		await process_frame
		_check(label.get_rendered_html() == opening_marker_reference.get_rendered_html(),
			"Opening marker deletion left stale inline HTML at source: %s" % formatted_context)
		_check(label.get_html_layout().get_plain_text() == opening_marker_reference.get_html_layout().get_plain_text(),
			"Opening marker deletion left stale displayed text at source: %s" % formatted_context)
		opening_marker_reference.queue_free()
		await process_frame
	for character_index: int in range(4):
		_key(KEY_RIGHT)
		formatted_bold_start += 1
		_check(label.get_source_selection() == Vector2i(formatted_bold_start, formatted_bold_start),
			"Caret navigation through plain bold text lost its source position: %s" % label.get_source_selection())
	for marker_index: int in range(2):
		_key(KEY_DELETE)
		formatted_context = formatted_context.erase(formatted_bold_start, 1)
		_check(label.text == formatted_context and label.get_source_selection() == Vector2i(formatted_bold_start, formatted_bold_start),
			"Deleting a closing bold marker moved the source caret or changed another character")
		var closing_marker_reference: MarkdownLabel = MarkdownLabel.new()
		closing_marker_reference.size = label.size
		closing_marker_reference.text = formatted_context
		closing_marker_reference.editable = true
		root.add_child(closing_marker_reference)
		closing_marker_reference.select_source(formatted_bold_start, formatted_bold_start)
		await process_frame
		await process_frame
		_check(label.get_rendered_html() == closing_marker_reference.get_rendered_html(),
			"Closing marker deletion left stale inline HTML at source: %s" % formatted_context)
		_check(label.get_html_layout().get_plain_text() == closing_marker_reference.get_html_layout().get_plain_text(),
			"Closing marker deletion left stale displayed text at source: %s" % formatted_context)
		closing_marker_reference.queue_free()
		await process_frame
	var following_source_start: int = formatted_context.find("Following")
	var following_click_position: Vector2 = _pointer_position(label, "Following", 0.75)
	_push_mouse_button(following_click_position, true)
	_push_mouse_button(following_click_position, false)
	var expected_following_caret: int = following_source_start + 1
	_check(label.get_source_selection() == Vector2i(expected_following_caret, expected_following_caret),
		"Editing inline markers shifted source hit testing in the following paragraph: %s" % label.get_source_selection())
	_key(KEY_DELETE)
	_check(label.text == formatted_context.erase(expected_following_caret, 1),
		"Editing after inline marker deletion removed a character at the wrong source offset")
	for click_source: String in ["# Heading text", "prefix **bold** tail", "prefix *italic* tail", "- First item\n- Second item"]:
		label.text = click_source
		label.select_source(label.text.length(), label.text.length())
		await process_frame
		var click_word: String = "Heading" if click_source.begins_with("#") else "bold" if click_source.contains("bold") else "italic" if click_source.contains("italic") else "First"
		var click_position: Vector2 = _pointer_position(label, click_word, 0.75)
		_push_mouse_button(click_position, true)
		var pressed_selection: Vector2i = label.get_source_selection()
		var expected_click: int = click_source.find(click_word) + 1
		_check(pressed_selection == Vector2i(expected_click, expected_click),
			"Mouse press hit the wrong source character: %s (%s)" % [pressed_selection, click_source])
		_push_mouse_motion(click_position)
		await process_frame
		_push_mouse_button(click_position, false)
		_check(label.get_source_selection() == pressed_selection,
			"Releasing a stationary click changed the source caret: %s -> %s (%s)" % [pressed_selection, label.get_source_selection(), click_source])
		_key(KEY_DELETE)
		_check(label.text == click_source.erase(pressed_selection.y, 1),
			"Delete after a click removed a different source character (%s)" % click_source)
		label.undo()
		_key(KEY_BACKSPACE)
		_check(label.text == click_source.erase(expected_click - 1, 1),
			"Backspace after restoring a click removed a different source character (%s)" % click_source)
	label.text = "prefix **bold** tail"
	label.select_source(0, 0)
	await process_frame
	var double_click_position: Vector2 = _pointer_position(label, "bold", 0.75)
	var double_click: InputEventMouseButton = InputEventMouseButton.new()
	double_click.button_index = MOUSE_BUTTON_LEFT
	double_click.pressed = true
	double_click.double_click = true
	double_click.position = double_click_position
	double_click.global_position = double_click_position
	root.push_input(double_click, true)
	var double_click_selection: Vector2i = label.get_source_selection()
	await process_frame
	_push_mouse_button(double_click_position, false)
	_check(label.get_source_selection() == double_click_selection,
		"Releasing a double click changed the selected source word")
	label.text = "Plain **bold** tail"
	var bold_end: int = label.text.find("bold") + "bold".length()
	label.select_source(bold_end, bold_end)
	_canvas(label).grab_focus()
	_key(KEY_RIGHT)
	_check(label.get_source_selection() == Vector2i(bold_end + 1, bold_end + 1),
		"Right navigation did not advance to the first closing-marker character: %s" % label.get_source_selection())
	_check(label.get_rendered_html().contains("**bold**"), "Entering a hidden closing marker did not reveal its complete source token")
	_key(KEY_RIGHT)
	_check(label.get_source_selection() == Vector2i(bold_end + 2, bold_end + 2),
		"Right navigation did not advance character by character through a revealed marker")
	_key(KEY_LEFT)
	_check(label.get_source_selection() == Vector2i(bold_end + 1, bold_end + 1),
		"Left navigation did not return to the preceding Markdown marker boundary")
	var horizontal_navigation_text: String = "## Heading\n\nplain **bold** and *italic* word\n\n- item\n- next\n\n**both**"
	label.text = horizontal_navigation_text
	await process_frame
	await process_frame
	_canvas(label).grab_focus()
	for source_caret: int in range(horizontal_navigation_text.length()):
		label.select_source(source_caret, source_caret)
		_key(KEY_RIGHT)
		var after_one_right: int = label.get_source_selection().y
		_key(KEY_RIGHT)
		var after_two_right: int = label.get_source_selection().y
		_check(after_one_right == source_caret + 1,
			"Right navigation did not advance exactly one source character at %d: %d" % [source_caret, after_one_right])
		_check(after_two_right == mini(source_caret + 2, horizontal_navigation_text.length()),
			"Repeated right navigation skipped or reversed a source character at %d: %d" % [source_caret, after_two_right])
		label.select_source(after_two_right, after_two_right)
		_key(KEY_LEFT)
		_check(label.get_source_selection().y == maxi(0, after_two_right - 1),
			"Left navigation did not advance exactly one source character at %d" % after_two_right)
	label.text = "Abc"
	label.select_source(3, 3)
	_canvas(label).grab_focus()
	_key(KEY_ENTER)
	_key(KEY_D, 100)
	_check(label.text == "Abc\n\nd", "Keyboard Enter did not create a new paragraph before typing")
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
	label.size = Vector2(420.0, 560.0)
	label.text = "abcdefghij\n\nxy\n\nabcdefghij"
	await process_frame
	await process_frame
	var short_line_start: int = label.text.find("xy")
	var final_line_start: int = label.text.rfind("abcdefghij")
	label.select_source(8, 8)
	_canvas(label).grab_focus()
	_key(KEY_DOWN)
	var short_line_caret: int = label.get_source_selection().y
	_check(short_line_caret >= short_line_start and short_line_caret <= short_line_start + 2,
		"Down did not move to the nearest caret stop in the next visual line")
	_key(KEY_DOWN)
	var final_line_caret: int = label.get_source_selection().y
	_check(abs(final_line_caret - (final_line_start + 8)) <= 1,
		"Vertical movement did not preserve its preferred X across a short line")
	label.size = Vector2(160.0, 560.0)
	label.text = "A long paragraph that wraps across several visual lines and should keep the caret aligned when moving vertically."
	await process_frame
	await process_frame
	label.select_source(14, 14)
	var wrapped_line_caret_before: int = label.get_source_selection().y
	_key(KEY_DOWN)
	var wrapped_line_caret_after: int = label.get_source_selection().y
	_check(wrapped_line_caret_after > wrapped_line_caret_before,
		"Down did not advance to the next wrapped visual line")
	label.size = Vector2(420.0, 560.0)
	var list_navigation_text: String = "### Lists\n- First item\n- Second item\n  - Nested item\n- [x] A completed task\n- [ ] A task to do\n\n1. First step\n2. Second step\n  1. Nested step"
	var list_navigation_items: Array[String] = [
		"First item",
		"Second item",
		"Nested item",
		"A completed task",
		"A task to do",
		"First step",
		"Second step",
		"Nested step",
	]
	var list_navigation_offsets: Array[int] = []
	for list_item: String in list_navigation_items:
		list_navigation_offsets.append(list_navigation_text.find(list_item))
	label.text = list_navigation_text
	await process_frame
	await process_frame
	var list_heading_start: int = list_navigation_text.find("Lists")
	label.select_source(list_heading_start + 2, list_heading_start + 2)
	_canvas(label).grab_focus()
	_key(KEY_DOWN)
	var first_item_caret: int = label.get_source_selection().y
	_check(first_item_caret >= list_navigation_offsets[0] and
		first_item_caret <= list_navigation_offsets[0] + list_navigation_items[0].length(),
		"Moving down from a heading into a list landed on its marker instead of its text")
	_key(KEY_UP)
	var list_heading_caret: int = label.get_source_selection().y
	_check(list_heading_caret >= list_heading_start and list_heading_caret <= list_heading_start + "Lists".length(),
		"Moving up from the first list item did not return to the heading")
	label.select_source(list_navigation_offsets[0] + 3, list_navigation_offsets[0] + 3)
	_canvas(label).grab_focus()
	for list_index: int in range(list_navigation_items.size()):
		var list_caret: int = label.get_source_selection().y
		var list_start: int = list_navigation_offsets[list_index]
		_check(list_caret >= list_start and list_caret <= list_start + list_navigation_items[list_index].length(),
			"List Down navigation missed %s at source offset %d" % [list_navigation_items[list_index], list_caret])
		if list_index + 1 < list_navigation_items.size():
			_key(KEY_DOWN)
	for list_index: int in range(list_navigation_items.size() - 1, 0, -1):
		_key(KEY_UP)
		var list_caret: int = label.get_source_selection().y
		var previous_start: int = list_navigation_offsets[list_index - 1]
		_check(list_caret >= previous_start and list_caret <= previous_start + list_navigation_items[list_index - 1].length(),
			"List Up navigation missed %s at source offset %d" % [list_navigation_items[list_index - 1], list_caret])
	var first_item_end: int = list_navigation_offsets[0] + list_navigation_items[0].length()
	label.select_source(first_item_end, first_item_end)
	_canvas(label).grab_focus()
	_key(KEY_DOWN)
	var second_item_caret: int = label.get_source_selection().y
	_check(second_item_caret >= list_navigation_offsets[1] and
		second_item_caret <= list_navigation_offsets[1] + list_navigation_items[1].length(),
		"Moving down from a list item's end landed outside the next item")
	_key(KEY_UP)
	_check(label.get_source_selection().y == first_item_end,
		"Moving back up did not restore the list item's end boundary")
	label.text = "alpha beta gamma delta"
	await process_frame
	await process_frame
	label.select_source(0, 0)
	var drag_layout: HTMLLayout = label.get_html_layout()
	var drag_plain_text: String = drag_layout.get_plain_text()
	var drag_first_rects: Array[Rect2] = drag_layout.get_selection_rects(drag_plain_text.find("alpha"), drag_plain_text.find("alpha") + 1)
	var drag_gamma_rects: Array[Rect2] = drag_layout.get_selection_rects(drag_plain_text.find("gamma"), drag_plain_text.find("gamma") + 1)
	var drag_delta_start: int = label.text.find("delta")
	var drag_delta_rects: Array[Rect2] = drag_layout.get_selection_rects(drag_plain_text.find("delta"), drag_plain_text.find("delta") + 1)
	if drag_first_rects.size() > 0 and drag_gamma_rects.size() > 0 and drag_delta_rects.size() > 0:
		var drag_canvas: Control = _canvas(label)
		var drag_start_position: Vector2 = drag_canvas.global_position + drag_first_rects[0].position + drag_first_rects[0].size * 0.5
		var drag_gamma_position: Vector2 = drag_canvas.global_position + drag_gamma_rects[0].position + Vector2(0.1, drag_gamma_rects[0].size.y * 0.5)
		var drag_delta_position: Vector2 = drag_canvas.global_position + drag_delta_rects[0].position + Vector2(0.1, drag_delta_rects[0].size.y * 0.5)
		var drag_down: InputEventMouseButton = InputEventMouseButton.new()
		drag_down.button_index = MOUSE_BUTTON_LEFT
		drag_down.pressed = true
		drag_down.position = drag_start_position
		drag_down.global_position = drag_start_position
		root.push_input(drag_down, true)
		var caret_after_press: int = label.get_source_selection().y
		var first_drag_motion: InputEventMouseMotion = InputEventMouseMotion.new()
		first_drag_motion.position = drag_gamma_position
		first_drag_motion.global_position = drag_gamma_position
		first_drag_motion.relative = Vector2(1.0, 0.0)
		first_drag_motion.button_mask = MOUSE_BUTTON_MASK_LEFT
		root.push_input(first_drag_motion, true)
		var final_drag_motion: InputEventMouseMotion = InputEventMouseMotion.new()
		final_drag_motion.position = drag_delta_position
		final_drag_motion.global_position = drag_delta_position
		final_drag_motion.relative = Vector2(1.0, 0.0)
		final_drag_motion.button_mask = MOUSE_BUTTON_MASK_LEFT
		root.push_input(final_drag_motion, true)
		_check(label.get_source_selection().y == caret_after_press, "Drag selection was processed before the next frame")
		await process_frame
		var coalesced_caret: int = label.get_source_selection().y
		_check(coalesced_caret >= drag_delta_start and coalesced_caret <= drag_delta_start + 1,
			"Frame-coalesced drag did not keep the latest pointer position: %d" % coalesced_caret)
		var drag_up: InputEventMouseButton = InputEventMouseButton.new()
		drag_up.button_index = MOUSE_BUTTON_LEFT
		drag_up.position = drag_delta_position
		drag_up.global_position = drag_delta_position
		root.push_input(drag_up, true)
	else:
		_check(false, "Could not locate text geometry for drag coalescing")
	label.text = "Plain **bold** and *italic*"
	await process_frame
	await process_frame
	var bold_source_start: int = label.text.find("bold")
	label.select_source(0, 0)
	await process_frame
	var bold_drag_start: Vector2 = _pointer_position(label, "P", 0.25)
	_push_mouse_button(bold_drag_start, true)
	var bold_drag_end: Vector2 = _pointer_position(label, "d", 0.75)
	_push_mouse_motion(bold_drag_end)
	await process_frame
	_check(label.get_source_selection() == Vector2i(0, bold_source_start + 4),
		"Forward drag over formatted text crossed its hidden closing marker: %s" % label.get_source_selection())
	_push_mouse_button(bold_drag_end, false)
	var and_source_start: int = label.text.find("and")
	label.select_source(and_source_start, and_source_start)
	var reverse_drag_start: Vector2 = _pointer_position(label, "and", 0.25)
	_push_mouse_button(reverse_drag_start, true)
	var reverse_drag_end: Vector2 = _pointer_position(label, "b", 0.25)
	_push_mouse_motion(reverse_drag_end)
	await process_frame
	_check(label.get_source_selection().y == bold_source_start,
		"Reverse drag over formatted text did not stop after its hidden opening marker: %s" % label.get_source_selection())
	_push_mouse_button(reverse_drag_end, false)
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
	var edit_api_label: MarkdownLabel = MarkdownLabel.new()
	edit_api_label.size = Vector2(480.0, 320.0)
	edit_api_label.text = "abcdef"
	edit_api_label.editable = true
	root.add_child(edit_api_label)
	await process_frame
	var committed_changes: Array[Dictionary] = []
	var caret_notifications: Array[int] = []
	var selection_notifications: Array[Vector2i] = []
	edit_api_label.edit_committed.connect(func(change: MarkdownEditChange) -> void: committed_changes.append(change.get_data()))
	edit_api_label.caret_changed.connect(func(offset: int) -> void: caret_notifications.append(offset))
	edit_api_label.selection_changed.connect(func(anchor: int, caret: int) -> void: selection_notifications.append(Vector2i(anchor, caret)))
	edit_api_label.select_source(2, 4)
	_check(edit_api_label.get_source_selection() == Vector2i(2, 4), "Editing API selection did not preserve direction")
	_check(caret_notifications.size() > 0 and selection_notifications.size() > 0, "Caret or selection change signals were not emitted")
	var revision_before: int = edit_api_label.get_edit_revision()
	_check(edit_api_label.replace_source_range(2, 3, "X") == OK, "Source range replacement did not succeed")
	_check(edit_api_label.text == "abXdef" and edit_api_label.get_edit_revision() > revision_before, "Source range replacement did not update text and revision")
	_check(committed_changes.size() == 1 and committed_changes[0]["source"] == "api", "Single edit did not publish an API commit record")
	_check(committed_changes.size() == 1 and committed_changes[0]["operations"].size() == 1, "Commit record did not include its operation")
	edit_api_label.undo()
	_check(edit_api_label.text == "abcdef", "Source range replacement did not undo")
	edit_api_label.redo()
	_check(edit_api_label.text == "abXdef", "Source range replacement did not redo")
	committed_changes.clear()
	edit_api_label.begin_edit_action()
	_check(edit_api_label.replace_source_range(1, 2, "B") == OK, "First grouped source replacement failed")
	_check(edit_api_label.replace_source_range(4, 5, "E") == OK, "Second grouped source replacement failed")
	edit_api_label.end_edit_action()
	_check(edit_api_label.text == "aBXdEf", "Grouped edit produced an unexpected source string")
	_check(committed_changes.size() == 1 and committed_changes[0]["source"] == "action", "Grouped edit did not emit exactly one aggregate commit")
	_check(committed_changes.size() == 1 and committed_changes[0]["operations"].size() == 2, "Grouped commit did not preserve its individual operations")
	edit_api_label.undo()
	_check(edit_api_label.text == "abXdef", "Grouped edits were not combined into one undo step")
	edit_api_label.set_caret_source_offset(3)
	edit_api_label.ensure_caret_visible()
	_check(edit_api_label.get_caret_source_offset() == 3 and edit_api_label.get_caret_rect().size.y > 0.0, "Caret offset or geometry API returned an invalid result")
	_check(not edit_api_label.is_composing(), "IME composition state was unexpectedly active")
	edit_api_label.queue_free()
	var probe_script: Script = load("res://edit_api_probe.gd") as Script
	var probe: MarkdownLabel = probe_script.new() as MarkdownLabel
	probe.size = Vector2(480.0, 320.0)
	probe.text = "start"
	probe.editable = true
	root.add_child(probe)
	await process_frame
	_check(probe.replace_source_range(0, 5, "blocked") == ERR_SKIP and probe.text == "start", "Edit filter failed to cancel a request")
	_check(probe.replace_source_range(0, 5, "rewrite") == OK and probe.text == "accepted", "Edit filter failed to rewrite replacement text")
	probe.set_caret_source_offset(probe.text.length())
	_check(probe.execute_named_edit_command(&"insert_custom", {"text": "!"}) == OK and probe.text == "accepted!", "Custom named edit command callback failed")
	_check(probe.execute_named_edit_command(&"not_a_command") == ERR_UNAVAILABLE, "Unknown named command did not report ERR_UNAVAILABLE")
	probe.queue_free()
	await process_frame
	print("Markdown editable regression: %d failures" % _failures.size())
	quit(0 if _failures.is_empty() else 1)
