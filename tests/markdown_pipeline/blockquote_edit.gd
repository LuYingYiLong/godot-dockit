extends SceneTree


var _failures: Array[String] = []


func _initialize() -> void:
	_run.call_deferred()


func _check(p_passed: bool, p_message: String) -> void:
	if not p_passed:
		_failures.append(p_message)
		push_error(p_message)


func _run() -> void:
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(640.0, 420.0)
	label.editable = true
	root.add_child(label)
	label.text = "> outer alpha\n> > duplicate\n> > > duplicate\n> > <span>embedded</span>\n"
	await process_frame
	await process_frame

	var nested_start: int = label.text.find("duplicate")
	label.select_source(nested_start + 3, nested_start + 3)
	await process_frame
	var html: String = label.get_rendered_html()
	_check(not html.contains("&gt; "), "Editing a nested quote exposed its hidden source prefixes")

	var deep_start: int = label.text.rfind("duplicate")
	label.select_source(deep_start + 2, deep_start + 2)
	await process_frame
	html = label.get_rendered_html()
	_check(not html.contains("&gt; "), "Editing a deep quote exposed its hidden source prefixes")

	label.select_source(label.text.find("outer") + 2, deep_start + 2)
	await process_frame
	html = label.get_rendered_html()
	_check(not html.contains("&gt; "), "A multi-line selection exposed hidden quote source prefixes")

	label.select_source(nested_start, nested_start + "duplicate".length())
	_check(label.get_selected_text() == "duplicate", "Nested quote selection mapped to the wrong source text")
	label.select_source(deep_start, deep_start + "duplicate".length())
	_check(label.get_selected_text() == "duplicate", "Deep quote selection mapped to the wrong source text")
	var embedded_start: int = label.text.find("embedded")
	label.select_source(embedded_start, embedded_start + "embedded".length())
	_check(label.get_selected_text() == "embedded", "Raw HTML inside a nested quote mapped to the wrong source text")

	label.text = "> first\n>\n> > second\n"
	await process_frame
	await process_frame
	var blank_quote_start: int = label.text.find(">\n")
	label.select_source(blank_quote_start + 1, blank_quote_start + 1)
	await process_frame
	var blank_line: HTMLElement = label.get_html_layout().get_body().query_selector(".dockit-empty-edit-line")
	_check(blank_line != null and blank_line.get_bounding_rect().has_area(), "An empty quote row did not keep its caret line box")
	_check(not label.get_rendered_html().contains("&gt;"), "An empty editable quote row exposed its source prefix")

	if not _failures.is_empty():
		quit(1)
		return
	print("Markdown nested blockquote editing regression passed")
	quit(0)
