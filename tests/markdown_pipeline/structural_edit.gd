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


func _key(p_code: Key, p_shift: bool = false, p_unicode: int = 0) -> void:
	var event: InputEventKey = InputEventKey.new()
	event.pressed = true
	event.keycode = p_code
	event.shift_pressed = p_shift
	event.unicode = p_unicode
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
	_check(context.get("row") == 2 and context.get("column") == 1, "Enter did not create a row at the same column")
	_check(label.text.contains("|  |  |\n| Beta | Two |"), "Enter did not insert a row before the existing next row")
	label.undo()
	_check(label.text == source, "Undo did not restore a table row inserted in the middle")
	var two_start: int = label.text.find("Two")
	label.select_source(two_start + 3, two_start + 3)
	_key(KEY_ENTER)
	await process_frame
	_check(label.text.contains("|  |  |"), "Enter in the last table row did not append an empty row")
	_check(label.get_edit_context().get("kind") == "table_cell", "Enter did not leave the caret in the appended table row")
	label.undo()
	_check(label.text == source, "Undo did not restore a table row added with Enter")
	label.text = "|1|"
	await process_frame
	label.select_source(label.text.length(), label.text.length())
	_key(KEY_ENTER)
	_check(label.text == "|1|\n", "Enter in a Markdown table source row inserted more than one newline")
	label.insert_text_at_caret("|--|")
	_key(KEY_ENTER)
	_check(label.text == "|1|\n|--|\n|  |", "Enter after a table separator did not create a new empty row")
	label.insert_text_at_caret("Math")
	_check(label.get_rendered_html().contains("<table"), "Contiguous table rows did not become a rendered Markdown table")
	label.text = ""
	await process_frame
	label.select_source(0, 0)
	label.insert_text_at_caret("1.")
	_check(not label.get_rendered_html().contains("<ol"), "A bare ordered-list marker was rendered before its delimiter space")
	label.insert_text_at_caret(" ")
	_check(label.get_rendered_html().contains("<ol"), "An ordered list did not activate after its delimiter space")
	label.insert_text_at_caret("item")
	_check(label.get_rendered_html().contains("item"), "An ordered list item lost text typed after its delimiter")
	label.text = ""
	await process_frame
	label.select_source(0, 0)
	label.insert_text_at_caret("-")
	_check(not label.get_rendered_html().contains("<ul"), "A bare unordered-list marker was rendered before its delimiter space")
	label.insert_text_at_caret(" ")
	_check(label.get_rendered_html().contains("<ul"), "An unordered list did not activate after its delimiter space")
	label.text = source
	await process_frame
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
	label.text = "> > Nested quote"
	await process_frame
	var nested_quote_end: int = label.text.length()
	label.select_source(nested_quote_end, nested_quote_end)
	_key(KEY_ENTER)
	_check(label.text == "> > Nested quote\n> > ", "Enter did not continue the current nested quote depth")
	label.undo()
	label.text = "> > \n"
	await process_frame
	var empty_quote_caret: int = label.text.find("\n")
	label.select_source(empty_quote_caret, empty_quote_caret)
	_canvas(label).grab_focus()
	_key(KEY_BACKSPACE)
	_check(label.text == "> \n", "Backspace did not reduce an empty nested quote by exactly one level")
	_key(KEY_BACKSPACE)
	_check(label.text == "\n", "Backspace did not remove the last empty quote level")
	label.undo()
	_check(label.text == "> \n", "Undo did not restore the last removed quote level")
	label.undo()
	_check(label.text == "> > \n", "Undo did not restore the original nested quote")
	label.text = "- [x] Completed\n\n> Quoted text\n\n1. Ordered"
	await process_frame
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
	label.text = "# Heading"
	await process_frame
	var heading_end: int = label.text.length()
	label.select_source(heading_end, heading_end)
	_key(KEY_ENTER)
	_check(label.text == "# Heading\n", "Enter at the end of a heading did not start a following paragraph")
	_check(label.get_source_selection() == Vector2i(label.text.length(), label.text.length()), "Heading Enter left the source caret on the heading")
	_check(label.get_rendered_html().contains("dockit-empty-edit-paragraph"), "Heading Enter did not render an editable empty paragraph")
	label.insert_text_at_caret("a")
	_check(label.text == "# Heading\na", "Typing after heading Enter did not fill the new paragraph")
	label.text = "# Heading"
	await process_frame
	label.select_source(label.text.length(), label.text.length())
	_key(KEY_ENTER)
	_key(KEY_BACKSPACE)
	_check(label.text == "# Heading", "Backspace in the empty paragraph did not return to the heading")
	label.text = "# Heading"
	await process_frame
	label.select_source(5, 5)
	_key(KEY_ENTER)
	_check(label.text == "# Hea\n\nding", "Enter inside a heading did not split its suffix into body text")
	label.text = "Plain"
	await process_frame
	label.select_source(label.text.length(), label.text.length())
	_key(KEY_ENTER, true)
	_check(label.text == "Plain  \n", "Shift+Enter did not insert a hard break in a paragraph")
	label.text = "Plain"
	await process_frame
	label.select_source(label.text.length(), label.text.length())
	_key(KEY_ENTER)
	_key(KEY_BACKSPACE)
	_check(label.text == "Plain", "Backspace in a new paragraph did not remove its boundary")
	label.text = "Before\n\n> First quote\n\n> Second quote\n\nAfter"
	await process_frame
	var second_quote: int = label.text.find("Second quote")
	label.select_source(second_quote + "Second quote".length(), second_quote + "Second quote".length())
	_key(KEY_NONE, false, 33)
	var quote_html: String = label.get_rendered_html()
	_check(quote_html.count("<blockquote") == 2, "Editing a later quote duplicated or merged separated block quotes")
	_check(quote_html.contains("Second quote!") and quote_html.contains("Before") and quote_html.contains("After"),
		"Incremental quote parsing lost content around separated block quotes")
	label.text = "Before\n\nAfter"
	await process_frame
	label.select_source("Before\n\n".length(), "Before\n\n".length())
	label.insert_text_at_caret("```gdscript")
	var pending_fence_html: String = label.get_rendered_html()
	_check(pending_fence_html.contains("```gdscript") and not pending_fence_html.contains("<pre") and pending_fence_html.contains("After"),
		"An unfinished code fence hid following content before Enter confirmed it")
	_key(KEY_ENTER)
	_check(label.text == "Before\n\n```gdscript\n\n```\nAfter",
		"Enter after a fenced-code opener did not insert an empty body and matching close before following content: " + label.text.c_escape())
	var empty_fence_caret: int = "Before\n\n```gdscript\n".length()
	_check(label.get_source_selection() == Vector2i(empty_fence_caret, empty_fence_caret),
		"Creating a fenced code block did not place the caret in its body")
	label.text = "Before\n\nAfter"
	await process_frame
	label.select_source("Before\n\n".length(), "Before\n\n".length())
	_key(KEY_NONE, false, 96)
	_key(KEY_NONE, false, 96)
	_check(not label.get_rendered_html().contains("<pre"), "Two backticks created a code block prematurely")
	_key(KEY_NONE, false, 96)
	_check(label.text == "Before\n\n```\n\n```\nAfter",
		"Typing a third backtick did not immediately create a complete empty fenced block")
	_check(label.get_source_selection() == Vector2i("Before\n\n```\n".length(), "Before\n\n```\n".length()),
		"A bare fenced code block did not place the caret in its body")
	_check(label.get_rendered_html().contains("<pre") and label.get_rendered_html().contains("After"),
		"Auto-completed code block swallowed the following paragraph")
	label.undo()
	_check(label.text == "Before\n\n``After", "Undo did not revert fence completion as a single transaction")
	label.redo()
	_check(label.text == "Before\n\n```\n\n```\nAfter", "Redo did not restore the completed fence")
	label.text = ""
	await process_frame
	label.select_source(0, 0)
	label.insert_text_at_caret("~~~")
	_check(label.text == "~~~\n\n~~~" and label.get_source_selection() == Vector2i(4, 4),
		"Tilde fence completion did not preserve an empty code body and its caret")
	label.insert_text_at_caret("```")
	_check(label.text == "~~~\n```\n~~~", "Typing fence characters inside code recursively completed another block")
	label.text = "# Heading\n\nExisting paragraph"
	await process_frame
	label.select_source("# Heading".length(), "# Heading".length())
	_key(KEY_ENTER)
	var empty_nodes: Array[HTMLElement] = label.get_html_layout().get_body().query_selector_all(".dockit-empty-edit-paragraph")
	_check(empty_nodes.size() == 1, "Enter after a middle heading did not create an empty paragraph")
	if not empty_nodes.is_empty():
		var blank_rect: Rect2 = empty_nodes[0].get_bounding_rect()
		var heading_rect: Rect2 = label.get_html_layout().get_body().query_selector("h1").get_bounding_rect()
		_check(blank_rect.size.y > 0.0 and blank_rect.position.y >= heading_rect.end.y,
			"New paragraph has no independent geometry below its heading")
		var expected_caret: Vector2i = label.get_source_selection()
		var click_position: Vector2 = _canvas(label).global_position + blank_rect.get_center()
		var press: InputEventMouseButton = InputEventMouseButton.new()
		press.button_index = MOUSE_BUTTON_LEFT
		press.pressed = true
		press.position = click_position
		press.global_position = click_position
		root.push_input(press, true)
		var release: InputEventMouseButton = InputEventMouseButton.new()
		release.button_index = MOUSE_BUTTON_LEFT
		release.position = click_position
		release.global_position = click_position
		root.push_input(release, true)
		_check(label.get_source_selection() == expected_caret, "Clicking the new paragraph did not return to its blank source line")
	label.insert_text_at_caret("New paragraph")
	_check(label.get_rendered_html().contains("New paragraph"), "Typing into a middle empty paragraph lost its rendered text")
	var empty_code_source: String = "Before\n\n```gdscript\n```\n\nAfter"
	label.text = empty_code_source
	await process_frame
	var empty_code_open: int = empty_code_source.find("```gdscript")
	var empty_code_caret: int = empty_code_source.find("\n", empty_code_open) + 1
	label.select_source(empty_code_caret, empty_code_caret)
	_key(KEY_BACKSPACE)
	await process_frame
	var empty_code_result: String = "Before\n\nAfter"
	_check(label.text == empty_code_result, "Backspace did not remove an empty fenced code block")
	_check(label.get_source_selection() == Vector2i("Before".length(), "Before".length()), "Removing an empty code block did not place the caret at the preceding block end")
	label.undo()
	await process_frame
	_check(label.text == empty_code_source, "Undo did not restore the empty code block exactly")
	_check(label.get_source_selection() == Vector2i(empty_code_caret, empty_code_caret), "Undo did not restore the empty code block caret")
	label.redo()
	await process_frame
	_check(label.text == empty_code_result, "Redo did not remove the empty code block")
	_check(label.get_source_selection() == Vector2i("Before".length(), "Before".length()), "Redo did not restore the post-deletion caret")
	label.text = "```\n```\n\nAfter"
	await process_frame
	label.select_source(4, 4)
	_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text == "After", "Removing a leading empty code block left separator lines behind")
	_check(label.get_source_selection() == Vector2i(0, 0), "Removing a leading code block did not place the caret before the next block")
	label.text = "Before\n\n```\n```"
	await process_frame
	var trailing_code_caret: int = label.text.find("\n", label.text.find("```")) + 1
	label.select_source(trailing_code_caret, trailing_code_caret)
	_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text == "Before\n", "Removing a trailing empty code block did not preserve the preceding paragraph")
	_check(label.get_source_selection() == Vector2i("Before".length(), "Before".length()), "Removing a trailing code block placed the caret incorrectly")
	label.text = "```\n```"
	await process_frame
	label.select_source(4, 4)
	_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text.is_empty(), "Removing the document's only empty code block did not leave an empty document")
	_check(label.get_source_selection() == Vector2i(0, 0), "Removing the only code block did not reset the caret")
	label.text = "```\n \n```"
	await process_frame
	label.select_source(4, 4)
	_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text.contains("```"), "Backspace treated a whitespace-only code body as an empty block")
	label.text = "```\n\n```"
	await process_frame
	label.select_source(4, 4)
	_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text.is_empty(), "Backspace did not remove a visually empty fenced code block")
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

	label.set_active_block_source_editing(false)
	label.text = ""
	await process_frame
	label.select_source(0, 0)
	if canvas != null:
		canvas.grab_focus()
	_key(KEY_NONE, false, 35)
	_key(KEY_NONE, false, 35)
	await process_frame
	_check(label.get_rendered_html().contains("<p>##</p>"), "An unfinished heading marker disappeared before the space trigger")
	_key(KEY_SPACE, false, 32)
	await process_frame
	await process_frame
	_check(label.text == "## " and label.get_rendered_html().contains("<h2"), "Typing the heading trigger did not create an empty rendered heading")
	_check(label.get_source_selection() == Vector2i(3, 3), "The caret was lost after an empty heading was created")
	var empty_heading_line: HTMLElement = label.get_html_layout().get_body().query_selector(".dockit-empty-edit-line")
	_check(empty_heading_line != null and empty_heading_line.get_bounding_rect().has_area(), "An empty heading did not keep a caret line box")
	_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text == "##" and label.get_rendered_html().contains("<p>##</p>"), "Backspace after heading conversion did not restore the literal marker")
	label.undo()
	await process_frame
	_check(label.text == "## " and label.get_rendered_html().contains("<h2"), "Undo did not restore the empty heading and caret")
	label.redo()
	await process_frame
	_check(label.text == "##" and label.get_rendered_html().contains("<p>##</p>"), "Redo did not restore the literal marker state")

	label.text = ""
	await process_frame
	label.select_source(0, 0)
	_key(KEY_NONE, false, 49)
	_key(KEY_NONE, false, 46)
	_key(KEY_SPACE, false, 32)
	await process_frame
	await process_frame
	_check(label.text == "1. " and label.get_rendered_html().contains("<ol"), "Typing an ordered list trigger did not create an empty list item")
	var empty_list_line: HTMLElement = label.get_html_layout().get_body().query_selector("ol .dockit-empty-edit-line")
	_check(empty_list_line != null and empty_list_line.get_bounding_rect().has_area(), "An empty list item did not keep a caret line box")
	_check(label.get_source_selection() == Vector2i(3, 3), "The caret was lost after an empty list item was created")
	_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text.is_empty() and not label.get_rendered_html().contains("<ol"), "Backspace at an empty list item did not leave the list")
	label.undo()
	await process_frame
	_check(label.text == "1. " and label.get_rendered_html().contains("<ol"), "Undo did not restore the empty ordered list item")
	label.text = ""
	await process_frame
	label.select_source(0, 0)
	_key(KEY_NONE, false, 45)
	_key(KEY_SPACE, false, 32)
	await process_frame
	await process_frame
	_check(label.text == "- " and label.get_rendered_html().contains("<ul"), "Typing the unordered list trigger did not create an empty rendered list item")
	var empty_unordered_line: HTMLElement = label.get_html_layout().get_body().query_selector("ul .dockit-empty-edit-line")
	_check(empty_unordered_line != null and empty_unordered_line.get_bounding_rect().has_area(), "An empty unordered list item did not keep a caret line box")
	_key(KEY_BACKSPACE)
	await process_frame
	_check(label.text.is_empty() and not label.get_rendered_html().contains("<ul"), "Backspace at an empty unordered list item did not leave the list")
	label.text = "- [ ] "
	await process_frame
	var empty_task_body_start: int = label.text.length()
	label.select_source(empty_task_body_start, empty_task_body_start)
	context = label.get_edit_context()
	_check(context.get("empty_body") == true and context.get("body_start") == empty_task_body_start,
		"An empty task item did not expose its body insertion point after the checkbox marker")
	var empty_task_line: HTMLElement = label.get_html_layout().get_body().query_selector(".dockit-task-item .dockit-empty-edit-line")
	_check(empty_task_line != null and empty_task_line.get_bounding_rect().has_area(), "An empty task item did not keep a caret line box")

	label.text = ""
	await process_frame
	label.select_source(0, 0)
	_key(KEY_NONE, false, 62)
	_key(KEY_SPACE, false, 32)
	await process_frame
	await process_frame
	_check(label.text == "> " and label.get_rendered_html().contains("<blockquote"), "Typing a quote trigger did not create an empty quote paragraph")
	var empty_quote_line: HTMLElement = label.get_html_layout().get_body().query_selector("blockquote .dockit-empty-edit-line")
	_check(empty_quote_line != null and empty_quote_line.get_bounding_rect().has_area(), "An empty quote paragraph did not keep a caret line box")
	label.text = ""
	await process_frame
	label.select_source(0, 0)
	_key(KEY_NONE, false, 62)
	await process_frame
	_check(label.get_rendered_html().contains("<p>&gt;</p>"), "An unfinished quote marker did not remain literal before its trigger")
	_key(KEY_SPACE, false, 32)
	await process_frame
	await process_frame
	_check(label.text == "> " and label.get_rendered_html().contains("<blockquote"), "Typing the quote trigger did not create an empty rendered quote")

	if not _failures.is_empty():
		quit(1)
		return
	print("Markdown structural editing regression passed")
	quit(0)
