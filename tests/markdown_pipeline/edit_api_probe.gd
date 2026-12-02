extends MarkdownLabel


func _filter_edit_request(request: MarkdownEditRequest) -> void:
	if request.get_text() == "blocked":
		request.cancel()
	elif request.get_text() == "rewrite":
		request.set_text("accepted")


func _handle_edit_command(command: StringName, arguments: Dictionary) -> bool:
	if command != &"insert_custom":
		return false
	var caret: int = get_caret_source_offset()
	return replace_source_range(caret, caret, str(arguments.get("text", ""))) == OK
