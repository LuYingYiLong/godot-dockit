extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(600.0, 500.0)
	label.parse_html = true
	var theme: Theme = Theme.new()
	var outer: StyleBoxFlat = StyleBoxFlat.new()
	outer.bg_color = Color.BLUE
	outer.content_margin_left = 20.0
	outer.content_margin_top = 20.0
	outer.content_margin_bottom = 20.0
	var nested: StyleBoxFlat = outer.duplicate()
	nested.bg_color = Color.MAGENTA
	theme.set_stylebox("blockquote_panel", "MarkdownLabel", outer)
	theme.set_stylebox("blockquote_nested", "MarkdownLabel", nested)
	label.theme = theme
	label.text = "> outer\n>\n> > nested\n> >\n> > > deep\n"
	root.add_child(label)
	for state: int in range(3):
		label.editable = state == 1
		if state == 2:
			nested.bg_color = Color.GREEN
		await process_frame
		await process_frame
		await RenderingServer.frame_post_draw
		print("HTML_", state, "=", label.get_rendered_html())
		var layout: HTMLLayout = label.get_html_layout()
		for quote: HTMLElement in layout.get_body().query_selector_all("blockquote"):
			var rect: Rect2 = quote.get_bounding_rect()
			print("QUOTE_", state, "=", rect, " CSS=", layout.get_computed_style_property(quote, "background-color"), " PIXEL=", root.get_texture().get_image().get_pixelv(Vector2i(rect.position + Vector2(5.0, 5.0))))
		root.get_texture().get_image().save_png("res://quote_paint_%d.png" % state)
	quit()
