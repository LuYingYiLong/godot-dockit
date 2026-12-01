#include "markdown_edit_controller.h"
#include <godot_cpp/classes/time.hpp>

using namespace godot;
namespace dockit {
String MarkdownEditController::normalize(const String& p_text) {
	return p_text.replace("\r\n", "\n").replace("\r", "\n");
}
void MarkdownEditController::reset(const String& p_text) {
	text = normalize(p_text);
	anchor = caret = 0;
	preedit = String();
	last_change_offset = 0;
	last_change_removed_length = 0;
	last_change_inserted = String();
	last_change_valid = false;
	history.clear();
	history_position = 0;
	break_merge();
}
void MarkdownEditController::select(int64_t p_anchor, int64_t p_caret) {
	anchor = std::clamp<int64_t>(p_anchor, 0, text.length());
	caret = std::clamp<int64_t>(p_caret, 0, text.length());
	break_merge();
}
void MarkdownEditController::update_last_edit_after_selection(int64_t p_anchor, int64_t p_caret) {
	if (history_position == 0) return;
	Edit& edit = history[history_position - 1];
	edit.after = Vector2i(
		std::clamp<int64_t>(p_anchor, 0, text.length()),
		std::clamp<int64_t>(p_caret, 0, text.length()));
}
bool MarkdownEditController::replace(const String& p_text, int p_kind, std::optional<Vector2i> p_before) {
	const String inserted = normalize(p_text);
	const int64_t from = start();
	const int64_t to = end();
	if (from == to && inserted.is_empty()) return false;
	Edit edit{from, text.substr(from, to - from), inserted, p_before.value_or(Vector2i(anchor, caret)), Vector2i(from + inserted.length(), from + inserted.length())};
	last_change_offset = from;
	last_change_removed_length = to - from;
	last_change_inserted = inserted;
	last_change_valid = true;
	text = text.substr(0, from) + inserted + text.substr(to);
	anchor = caret = edit.after.y;
	preedit = String();
	history.resize(history_position);
	const uint64_t now = Time::get_singleton()->get_ticks_msec();
	bool merged = false;
	if (p_kind && p_kind == merge_kind && now - last_edit_msec <= 1000 && !history.empty()) {
		Edit& previous = history.back();
		if ((p_kind == 1 || p_kind == 4) && edit.removed.is_empty() && previous.removed.is_empty() && previous.offset + previous.inserted.length() == from) {
			previous.inserted += inserted;
			merged = true;
		}
		else if (p_kind == 2 && inserted.is_empty() && previous.inserted.is_empty() && from + edit.removed.length() == previous.offset) {
			previous.removed = edit.removed + previous.removed;
			previous.offset = from;
			merged = true;
		}
		else if (p_kind == 3 && inserted.is_empty() && previous.inserted.is_empty() && from == previous.offset) {
			previous.removed += edit.removed;
			merged = true;
		}
		if (merged) previous.after = edit.after;
	}
	if (!merged) history.push_back(std::move(edit));
	history_position = history.size();
	last_edit_msec = now;
	merge_kind = p_kind;
	return true;
}
bool MarkdownEditController::undo() {
	if (!has_undo()) return false;
	const Edit& edit = history[--history_position];
	last_change_offset = edit.offset;
	last_change_removed_length = edit.inserted.length();
	last_change_inserted = edit.removed;
	last_change_valid = true;
	text = text.substr(0, edit.offset) + edit.removed + text.substr(edit.offset + edit.inserted.length());
	anchor = edit.before.x; caret = edit.before.y; preedit = String(); break_merge();
	return true;
}
bool MarkdownEditController::redo() {
	if (!has_redo()) return false;
	const Edit& edit = history[history_position++];
	last_change_offset = edit.offset;
	last_change_removed_length = edit.removed.length();
	last_change_inserted = edit.inserted;
	last_change_valid = true;
	text = text.substr(0, edit.offset) + edit.inserted + text.substr(edit.offset + edit.removed.length());
	anchor = edit.after.x; caret = edit.after.y; preedit = String(); break_merge();
	return true;
}
bool MarkdownEditController::move_range(int64_t p_target) {
	const Vector2i before(anchor, caret);
	const int64_t from = start(), to = end();
	p_target = std::clamp<int64_t>(p_target, 0, text.length());
	if (from == to || (p_target >= from && p_target <= to)) return false;
	const String selected_text = selected();
	const int64_t begin = std::min(from, p_target), finish = std::max(to, p_target);
	const String replacement = p_target < from ? selected_text + text.substr(p_target, from - p_target)
		: text.substr(to, p_target - to) + selected_text;
	select(begin, finish);
	if (!replace(replacement)) return false;
	const int64_t destination = p_target < from ? p_target : p_target - selected_text.length();
	anchor = destination; caret = destination + selected_text.length();
	history.back().before = before;
	history.back().after = Vector2i(anchor, caret);
	return true;
}
String MarkdownEditController::display_text() const {
	return preedit.is_empty() ? text : text.substr(0, start()) + preedit + text.substr(end());
}
int64_t MarkdownEditController::display_caret() const {
	return preedit.is_empty() ? caret : start() + std::clamp<int64_t>(preedit_selection.x, 0, preedit.length());
}
int64_t MarkdownEditController::display_to_source(int64_t p_offset) const {
	if (preedit.is_empty() || p_offset <= start()) return p_offset;
	return p_offset < start() + preedit.length() ? start() : p_offset - preedit.length() + end() - start();
}
}
