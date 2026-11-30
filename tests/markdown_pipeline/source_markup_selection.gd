extends SceneTree


var _failures: Array[String]


func _initialize() -> void:
	_run.call_deferred()


func _check(p_passed: bool, p_message: String) -> void:
	if not p_passed:
		_failures.append(p_message)
		push_error(p_message)


func _find_canvas(p_node: Node) -> Control:
	if p_node.get_class() == "MarkdownLabelCanvas":
		return p_node as Control
	for child: Node in p_node.get_children(true):
		var found: Control = _find_canvas(child)
		if found != null:
			return found
	return null


func _button(p_canvas: Control, p_position: Vector2, p_pressed: bool) -> void:
	var event: InputEventMouseButton = InputEventMouseButton.new()
	event.button_index = MOUSE_BUTTON_LEFT
	event.position = p_canvas.get_global_transform_with_canvas() * p_position
	event.global_position = event.position
	event.pressed = p_pressed
	get_root().push_input(event, true)


func _move(p_canvas: Control, p_position: Vector2) -> void:
	var event: InputEventMouseMotion = InputEventMouseMotion.new()
	event.position = p_canvas.get_global_transform_with_canvas() * p_position
	event.global_position = event.position
	event.button_mask = MOUSE_BUTTON_MASK_LEFT
	get_root().push_input(event, true)


func _point(p_layout: HTMLLayout, p_text: String, p_character: int = 0) -> Vector2:
	var offset: int = p_layout.get_plain_text().find(p_text) + p_character
	var rects: Array[Rect2] = p_layout.get_selection_rects(offset, offset + 1)
	assert(not rects.is_empty())
	return rects[0].get_center()


func _run() -> void:
	get_root().size = Vector2i(800, 900)
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(780.0, 880.0)
	label.source_markup_selection_enabled = true
	label.drag_and_drop_selection_enabled = false
	get_root().add_child(label)
	label.text = "# Markdown Preview Lab\n\nEdit the source and watch the preview update.\n\n## Markdown basics\n\n### Emphasis\n\nBody after headings"
	await process_frame
	await process_frame
	var canvas: Control = _find_canvas(label)
	var layout: HTMLLayout = label.get_html_layout()
	var body: Vector2 = _point(layout, "Edit the source")
	var first: Vector2 = _point(layout, "Markdown Preview", 1)
	var second: Vector2 = _point(layout, "Markdown basics", 5)
	var third: Vector2 = _point(layout, "Emphasis", 5)
	var end: Vector2 = third + Vector2(250.0, 0.0)
	_button(canvas, body, true)
	_move(canvas, second)
	_check(label.get_selected_text().contains("## "), "Body-to-heading selection omitted the inserted prefix")
	_move(canvas, end)
	_check(label.get_selected_text().contains("## Markdown basics") and label.get_selected_text().contains("### Emphasis"), "Crossing multiple headings lost a prefix")
	_button(canvas, end, false)
	label.clear_selection()
	_button(canvas, first, true)
	_move(canvas, end)
	_check(label.get_selected_text().contains("## Markdown basics") and label.get_selected_text().contains("### Emphasis"), "Heading-to-heading selection lost later prefixes")
	_button(canvas, end, false)
	label.clear_selection()
	_button(canvas, third, true)
	_move(canvas, body)
	_check(label.get_selected_text().contains("## Markdown basics") and label.get_selected_text().contains("### "), "Upward selection omitted heading prefixes")
	_button(canvas, body, false)
	label.clear_selection()
	label.select_all()
	_check(label.get_selected_text().contains("## Markdown basics") and label.get_selected_text().contains("### Emphasis"), "Select all omitted crossed heading prefixes")
	label.clear_selection()
	# 从标题中部跨到正文时，未选中首字符的标题应保持普通绘制
	var title_middle: Vector2 = _point(layout, "Markdown Preview Lab", 5)
	_button(canvas, title_middle, true)
	_move(canvas, body)
	if DisplayServer.get_name() != "headless":
		await process_frame
		await RenderingServer.frame_post_draw
		var heading_area: Rect2i = Rect2i(0, 0, 780, int(body.y))
		var enabled_image: Image = get_root().get_texture().get_image().get_region(heading_area)
		label.source_markup_selection_enabled = false
		await process_frame
		await RenderingServer.frame_post_draw
		var disabled_image: Image = get_root().get_texture().get_image().get_region(heading_area)
		_check(enabled_image.get_data() == disabled_image.get_data(), "Selecting a heading suffix and following body revealed an unselected prefix")
		label.source_markup_selection_enabled = true
	_button(canvas, body, false)
	label.clear_selection()
	label.text = "# Markdown Preview Lab"
	await process_frame
	await process_frame
	layout = label.get_html_layout()
	var title_end: Vector2 = _point(layout, "Markdown Preview Lab", 19)
	var title_start: Vector2 = _point(layout, "Markdown Preview Lab")
	_button(canvas, title_end, true)
	_move(canvas, title_start)
	_move(canvas, Vector2(0.0, title_start.y))
	_check(label.get_selected_text().begins_with("# "), "Single-line reverse selection could not reach the revealed prefix")
	_move(canvas, Vector2(-8.0, title_start.y))
	_check(label.get_selected_text().begins_with("# "), "Dragging beyond the source line lost its prefix selection")
	_button(canvas, Vector2(0.0, title_start.y), false)
	print("Markdown source selection regression: %d failures" % _failures.size())
	label.queue_free()
	await process_frame
	quit(0 if _failures.is_empty() else 1)
