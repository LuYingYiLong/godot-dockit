#include "markdown_edit_controller.h"
#include <godot_cpp/classes/time.hpp>

using namespace godot;
namespace dockit {
String MarkdownEditController::normalize(const String& p_text) {
	return p_text.replace("\r\n", "\n").replace("\r", "\n");
}
void MarkdownEditController::reset(const String& p_text) {
	text = normalize(p_text);
	++revision;
	anchor = TextEditPosition{ 0, revision, TextPositionAffinity::AFTER };
	caret = anchor;
	composition = {};
	last_change_offset = 0;
	last_change_removed_length = 0;
	last_change_inserted = String();
	last_change_valid = false;
	last_change_map = TextChangeMap();
	history.clear();
	history_position = 0;
	break_merge();
}
void MarkdownEditController::select(int64_t p_anchor, int64_t p_caret) {
	anchor = TextEditPosition{ std::clamp<int64_t>(p_anchor, 0, text.length()), revision, TextPositionAffinity::BEFORE };
	caret = TextEditPosition{ std::clamp<int64_t>(p_caret, 0, text.length()), revision, TextPositionAffinity::AFTER };
	break_merge();
}

void MarkdownEditController::update_composition(const String& p_preedit, const Vector2i& p_selection) {
	if (!p_preedit.is_empty()) {
		if (!composition.active) {
			composition.replacement = selection();
			composition.active = true;
			break_merge();
		}
		composition.awaiting_commit_event = false;
		composition.preedit = p_preedit;
		composition.selection = p_selection;
		return;
	}
	if (composition.active) {
		composition.active = false;
		composition.preedit = String();
		composition.selection = Vector2i();
		composition.awaiting_commit_event = true;
	}
}

void MarkdownEditController::cancel_composition() {
	composition = {};
}

bool MarkdownEditController::consume_composition_confirmation() {
	if (!composition.awaiting_commit_event) return false;
	composition.awaiting_commit_event = false;
	return true;
}

bool MarkdownEditController::commit_composition_text(const String& p_text) {
	if (!composition.active && !composition.awaiting_commit_event) return false;
	const int64_t from = std::clamp<int64_t>(std::min(composition.replacement.anchor.offset,
		composition.replacement.active.offset), 0, text.length());
	const int64_t to = std::clamp<int64_t>(std::max(composition.replacement.anchor.offset,
		composition.replacement.active.offset), from, text.length());
	const Vector2i before(anchor.offset, caret.offset);
	select(from, to);
	return replace(p_text, 4, before);
}
void MarkdownEditController::update_last_edit_after_selection(int64_t p_anchor, int64_t p_caret) {
	if (history_position == 0) return;
	Edit& edit = history[history_position - 1];
	edit.after = Vector2i(
		std::clamp<int64_t>(p_anchor, 0, text.length()),
		std::clamp<int64_t>(p_caret, 0, text.length()));
}

void MarkdownEditController::begin_action() {
	if (action_depth++ > 0) return;
	action_history_start = history_position;
	action_text_before = text;
	action_selection_before = Vector2i(anchor.offset, caret.offset);
	break_merge();
}

void MarkdownEditController::end_action() {
	if (action_depth <= 0 || --action_depth > 0) return;
	if (history_position <= action_history_start) { action_text_before = String(); return; }
	int64_t prefix = 0;
	const int64_t common_limit = std::min(action_text_before.length(), text.length());
	while (prefix < common_limit && action_text_before[prefix] == text[prefix]) ++prefix;
	int64_t suffix = 0;
	while (suffix < action_text_before.length() - prefix && suffix < text.length() - prefix &&
		action_text_before[action_text_before.length() - suffix - 1] == text[text.length() - suffix - 1]) ++suffix;
	Edit grouped{ prefix, action_text_before.substr(prefix, action_text_before.length() - prefix - suffix),
		text.substr(prefix, text.length() - prefix - suffix), action_selection_before,
		Vector2i(anchor.offset, caret.offset) };
	grouped.transaction_offset = prefix;
	grouped.transaction_removed = grouped.removed;
	grouped.transaction_inserted = grouped.inserted;
	history.resize(action_history_start);
	history.push_back(std::move(grouped));
	history_position = history.size();
	last_edit_msec = Time::get_singleton()->get_ticks_msec();
	break_merge();
	action_text_before = String();
}
bool MarkdownEditController::replace(const String& p_text, int p_kind, std::optional<Vector2i> p_before) {
	const String inserted = normalize(p_text);
	const int64_t from = start();
	const int64_t to = end();
	if (from == to && inserted.is_empty()) return false;
	Edit edit{from, text.substr(from, to - from), inserted,
		p_before.value_or(Vector2i(anchor.offset, caret.offset)), Vector2i(from + inserted.length(), from + inserted.length())};
	edit.transaction_offset = from;
	edit.transaction_removed = edit.removed;
	edit.transaction_inserted = edit.inserted;
	last_change_offset = from;
	last_change_removed_length = to - from;
	last_change_inserted = inserted;
	last_change_valid = true;
	const uint64_t previous_revision = revision;
	text = text.substr(0, from) + inserted + text.substr(to);
	++revision;
	last_change_map = TextChangeMap(previous_revision, revision,
		TextChangeMap::Replacement{ from, to - from, inserted.length() });
	anchor = TextEditPosition{ edit.after.y, revision, TextPositionAffinity::AFTER };
	caret = anchor;
	composition = {};
	history.resize(history_position);
	const uint64_t now = Time::get_singleton()->get_ticks_msec();
	bool merged = false;
	if (p_kind && p_kind == merge_kind && now - last_edit_msec <= 1000 && !history.empty()) {
		Edit& previous = history.back();
		if ((p_kind == 1 || p_kind == 4) && edit.removed.is_empty() && previous.removed.is_empty() && previous.offset + previous.inserted.length() == from) {
			previous.inserted += inserted;
			previous.transaction_inserted += inserted;
			merged = true;
		}
		else if (p_kind == 2 && inserted.is_empty() && previous.inserted.is_empty() && from + edit.removed.length() == previous.offset) {
			previous.removed = edit.removed + previous.removed;
			previous.offset = from;
			previous.transaction_offset = from;
			previous.transaction_removed = edit.removed + previous.transaction_removed;
			merged = true;
		}
		else if (p_kind == 3 && inserted.is_empty() && previous.inserted.is_empty() && from == previous.offset) {
			previous.removed += edit.removed;
			previous.transaction_removed += edit.removed;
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
	last_change_offset = edit.transaction_offset;
	last_change_removed_length = edit.transaction_inserted.length();
	last_change_inserted = edit.transaction_removed;
	last_change_valid = true;
	const uint64_t previous_revision = revision;
	text = text.substr(0, edit.transaction_offset) + edit.transaction_removed +
		text.substr(edit.transaction_offset + edit.transaction_inserted.length());
	++revision;
	last_change_map = TextChangeMap::inverse(previous_revision, revision, edit.transaction_offset,
		edit.transaction_inserted.length(), edit.transaction_removed.length());
	select(edit.before.x, edit.before.y);
	composition = {}; break_merge();
	return true;
}
bool MarkdownEditController::redo() {
	if (!has_redo()) return false;
	const Edit& edit = history[history_position++];
	last_change_offset = edit.transaction_offset;
	last_change_removed_length = edit.transaction_removed.length();
	last_change_inserted = edit.transaction_inserted;
	last_change_valid = true;
	const uint64_t previous_revision = revision;
	text = text.substr(0, edit.transaction_offset) + edit.transaction_inserted +
		text.substr(edit.transaction_offset + edit.transaction_removed.length());
	++revision;
	last_change_map = TextChangeMap(previous_revision, revision,
		TextChangeMap::Replacement{ edit.transaction_offset, edit.transaction_removed.length(), edit.transaction_inserted.length() });
	select(edit.after.x, edit.after.y);
	composition = {}; break_merge();
	return true;
}
bool MarkdownEditController::move_range(int64_t p_target) {
	const Vector2i before(anchor.offset, caret.offset);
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
	anchor = TextEditPosition{ destination, revision, TextPositionAffinity::BEFORE };
	caret = TextEditPosition{ destination + selected_text.length(), revision, TextPositionAffinity::AFTER };
	history.back().before = before;
	history.back().after = Vector2i(anchor, caret);
	return true;
}
String MarkdownEditController::display_text() const {
	if (!has_preedit()) return text;
	const int64_t from = std::clamp<int64_t>(std::min(composition.replacement.anchor.offset,
		composition.replacement.active.offset), 0, text.length());
	const int64_t to = std::clamp<int64_t>(std::max(composition.replacement.anchor.offset,
		composition.replacement.active.offset), from, text.length());
	return text.substr(0, from) + composition.preedit + text.substr(to);
}
int64_t MarkdownEditController::display_caret() const {
	if (!has_preedit()) return caret.offset;
	const int64_t from = std::min(composition.replacement.anchor.offset, composition.replacement.active.offset);
	return from +
		std::clamp<int64_t>(composition.selection.x, 0, composition.preedit.length());
}
int64_t MarkdownEditController::display_to_source(int64_t p_offset) const {
	if (!has_preedit()) return p_offset;
	const int64_t from = std::min(composition.replacement.anchor.offset, composition.replacement.active.offset);
	const int64_t to = std::max(composition.replacement.anchor.offset, composition.replacement.active.offset);
	if (p_offset <= from) return p_offset;
	return p_offset < from + composition.preedit.length() ? from : p_offset - composition.preedit.length() + to - from;
}
}
