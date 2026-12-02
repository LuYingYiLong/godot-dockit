extends SceneTree


var _failures: Array[String] = []


func _initialize() -> void:
	_run.call_deferred()


func _check(p_passed: bool, p_message: String) -> void:
	if not p_passed:
		_failures.append(p_message)
		push_error(p_message)


func _near_color(p_actual: Color, p_expected: Color) -> bool:
	return absf(p_actual.r - p_expected.r) < 0.08 and absf(p_actual.g - p_expected.g) < 0.08 and \
		absf(p_actual.b - p_expected.b) < 0.08


func _run() -> void:
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(600.0, 360.0)
	var theme: Theme = Theme.new()
	var outer: StyleBoxFlat = StyleBoxFlat.new()
	outer.bg_color = Color(0.05, 0.2, 0.85, 1.0)
	outer.set_content_margin_all(14.0)
	var nested: StyleBoxFlat = StyleBoxFlat.new()
	nested.bg_color = Color(0.85, 0.1, 0.55, 1.0)
	nested.set_content_margin_all(14.0)
	theme.set_stylebox("blockquote_panel", "MarkdownLabel", outer)
	theme.set_stylebox("blockquote_nested", "MarkdownLabel", nested)
	label.theme = theme
	label.text = "> outer\n> > nested\n> > > deep\n"
	root.add_child(label)
	await process_frame
	await process_frame
	await RenderingServer.frame_post_draw

	var layout: HTMLLayout = label.get_html_layout()
	var quotes: Array[HTMLElement] = layout.get_body().query_selector_all("blockquote")
	_check(quotes.size() == 3, "The nested quote sample did not produce three nested DOM elements")
	var image: Image = root.get_texture().get_image()
	for index: int in range(quotes.size()):
		var rect: Rect2 = quotes[index].get_bounding_rect()
		var point: Vector2i = Vector2i(rect.position + Vector2(16.0, 16.0))
		var expected: Color = outer.bg_color if index == 0 else nested.bg_color
		_check(_near_color(image.get_pixelv(point), expected),
			"Nested blockquote StyleBox fill was missing at depth %d: %s" % [index + 1, str(image.get_pixelv(point))])

	if not _failures.is_empty():
		quit(1)
		return
	print("Markdown nested blockquote paint regression passed")
	quit(0)
