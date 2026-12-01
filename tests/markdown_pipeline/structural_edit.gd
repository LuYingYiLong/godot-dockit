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


func _run() -> void:
	var label: MarkdownLabel = MarkdownLabel.new()
	label.size = Vector2(720.0, 520.0)
	label.editable = true
	root.add_child(label)
	label.text = "| Name | Value |\n| --- | :---: |\n| **Alpha** | One |\n| Beta | Two |"
	await process_frame
	await process_frame
	var source: String = label.text
	var alpha_start: int = source.find("Alpha")
	label.select_source(alpha_start + 2, alpha_start + 2)
	var context: Dictionary = label.get_edit_context()
	_check(context.get("kind") == "table_cell", "Caret inside a table cell was not identified")
	_check(context.get("row") == 1 and context.get("column") == 0, "Table cell source location was inaccurate")
	_check(label.get_rendered_html().contains("<table") and label.get_rendered_html().contains("**Alpha**"), "Editing a cell expanded the whole table or lost source emphasis markers")
	_check(label.can_execute_edit_command(MarkdownLabel.EDIT_COMMAND_TABLE_INSERT_COLUMN_RIGHT), "Table column command was unavailable in a cell")
	_check(label.execute_edit_command(MarkdownLabel.EDIT_COMMAND_TABLE_INSERT_COLUMN_RIGHT) == OK, "Table column insertion failed")
	_check(label.text.count("|") >= 16, "Column insertion did not update every table row")
	label.undo()
	_check(label.text == source, "Undo did not restore the exact table source")
	var one_start: int = label.text.find("One")
	label.select_source(one_start, one_start)
	_check(label.execute_edit_command(MarkdownLabel.EDIT_COMMAND_TABLE_ALIGN_RIGHT) == OK, "Table alignment command failed")
	_check(label.text.contains("| --- | ---: |"), "Table alignment did not update the separator row")
	label.undo()
	_check(label.text == source, "Undo did not restore the original table alignment")
	label.select_source(one_start, one_start)
	_check(label.execute_edit_command(MarkdownLabel.EDIT_COMMAND_TABLE_DELETE_COLUMN) == OK, "Table column deletion failed")
	_check(not label.text.contains("Value") and label.text.contains("| Name |"), "Column deletion did not update every row")
	label.undo()
	_check(label.text == source, "Undo did not restore the deleted column")
	var beta_cell_start: int = label.text.find("Beta")
	label.select_source(beta_cell_start, beta_cell_start)
	_check(label.execute_edit_command(MarkdownLabel.EDIT_COMMAND_TABLE_DELETE_ROW) == OK, "Table row deletion failed")
	_check(not label.text.contains("Beta") and label.get_rendered_html().contains("<table"), "Row deletion did not preserve a rendered table")
	label.undo()
	_check(label.text == source, "Undo did not restore the deleted row")
	alpha_start = label.text.find("Alpha")
	label.select_source(alpha_start, alpha_start)
	var canvas: Control = _canvas(label)
	if canvas != null:
		canvas.grab_focus()
	_key(KEY_TAB)
	await process_frame
	context = label.get_edit_context()
	_check(context.get("row") == 1 and context.get("column") == 1, "Tab did not move to the adjacent table cell")
	_key(KEY_ENTER)
	await process_frame
	context = label.get_edit_context()
	_check(context.get("row") == 2 and context.get("column") == 1, "Enter did not move to the same column in the next table row")
	var two_start: int = label.text.find("Two")
	label.select_source(two_start + 3, two_start + 3)
	_key(KEY_ENTER)
	await process_frame
	_check(label.text.contains("|  |  |"), "Enter in the last table row did not append an empty row")
	_check(label.get_edit_context().get("kind") == "table_cell", "Enter did not leave the caret in the appended table row")
	label.undo()
	_check(label.text == source, "Undo did not restore a table row added with Enter")
	var beta_start: int = label.text.find("Two")
	label.select_source(beta_start, beta_start)
	_check(label.execute_edit_command(MarkdownLabel.EDIT_COMMAND_TABLE_INSERT_ROW_BELOW) == OK, "Table row insertion failed")
	_check(label.text.count("|") >= 15 and label.text.contains("|  |  |"), "Row insertion did not add an empty table row")
	_check(label.get_edit_context().get("kind") == "table_cell", "Inserted empty cells did not have source caret ranges")
	label.undo()
	_check(label.text == source, "Undo did not restore the table after a row insertion")
	alpha_start = label.text.find("Alpha")
	label.select_source(alpha_start, alpha_start)
	_check(label.set_active_block_source_editing(true) == OK, "Explicit table source mode could not be enabled")
	_check(label.get_rendered_html().contains("| Name | Value |"), "Explicit source mode did not expose table Markdown")
	_check(label.set_active_block_source_editing(false) == OK, "Explicit table source mode could not be disabled")
	_check(label.get_rendered_html().contains("<table"), "Disabling source mode did not restore table rendering")

	label.text = "- [x] Completed\n\n> Quoted text\n\n1. Ordered"
	await process_frame
	var completed_end: int = label.text.find("Completed") + "Completed".length()
	label.select_source(completed_end, completed_end)
	_key(KEY_ENTER)
	_check(label.text.contains("- [x] Completed\n- [ ] "), "Enter did not continue a task list with an unchecked item")
	label.undo()
	var quote_end: int = label.text.find("Quoted text") + "Quoted text".length()
	label.select_source(quote_end, quote_end)
	_key(KEY_ENTER)
	_check(label.text.contains("> Quoted text\n> "), "Enter did not continue a block quote")
	label.undo()
	var ordered_end: int = label.text.find("Ordered") + "Ordered".length()
	label.select_source(ordered_end, ordered_end)
	_key(KEY_ENTER)
	_check(label.text.contains("1. Ordered\n2. "), "Enter did not advance an ordered list marker")
	label.undo()
	var item_start: int = label.text.find("Completed")
	label.select_source(item_start, item_start)
	_key(KEY_TAB)
	_check(label.text.begins_with("  - [x] Completed"), "Tab did not indent the active Markdown line")
	_key(KEY_TAB, true)
	_check(label.text.begins_with("- [x] Completed"), "Shift+Tab did not outdent the active Markdown line")
	label.text = "```gdscript\nfunc greet():\n    pass\n```"
	await process_frame
	var pass_end: int = label.text.find("pass") + 4
	label.select_source(pass_end, pass_end)
	_key(KEY_ENTER)
	_check(label.text.contains("    pass\n    "), "Enter did not preserve indentation inside a fenced code block")
	label.text = "[^note]: Footnote body"
	await process_frame
	var footnote_end: int = label.text.length()
	label.select_source(footnote_end, footnote_end)
	_key(KEY_ENTER)
	_check(label.text.ends_with("Footnote body\n    "), "Enter did not indent a footnote continuation")
	label.text = "Plain paragraph"
	await process_frame
	label.select_source(0, 0)
	_check(label.set_active_block_source_editing(true) == OK, "Explicit paragraph source mode could not be enabled")
	label.insert_text_at_caret("X")
	_check(label.get_rendered_html().contains("XPlain paragraph"), "Inserting at a block's first source position closed explicit source mode")

	if not _failures.is_empty():
		quit(1)
		return
	print("Markdown structural editing regression passed")
	quit(0)
