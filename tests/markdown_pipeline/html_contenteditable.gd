extends SceneTree


var _failures: Array[String]
var _beforeinput_types: Array[StringName]
var _has_utf16_target_range: bool


func _initialize() -> void:
	_run.call_deferred()


func _check(p_passed: bool, p_message: String) -> void:
	if not p_passed:
		_failures.append(p_message)
		push_error(p_message)


func _push_key(p_key: Key, p_unicode: int = 0, p_control: bool = false) -> void:
	var event: InputEventKey = InputEventKey.new()
	event.pressed = true
	event.keycode = p_key
	event.unicode = p_unicode
	event.ctrl_pressed = p_control
	root.push_input(event, true)


func _run() -> void:
	var label: HTMLLabel = HTMLLabel.new()
	label.size = Vector2(480.0, 240.0)
	label.text = "<div id='host' contenteditable='true'>ab</div>"
	root.add_child(label)
	await process_frame
	await process_frame
	var host: HTMLElement = label.query_selector("#host")
	_check(host != null and label.focus_element(host), "Could not focus the contenteditable host")
	if host == null:
		quit(1)
		return
	host.add_event_listener("beforeinput", func(p_event: HTMLInputEvent) -> void:
		_beforeinput_types.append(p_event.input_type)
		if p_event.input_type == "insertText" and p_event.target_ranges.size() == 1:
			var target: HTMLStaticRange = p_event.target_ranges[0]
			_has_utf16_target_range = target.get_start_offset() == 1 and target.get_end_offset() == 1
	)
	label.set_selection_range(1, 1)
	_push_key(KEY_X, "x".unicode_at(0))
	await process_frame
	await process_frame
	_check(host.get_text_content() == "axb", "The contenteditable host did not insert text at the DOM selection")
	_check(_has_utf16_target_range, "beforeinput did not expose the intended UTF-16 target range")
	_push_key(KEY_Z, 0, true)
	await process_frame
	await process_frame
	_check(host.get_text_content() == "ab", "Contenteditable historyUndo did not restore its previous DOM")
	_push_key(KEY_Y, 0, true)
	await process_frame
	await process_frame
	_check(host.get_text_content() == "axb", "Contenteditable historyRedo did not restore the edited DOM")
	_check(_beforeinput_types.has("historyUndo") and _beforeinput_types.has("historyRedo"),
		"Contenteditable history operations did not dispatch beforeinput")
	label.text = "<div id='table-host' contenteditable='true'><table id='table'><tr><td id='first'>A</td><td id='second'>B</td></tr></table></div>"
	await process_frame
	await process_frame
	var table_host: HTMLElement = label.query_selector("#table-host")
	var first_cell: HTMLElement = label.query_selector("#first")
	var first_text: HTMLTextNode = first_cell.get_first_child()
	var table: HTMLElement = label.query_selector("#table")
	var range: HTMLRange = label.create_range()
	range.set_start(first_text, 1)
	range.set_end(first_text, 1)
	label.focus_element(table_host)
	label.get_selection().remove_all_ranges()
	label.get_selection().add_range(range)
	label.focus_element(table_host)
	_push_key(KEY_TAB)
	await process_frame
	await process_frame
	var focus_node: HTMLNode = label.get_selection().get_focus_node()
	var focus_cell: HTMLElement = focus_node as HTMLElement
	if focus_cell == null or (focus_cell.get_tag_name() != "td" and focus_cell.get_tag_name() != "th"):
		focus_cell = focus_node.get_parent_node() as HTMLElement
	_check(focus_cell != null and focus_cell.get_attribute("id") == "second", "Tab did not move the caret to the next table cell")
	_push_key(KEY_TAB)
	await process_frame
	await process_frame
	table = label.query_selector("#table")
	_check(table.query_selector_all("tr").size() == 2, "Tab in the final table cell did not append a row")
	if _failures.is_empty():
		print("HTML contenteditable regression passed")
	else:
		printerr("HTML contenteditable regression: %d failures" % _failures.size())
	quit(1 if not _failures.is_empty() else 0)
