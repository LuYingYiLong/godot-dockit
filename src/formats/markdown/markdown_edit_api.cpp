#include "markdown_edit_api.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

void MarkdownEditRequest::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_from"), &MarkdownEditRequest::get_from);
	ClassDB::bind_method(D_METHOD("get_to"), &MarkdownEditRequest::get_to);
	ClassDB::bind_method(D_METHOD("get_revision"), &MarkdownEditRequest::get_revision);
	ClassDB::bind_method(D_METHOD("get_token"), &MarkdownEditRequest::get_token);
	ClassDB::bind_method(D_METHOD("get_text"), &MarkdownEditRequest::get_text);
	ClassDB::bind_method(D_METHOD("get_source"), &MarkdownEditRequest::get_source);
	ClassDB::bind_method(D_METHOD("get_before_selection"), &MarkdownEditRequest::get_before_selection);
	ClassDB::bind_method(D_METHOD("is_canceled"), &MarkdownEditRequest::is_canceled);
	ClassDB::bind_method(D_METHOD("is_frozen"), &MarkdownEditRequest::is_frozen);
	ClassDB::bind_method(D_METHOD("set_range", "from", "to"), &MarkdownEditRequest::set_range);
	ClassDB::bind_method(D_METHOD("set_text", "text"), &MarkdownEditRequest::set_text);
	ClassDB::bind_method(D_METHOD("cancel"), &MarkdownEditRequest::cancel);
}

void MarkdownEditRequest::set_range(int64_t p_from, int64_t p_to) {
	if (frozen) return;
	from = p_from;
	to = p_to;
}

void MarkdownEditRequest::set_text(const String& p_text) {
	if (!frozen) text = p_text;
}

void MarkdownEditRequest::cancel() {
	if (!frozen) canceled = true;
}

void MarkdownEditChange::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_data"), &MarkdownEditChange::get_data);
}
