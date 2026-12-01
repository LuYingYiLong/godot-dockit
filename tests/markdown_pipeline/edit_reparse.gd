extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var source: String = load("res://addons/dockit/examples/markdown_example/markdown_example.gd").get_script_constant_map()["DEFAULT_MARKDOWN"]
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(600.0, 600.0)
	root.add_child(label)
	label.text = source
	label.editable = true
	await process_frame
	var start: int = source.find("**bold**")
	for offset: int in [start + 7, start + 6, start + 1, start]:
		label.select_source(offset, offset + 1)
		label.delete_selection()
		source = source.erase(offset, 1)
		if label.text != source:
			push_error("Deleting bold markers changed an unexpected source range")
			quit(1)
			return
	var fresh: MarkdownLabel = MarkdownLabel.new()
	fresh.size = label.size
	root.add_child(fresh)
	fresh.text = source
	fresh.editable = true
	await process_frame
	var points: Array[int] = []
	for i: int in source.length():
		if i == 0 or source[i - 1] == "\n" or (i >= start - 10 and i < start + 80):
			points.append(i)
	for point: int in points:
		label.select_source(point, point)
		fresh.select_source(point, point)
		if label.get_rendered_html() != fresh.get_rendered_html():
			push_error("Incremental edit projection differs from a fresh document at source %d: %s" % [point, source.substr(point, 50)])
			quit(1)
			return
		var layout: HTMLLayout = label.get_html_layout()
		var reference_layout: HTMLLayout = fresh.get_html_layout()
		if layout.get_plain_text() != reference_layout.get_plain_text():
			push_error("Incremental edit rendered text differs from a fresh document at source %d" % point)
			quit(1)
			return
		if layout.get_selection_rects(0, layout.get_plain_text().length()) != reference_layout.get_selection_rects(0, reference_layout.get_plain_text().length()):
			push_error("Incremental edit text geometry differs from a fresh document at source %d" % point)
			quit(1)
			return
	print("Markdown edit reparse regression: 0 failures")
	label.queue_free()
	fresh.queue_free()
	await process_frame
	quit()
