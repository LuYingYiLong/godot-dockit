extends SceneTree


var _failures: Array[String]
var _label: MarkdownLabel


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


func _enter(p_soft: bool = false) -> void:
	var event: InputEventKey = InputEventKey.new()
	event.pressed = true
	event.keycode = KEY_ENTER
	event.shift_pressed = p_soft
	root.push_input(event, true)


func _case(p_before: String, p_after: String, p_soft: bool = false) -> void:
	var before_caret: int = p_before.find("¦")
	var after_caret: int = p_after.find("¦")
	var original: String = p_before.replace("¦", "")
	var expected: String = p_after.replace("¦", "")
	_label.text = original
	await process_frame
	_label.select_source(before_caret, before_caret)
	_canvas(_label).grab_focus()
	_enter(p_soft)
	await process_frame
	_check(_label.text == expected, "Enter source: " + p_before.c_escape() + " -> " + _label.text.c_escape() + "; expected " + expected.c_escape())
	_check(_label.get_caret_source_offset() == after_caret, "Enter caret: " + p_before.c_escape() + " -> " + str(_label.get_source_selection()))
	_check(_label.get_caret_rect().size.y > 0.0, "New insertion point has no caret geometry: " + p_before.c_escape())
	_label.undo()
	_check(_label.text == original and _label.get_caret_source_offset() == before_caret, "Undo did not restore source and caret: " + p_before.c_escape())
	_label.redo()
	_check(_label.text == expected and _label.get_caret_source_offset() == after_caret, "Redo did not restore source and caret: " + p_before.c_escape())
	_label.insert_text_at_caret("X")
	_check(_label.text == expected.insert(after_caret, "X"), "Typing did not use the new insertion point: " + p_before.c_escape())


func _run() -> void:
	_label = MarkdownLabel.new()
	_label.size = Vector2(720.0, 520.0)
	_label.editable = true
	root.add_child(_label)
	await _case("# ¦Heading", "¦\n\n# Heading")
	_check(_label.get_rendered_html().contains("<h1"), "Prepending a paragraph removed the heading")
	await _case("# Head¦ing", "# Head\n\n¦ing")
	await _case("# Heading¦", "# Heading\n¦")
	await _case("# ¦Heading", "¦\n\n# Heading", true)
	await _case("# Head¦ing", "# Head\n\n¦ing", true)
	await _case("# ¦", "¦")
	await _case("# Head¦ing ###", "# Head ###\n\n¦ing")
	await _case("¦Heading\n=======", "¦\n\nHeading\n=======")
	await _case("Head¦ing\n=======", "# Head\n\n¦ing")
	await _case("Heading¦\n=======", "Heading\n=======\n¦")
	await _case("Before\n\n## ¦标题\n\nAfter", "Before\n\n¦\n\n## 标题\n\nAfter")
	await _case("- ¦First\n  - Child", "- ¦\n- First\n  - Child")
	await _case("1. ¦First", "1. ¦\n1. First")
	await _case("- [x] ¦Done", "- [ ] ¦\n- [x] Done")
	await _case("- Fi¦rst", "- Fi\n- ¦rst")
	await _case("1. First¦", "1. First\n2. ¦")
	await _case("- ¦", "¦")
	await _case("  - ¦", "- ¦")
	await _case("> ¦Quote", "> ¦\n> Quote")
	await _case("> > Qu¦ote", "> > Qu\n> > ¦ote")
	await _case("> > ¦", "> ¦")
	await _case("> ¦", "¦")
	await _case("**bo¦ld**", "**bo**\n\n**¦ld**")
	await _case("**¦bold**", "\n\n¦**bold**")
	await _case("**bold¦**", "**bold**\n\n¦")
	await _case("# **¦Heading**", "¦\n\n# **Heading**")
	await _case("***bo¦ld***", "***bo***\n\n***¦ld***")
	await _case("[li¦nk](https://example.com)", "[li](https://example.com)\n\n[¦nk](https://example.com)")
	await _case("- **bo¦ld**", "- **bo**\n- **¦ld**")
	await _case("Plain¦", "Plain  \n¦", true)
	await _case("- First¦", "- First  \n  ¦", true)
	await _case("> Quote¦", "> Quote  \n> ¦", true)
	await _case("```\nvalue¦\n```", "```\nvalue\n¦\n```")
	await _case("```\n¦```", "```\n\n¦\n```")
	await _case("```\n  value¦\n```", "```\n  value\n  ¦\n```", true)
	await _case("[^note]: Text¦", "[^note]: Text\n    ¦")
	await _case("[^note]: Text\n    ¦", "[^note]: Text\n\n¦")
	await _case("![icon](icon.png)¦", "![icon](icon.png)\n\n¦")
	await _case("---¦", "---\n\n¦")
	await _case("| A¦B |\n| --- |\n| C |", "| A<br />¦B |\n| --- |\n| C |", true)
	_check(_label.get_rendered_html().contains("<br>"), "Table soft break did not render as a line break")
	_label.text = "# Heading"
	await process_frame
	_label.select_source(2, 6)
	_enter()
	_check(_label.text == "\n\n# ing" and _label.get_caret_source_offset() == 0, "Selected heading prefix was not deleted before structural Enter")
	_label.undo()
	_check(_label.text == "# Heading" and _label.get_source_selection() == Vector2i(2, 6), "Selection replacement was not a single undo transaction")
	_label.text = "# Heading"
	await process_frame
	_label.select_source(2, 2)
	_label.set_active_block_source_editing(true)
	_enter()
	_check(_label.text == "# \nHeading", "Explicit source editing did not retain literal newline behavior")
	_label.text = "First paragraph.\n\nMiddle paragraph.\n\nLast paragraph."
	await process_frame
	await process_frame
	var html_layout: HTMLLayout = _label.get_html_layout()
	html_layout.set_layout_statistics_enabled(true)
	html_layout.reset_layout_statistics()
	_label.text = "First paragraph.\n\nChanged paragraph.\n\nLast paragraph."
	await process_frame
	await process_frame
	var map_statistics: Dictionary = html_layout.get_layout_statistics()
	if OS.get_environment("DOCKIT_HTML_LAYOUT_REFERENCE") == "1":
		_check(map_statistics.markdown_source_map_fallback_count > 0, "Reference mode did not use the complete source map path")
	else:
		_check(map_statistics.markdown_source_map_reuse_count > 0, "Editing a middle paragraph rebuilt the complete source map")
	var last_paragraph_offset: int = _label.text.find("Last")
	_label.select_source(last_paragraph_offset, last_paragraph_offset + 4)
	_check(_label.get_selected_text() == "Last", "Reused source map no longer maps the unchanged suffix")
	if not _failures.is_empty():
		quit(1)
		return
	print("Markdown paragraph editing regression passed")
	quit(0)
