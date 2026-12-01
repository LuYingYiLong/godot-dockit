#include "markdown_label.h"
#include "markdown_label_canvas.h"
#include "formats/word_boundaries.h"
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <algorithm>

using namespace godot;

namespace {
	int64_t adjacent_grapheme(const String& p_text, int64_t p_offset, int p_direction) {
		const Ref<TextServer> server = TextServerManager::get_singleton()->get_primary_interface();
		if (server.is_null()) return std::clamp<int64_t>(p_offset + p_direction, 0, p_text.length());
		const PackedInt32Array breaks = server->string_get_character_breaks(p_text);
		if (p_direction > 0) {
			for (const int32_t point : breaks) if (point > p_offset) return point;
			return p_text.length();
		}
		for (int64_t n = breaks.size(); n > 0; --n) if (breaks[n - 1] < p_offset) return breaks[n - 1];
		return 0;
	}
	Window* ime_window_for(Viewport* p_viewport) {
		while (p_viewport) {
			Window* window = Object::cast_to<Window>(p_viewport);
			if (window && !window->is_embedded()) return window;
			Node* parent = p_viewport->get_parent();
			p_viewport = parent ? parent->get_viewport() : nullptr;
		}
		return nullptr;
	}
}

void MarkdownLabel::set_editable(bool p_enabled) {
	if (editable == p_enabled) return;
	ensure_controls();
	canvas->close_edit_ime();
	canvas->edit_dragging = false;
	canvas->edit_preferred_x.reset(); canvas->edit_caret_trailing_affinity = false; canvas->edit_caret_visual_line = -1;
	canvas->layout_document.end_edit_marker_latch();
	if (p_enabled) {
		canvas->flush_pending_layout(); canvas->rebuild_layout();
		const int64_t anchor = canvas->layout_document.source_caret_at_rendered(canvas->selection_anchor,
			canvas->edit_anchor_source_prefer_following);
		const int64_t caret = canvas->layout_document.source_caret_at_rendered(canvas->selection_caret,
			canvas->edit_caret_source_prefer_following);
		raw_text = dockit::MarkdownEditController::normalize(raw_text);
		if (canvas->editor.text != raw_text) canvas->editor.reset(raw_text);
		canvas->editor.select(anchor, caret);
		canvas->html_interaction.cancel(); canvas->html_interaction.blur();
	}
	editable = p_enabled;
	canvas->edit_parsed_options = UINT32_MAX;
	canvas->raw_text = raw_text;
	canvas->reset_source_line_starts();
	canvas->edit_active = p_enabled && canvas->has_focus();
	canvas->set_focus_mode(p_enabled ? Control::FOCUS_ALL : Control::FOCUS_CLICK);
	canvas->mark_layout_dirty();
	canvas->rebuild_layout();
	if (!p_enabled) {
		canvas->selection_anchor = canvas->layout_document.rendered_offset_at(canvas->editor.anchor,
			canvas->edit_anchor_source_prefer_following);
		canvas->selection_caret = canvas->layout_document.rendered_offset_at(canvas->editor.caret,
			canvas->edit_caret_source_prefer_following);
	}
	notify_property_list_changed();
}

bool MarkdownLabel::is_editable() const {
	return editable;
}

void MarkdownLabel::insert_text_at_caret(const String& p_text) {
	if (!editable) return;
	ensure_controls(); canvas->close_edit_ime();
	canvas->apply_edit(canvas->editor.replace(p_text));
}

void MarkdownLabel::delete_selection() {
	if (editable && canvas && canvas->editor.anchor != canvas->editor.caret) insert_text_at_caret(String());
}

void MarkdownLabel::undo() {
	if (editable && canvas) {
		canvas->close_edit_ime(); canvas->apply_edit(canvas->editor.undo());
	}
}

void MarkdownLabel::redo() {
	if (editable && canvas) {
		canvas->close_edit_ime(); canvas->apply_edit(canvas->editor.redo());
	}
}

bool MarkdownLabel::has_undo() const {
	return canvas && canvas->editor.has_undo();
}

bool MarkdownLabel::has_redo() const {
	return canvas && canvas->editor.has_redo();
}

void MarkdownLabel::select_source(int64_t p_anchor, int64_t p_caret) {
	ensure_controls();
	if (editable) {
		canvas->close_edit_ime(); canvas->edit_preferred_x.reset();
		canvas->edit_caret_trailing_affinity = false; canvas->edit_caret_visual_line = -1;
		canvas->edit_anchor_source_prefer_following = true;
		canvas->edit_caret_source_prefer_following = true;
		canvas->editor.select(p_anchor, p_caret);
		canvas->edit_active = true; canvas->sync_edit_selection();
	}
	else {
		canvas->rebuild_layout();
		canvas->selection_anchor = canvas->layout_document.rendered_offset_at(std::clamp<int64_t>(p_anchor, 0, raw_text.length()), true);
		canvas->selection_caret = canvas->layout_document.rendered_offset_at(std::clamp<int64_t>(p_caret, 0, raw_text.length()), true);
		canvas->refresh_source_reveal_selection(); canvas->queue_redraw();
	}
}

Vector2i MarkdownLabel::get_source_selection() const {
	if (!canvas) return {};
	if (editable) return Vector2i(canvas->editor.anchor, canvas->editor.caret);
	const_cast<MarkdownLabelCanvas*>(canvas)->rebuild_layout();
	return Vector2i(canvas->layout_document.source_caret_at_rendered(canvas->selection_anchor, true),
		canvas->layout_document.source_caret_at_rendered(canvas->selection_caret, true));
}

String MarkdownLabel::get_selected_source_text() const {
	const Vector2i range = get_source_selection();
	return raw_text.substr(std::min(range.x, range.y), std::abs(range.y - range.x));
}

void MarkdownLabelCanvas::apply_edit(bool p_changed, bool p_reveal_caret) {
	if (!p_changed || !label || !label->is_editable()) return;
	edit_preferred_x.reset(); edit_caret_trailing_affinity = false; edit_caret_visual_line = -1;
	edit_anchor_source_prefer_following = true;
	edit_caret_source_prefer_following = true;
	raw_text = editor.text;
	label->raw_text = editor.text;
	pending_stream_parse = false;
	search_match_start = search_match_end = -1;
	edit_active = true;
	mark_layout_dirty();
	sync_edit_selection(p_reveal_caret);
	// 回调可以替换整份文档，信号之后不再恢复旧的编辑状态
	label->emit_signal("text_changed");
	label->emit_signal("text_edited");
}

void MarkdownLabelCanvas::sync_edit_selection(bool p_reveal_caret) {
	const Rect2 before = edit_caret_rect();
	const double old_scroll = label && label->get_v_scroll_bar() ? label->get_v_scroll_bar()->get_value() : 0.0;
	const std::optional<Vector2i> selection = label && label->is_editable() && edit_active
		? std::optional<Vector2i>(Vector2i(editor.preedit.is_empty() ? editor.anchor : editor.start(),
			editor.preedit.is_empty() ? editor.caret : editor.start() + editor.preedit.length()))
		: std::nullopt;
	const bool projection_changed = layout_document.update_edit_selection(selection);
	const bool needs_rebuild = layout_dirty || layout_document.get_layout().is_null() || projection_changed;
	if (needs_rebuild) {
		if (!layout_dirty) mark_layout_dirty();
		rebuild_layout();
	}
	else {
		selection_anchor = selection ? layout_document.rendered_offset_at(selection->x, edit_anchor_source_prefer_following) : 0;
		selection_caret = selection ? layout_document.rendered_offset_at(selection->y, edit_caret_source_prefer_following) : 0;
		selection_anchor = std::clamp<int64_t>(selection_anchor, 0, plain_text.length());
		selection_caret = std::clamp<int64_t>(selection_caret, 0, plain_text.length());
	}
	const auto& layout = layout_document.get_layout();
	Rect2 after;
	if (layout.is_valid()) {
		const int64_t rendered_caret = layout_document.rendered_offset_at(editor.display_caret(), edit_caret_source_prefer_following);
		const dockit::HTMLCaretPosition position = layout->resolve_caret(rendered_caret,
			edit_caret_trailing_affinity, edit_caret_visual_line);
		edit_caret_visual_line = position.valid ? position.visual_line : -1;
		after = position.valid ? position.rect : layout->get_text_caret_rect(rendered_caret);
	}
	reset_edit_caret_blink();
	if (label && label->get_v_scroll_bar()) {
		VScrollBar* scroll = label->get_v_scroll_bar();
		if (p_reveal_caret) {
			const float visible = label->get_size().y;
			if (after.position.y < scroll->get_value()) scroll->set_value(after.position.y);
			else if (after.get_end().y > scroll->get_value() + visible - 32) scroll->set_value(after.get_end().y - visible + 32);
		}
		else if (before.size.y > 0 && after.size.y > 0 && !edit_dragging) {
			scroll->set_value(old_scroll + after.position.y - before.position.y);
		}
	}
	update_edit_ime(&after); queue_redraw();
	if (has_focus()) set_process_internal(true);
}

Rect2 MarkdownLabelCanvas::edit_caret_rect() const {
	const auto& layout = layout_document.get_layout();
	if (layout.is_null()) return {};
	const int64_t rendered_offset = layout_document.rendered_offset_at(editor.display_caret(), edit_caret_source_prefer_following);
	const dockit::HTMLCaretPosition caret = layout->resolve_caret(rendered_offset, edit_caret_trailing_affinity, edit_caret_visual_line);
	return caret.valid ? caret.rect : layout->get_text_caret_rect(rendered_offset);
}

void MarkdownLabelCanvas::reset_edit_caret_blink() {
	edit_caret_visible = true;
	edit_caret_blink_elapsed = 0.0;
}

void MarkdownLabelCanvas::draw_edit_caret() {
	if (!has_focus() || !edit_active) return;
	const auto& layout = layout_document.get_layout();
	if (!editor.preedit.is_empty() && layout.is_valid()) {
		const int64_t from = layout_document.rendered_offset_at(editor.start());
		const int64_t to = layout_document.rendered_offset_at(editor.start() + editor.preedit.length());
		for (const Rect2& rect : layout->get_selection_rects(from, to)) draw_line(Vector2(rect.position.x, rect.get_end().y), rect.get_end(), theme_cache.color.text);
	}
	if (!editor.preedit.is_empty() || edit_caret_visible) {
		const Rect2 rect = edit_caret_rect();
		if (get_html_visible_rect().intersects(rect)) draw_rect(rect, theme_cache.color.text);
	}
}

void MarkdownLabelCanvas::close_edit_ime() {
	if (edit_ime_window) {
		DisplayServer::get_singleton()->window_set_ime_active(false, *edit_ime_window);
		DisplayServer::get_singleton()->window_set_ime_position(Vector2i(), *edit_ime_window);
		edit_ime_window.reset();
	}
	edit_ime_position.reset();
	if (!editor.preedit.is_empty()) { editor.preedit = String(); mark_layout_dirty(); }
	ime_committing = false;
}

void MarkdownLabelCanvas::update_edit_ime(const Rect2* p_caret) {
	auto* display = DisplayServer::get_singleton();
	if (!label || !label->is_editable() || !is_inside_tree() || !has_focus() || !is_visible_in_tree() || !display->has_feature(DisplayServer::FEATURE_IME)) {
		if (edit_ime_window) close_edit_ime();
		return;
	}
	Window* window = ime_window_for(get_viewport());
	if (!window || !window->has_focus()) { if (edit_ime_window) close_edit_ime(); return; }
	const int32_t id = window->get_window_id();
	if (edit_ime_window != id) {
		if (edit_ime_window) close_edit_ime();
		edit_ime_window = id; display->window_set_ime_active(true, id);
		edit_ime_position.reset();
	}
	const Rect2 caret = p_caret ? *p_caret : edit_caret_rect();
	const Vector2 point = (get_viewport()->get_screen_transform() * get_global_transform_with_canvas()).xform(caret.get_end());
	if (point.is_finite()) {
		const Vector2i position(point);
		if (!edit_ime_position || *edit_ime_position != position) {
			display->window_set_ime_position(position, id);
			edit_ime_position = position;
		}
	}
}

int64_t MarkdownLabelCanvas::edit_selection_source_at(const Vector2& p_position, int64_t p_anchor,
	bool* r_prefer_following) const {
	const int64_t rendered_anchor = layout_document.rendered_offset_at(p_anchor, edit_anchor_source_prefer_following);
	// 选区终点应贴着已选字符一侧，避免跨过未显示的 Markdown 分隔符
	bool prefer_following = true;
	const int64_t source = layout_document.source_at_point(p_position, rendered_anchor, &prefer_following);
	if (r_prefer_following) *r_prefer_following = prefer_following;
	return editor.display_to_source(source);
}

void MarkdownLabelCanvas::flush_edit_drag_selection(const Vector2& p_position) {
	if (!edit_dragging) return;
	bool prefer_following = true;
	const int64_t hit = edit_selection_source_at(p_position, editor.anchor, &prefer_following);
	if (editor.caret == hit && edit_caret_source_prefer_following == prefer_following) return;
	edit_caret_source_prefer_following = prefer_following;
	editor.select(editor.anchor, hit);
	sync_edit_selection(false);
}

std::vector<MarkdownBlock> MarkdownLabelCanvas::composition_layout_blocks() const {
	// 组合期间保留已提交的语法结构，只替换活动范围的字面文本
	if (editor.preedit.is_empty() || cached_blocks.empty()) return {};
	
	std::vector<int64_t> starts{ 0 };
	
	for (int64_t n = 0; n < editor.text.length(); ++n)
		if (editor.text[n] == '\n')
			starts.push_back(n + 1);
	
	const auto source_start = [&](size_t p_index) {
		if (p_index == 0) return int64_t(0);
		if (p_index >= cached_blocks.size()) return editor.text.length();
		const auto& block = cached_blocks[p_index];
		const int line = std::clamp(block.line - (block.type == MARKDOWN_BLOCK_FOOTNOTES ? 0 : 1), 0, int(starts.size()) - 1);
		return starts[line];
		};

	size_t first = 0;
	while (first + 1 < cached_blocks.size() && source_start(first + 1) <= editor.start())
		++first;
	
	size_t last = first;
	while (last + 1 < cached_blocks.size() && source_start(last + 1) < editor.end())
		++last;
	const int32_t delta = int32_t(editor.preedit.count("\n") - editor.selected().count("\n"));
	std::vector<MarkdownBlock> result;
	
	for (size_t n = 0; n < cached_blocks.size(); ++n) {
		if (n > first && n <= last) continue;
		MarkdownBlock block = cached_blocks[n];
		if (n == first && last != first) block.type = MARKDOWN_BLOCK_PARAGRAPH;
		if (n > last) { block.line += delta; block.end_line += delta; }
		result.push_back(std::move(block));
	}
	return result;
}

void MarkdownLabelCanvas::edit_ime_updated() {
	if (!label || !label->is_editable() || !has_focus() || !edit_ime_window) return;
	auto* display = DisplayServer::get_singleton();
	const String next = display->ime_get_text();
	if (editor.preedit.is_empty() && !next.is_empty()) editor.break_merge();
	if (!editor.preedit.is_empty() && next.is_empty()) {
		ime_committing = true; ime_commit_frame = Engine::get_singleton()->get_process_frames();
	}
	const bool preedit_changed = editor.preedit != next;
	editor.preedit = next; editor.preedit_selection = display->ime_get_selection();
	if (preedit_changed) mark_layout_dirty();
	sync_edit_selection();
}

bool MarkdownLabelCanvas::process_edit_input(const Ref<InputEvent>& p_event) {
	rebuild_layout();
	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid()) {
		if (button->get_button_index() != MOUSE_BUTTON_LEFT)
			return false;
		if (button->is_pressed()) {
			bool prefer_following = true;
			const int64_t hit = button->is_shift_pressed()
				? edit_selection_source_at(button->get_position(), editor.anchor, &prefer_following)
				: editor.display_to_source(layout_document.source_at_point(button->get_position(), -1, &prefer_following));
			close_edit_ime();
			const bool selected = hit >= editor.start() && hit < editor.end();
			edit_drag_pending = label->is_drag_and_drop_selection_enabled() && selected && !button->is_shift_pressed() && !button->is_double_click();
			if (!edit_drag_pending) editor.select(button->is_shift_pressed() ? editor.anchor : hit, hit);
			if (!button->is_shift_pressed()) edit_anchor_source_prefer_following = prefer_following;
			edit_caret_source_prefer_following = prefer_following;
			if (button->is_double_click()) {
				if (const auto word = dockit::word_boundary_at(editor.text, hit, dockit::get_project_word_language(), 0, -1, label->get_word_selection_mode())) {
					editor.select(word->start, word->end);
					edit_anchor_source_prefer_following = true;
					edit_caret_source_prefer_following = true;
				}
			}
			edit_preferred_x.reset(); edit_caret_trailing_affinity = false; edit_caret_visual_line = -1;
			edit_active = true; edit_dragging = !edit_drag_pending;
			edit_drag_update_pending = false;
			edit_drag_position = button->get_position();
			if (edit_dragging) layout_document.begin_edit_marker_latch();
			if (!has_focus()) grab_focus();
			sync_edit_selection(false);
		}
		else {
			const bool was_edit_dragging = edit_dragging;
			if (edit_drag_pending && !get_viewport()->gui_is_dragging()) {
				bool prefer_following = true;
				const int64_t hit = editor.display_to_source(layout_document.source_at_point(button->get_position(), -1, &prefer_following));
				edit_anchor_source_prefer_following = prefer_following;
				edit_caret_source_prefer_following = prefer_following;
				editor.select(hit, hit); sync_edit_selection(false);
			}
			edit_drag_pending = false; edit_dragging = false;
			if (was_edit_dragging) {
				edit_drag_update_pending = false;
				bool prefer_following = true;
				const int64_t hit = edit_selection_source_at(button->get_position(), editor.anchor, &prefer_following);
				editor.select(editor.anchor, hit);
				edit_caret_source_prefer_following = prefer_following;
				layout_document.end_edit_marker_latch();
				sync_edit_selection(false);
			}
		}
		accept_event(); return true;
	}
	
	const Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid()) {
		if (html_scrollbar_drag) return false;
		if (edit_dragging) {
			edit_drag_position = motion->get_position();
			edit_drag_update_pending = true;
		}
		set_default_cursor_shape(CURSOR_IBEAM); set_tooltip_text(String());
		accept_event(); return true;
	}

	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed())
		return false;

	const Key code = key->get_keycode();
	const bool shortcut = key->is_ctrl_pressed() || key->is_meta_pressed();
	const bool extend = key->is_shift_pressed();
	if (code == KEY_TAB)
		return false;
	
	if (label->is_shortcut_keys_enabled()) {
		if (key->is_action("ui_text_select_all", true)) { select_all(); accept_event(); return true; }
		if (key->is_action("ui_copy", true) || key->is_action("ui_cut", true)) {
			if (editor.anchor != editor.caret) DisplayServer::get_singleton()->clipboard_set(editor.selected());
			if (key->is_action("ui_cut", true)) apply_edit(editor.replace(String()));
			accept_event(); return true;
		}
		if (key->is_action("ui_paste", true)) { close_edit_ime(); apply_edit(editor.replace(DisplayServer::get_singleton()->clipboard_get())); accept_event(); return true; }
		if (key->is_action("ui_undo", true)) { label->undo(); accept_event(); return true; }
		if (key->is_action("ui_redo", true)) { label->redo(); accept_event(); return true; }
	}

	const char32_t unicode = key->get_unicode();
	const bool text_input = unicode >= 0x20 && unicode != 0x7f && !shortcut;
	const bool ime_result = ime_committing && Engine::get_singleton()->get_process_frames() <= ime_commit_frame + 1;
	
	if (!editor.preedit.is_empty() && !text_input) {
		if (code == KEY_ESCAPE) { close_edit_ime(); sync_edit_selection(); }
		return true;
	}
	if (text_input) {
		const bool composing = !editor.preedit.is_empty() || ime_result;
		if (composing) {
			editor.preedit = String();
			if (!ime_result) editor.break_merge();
			ime_committing = true; ime_commit_frame = Engine::get_singleton()->get_process_frames();
		}
		apply_edit(editor.replace(String::chr(unicode), composing ? 4 : 1)); edit_preferred_x.reset();
		accept_event(); return true;
	}
	
	if (ime_result && (code == KEY_ENTER || code == KEY_KP_ENTER)) {
		accept_event(); return true;
	}

	ime_committing = false;
	int64_t next = editor.caret;
	if (code == KEY_LEFT || code == KEY_RIGHT || code == KEY_BACKSPACE || code == KEY_DELETE) {
		const int direction = code == KEY_LEFT || code == KEY_BACKSPACE ? -1 : 1;
		next = adjacent_grapheme(editor.text, editor.caret, direction);
		if ((code == KEY_LEFT || code == KEY_RIGHT) && !shortcut &&
			(extend || editor.anchor == editor.caret)) {
			const auto& layout = layout_document.get_layout();
			const int64_t rendered_caret = layout_document.rendered_offset_at(editor.caret,
				edit_caret_source_prefer_following);
			const dockit::HTMLCaretPosition current = layout.is_valid()
				? layout->resolve_caret(rendered_caret, edit_caret_trailing_affinity, edit_caret_visual_line)
				: dockit::HTMLCaretPosition();
			const dockit::HTMLCaretPosition moved = layout.is_valid()
				? layout->move_caret_horizontal(rendered_caret, edit_caret_trailing_affinity,
					direction, edit_caret_visual_line)
				: dockit::HTMLCaretPosition();
			if (moved.valid) {
				next = layout_document.source_caret_at_boundary(moved.boundary, direction > 0);
				if (next < 0) next = layout_document.source_caret_at_rendered(moved.text_offset, direction > 0);
				const bool visual_advanced = current.valid && (moved.text_offset != current.text_offset ||
					moved.trailing_affinity != current.trailing_affinity || moved.visual_line != current.visual_line ||
					moved.rect.position != current.rect.position);
				if (next == editor.caret && visual_advanced) next = adjacent_grapheme(editor.text, editor.caret, direction);
				const int64_t adjacent = adjacent_grapheme(editor.text, editor.caret, direction);
				const int64_t hidden_character = direction > 0 ? editor.caret : adjacent;
				const bool crossed_source_gap = direction > 0 ? next > adjacent : next < adjacent;
				if (crossed_source_gap && hidden_character >= 0 && hidden_character < editor.text.length() &&
					!layout_document.is_source_character_visible(hidden_character)) {
					next = adjacent;
				}
				edit_caret_trailing_affinity = moved.trailing_affinity;
				edit_caret_visual_line = moved.visual_line;
				edit_caret_source_prefer_following = direction > 0;
			}
		}
		if (shortcut) {
			const int64_t at = direction < 0 ? std::max<int64_t>(0, editor.caret - 1) : editor.caret;
			if (const auto word = dockit::word_boundary_at(editor.text, at, dockit::get_project_word_language(), 0, -1, label->get_word_selection_mode())) next = direction < 0 ? word->start : word->end;
			edit_caret_source_prefer_following = direction > 0;
		}
		if (code == KEY_BACKSPACE || code == KEY_DELETE) {
			const Vector2i before(editor.anchor, editor.caret);
			if (editor.start() == editor.end()) { editor.anchor = editor.caret; editor.caret = next; }
			apply_edit(editor.replace(String(), code == KEY_BACKSPACE ? 2 : 3, before));
			edit_preferred_x.reset(); accept_event(); return true;
		}
		if (!extend && editor.anchor != editor.caret) {
			next = direction < 0 ? editor.start() : editor.end();
			edit_caret_source_prefer_following = true;
		}
		edit_preferred_x.reset();
		if (!((code == KEY_LEFT || code == KEY_RIGHT) && !shortcut && (extend || editor.anchor == editor.caret))) {
			edit_caret_trailing_affinity = false;
			edit_caret_visual_line = -1;
		}
	}
	else if (code == KEY_HOME || code == KEY_END) {
		if (shortcut) {
			next = code == KEY_HOME ? 0 : editor.text.length();
			edit_caret_source_prefer_following = true;
		}
		else {
			const Rect2 caret = edit_caret_rect();
			next = layout_document.source_at_point(Vector2(code == KEY_HOME ? 0 : get_size().x + 1, caret.get_center().y),
				-1, &edit_caret_source_prefer_following);
		}
		edit_preferred_x.reset(); edit_caret_trailing_affinity = false; edit_caret_visual_line = -1;
	}
	else if (code == KEY_UP || code == KEY_DOWN) {
		const Rect2 caret = edit_caret_rect();
		if (!edit_preferred_x) edit_preferred_x = caret.position.x;
		const auto& layout = layout_document.get_layout();
		const int direction = code == KEY_UP ? -1 : 1;
		const dockit::HTMLCaretPosition moved = layout.is_valid() ? layout->move_caret_vertical(
			layout_document.rendered_offset_at(editor.display_caret(), edit_caret_source_prefer_following), edit_caret_trailing_affinity,
			*edit_preferred_x, direction, edit_caret_visual_line,
			[&](int64_t p_rendered) { return layout_document.has_source_caret_at_rendered(p_rendered); }) : dockit::HTMLCaretPosition();
		if (moved.valid) {
			int64_t image_source = -1;
			const bool has_text_target = moved.visual_line != edit_caret_visual_line;
			const bool moved_to_image = layout_document.inline_image_caret_between(caret.get_center().y,
				moved.rect.get_center().y, *edit_preferred_x, direction, has_text_target, image_source);
			if (moved_to_image) {
				next = image_source;
				edit_caret_trailing_affinity = false;
				edit_caret_visual_line = -1;
				edit_caret_source_prefer_following = direction > 0;
			}
			else {
				next = layout_document.source_caret_at_boundary(moved.boundary, direction > 0);
				if (next < 0) next = layout_document.source_caret_at_rendered(moved.text_offset, direction > 0);
				edit_caret_trailing_affinity = moved.trailing_affinity;
				edit_caret_visual_line = moved.visual_line;
				edit_caret_source_prefer_following = direction > 0;
			}
		}
		else {
			next = layout_document.source_at_point(Vector2(*edit_preferred_x,
				code == KEY_UP ? caret.position.y - 1 : caret.get_end().y + 1), -1, &edit_caret_source_prefer_following);
			edit_caret_trailing_affinity = false; edit_caret_visual_line = -1;
		}
	}
	else if (code == KEY_ENTER || code == KEY_KP_ENTER) {
		apply_edit(editor.replace("\n")); edit_preferred_x.reset(); accept_event(); return true;
	}
	else
		return false;
	if (!extend) edit_anchor_source_prefer_following = edit_caret_source_prefer_following;
	editor.select(extend ? editor.anchor : next, next); edit_active = true; sync_edit_selection();
	accept_event(); return true;
}

bool MarkdownLabelCanvas::_can_drop_data(const Vector2& p_position, const Variant& p_data) const {
	return label && label->is_editable() && label->is_drag_and_drop_selection_enabled() && p_data.get_type() == Variant::STRING;
}

void MarkdownLabelCanvas::_drop_data(const Vector2& p_position, const Variant& p_data) {
	if (!_can_drop_data(p_position, p_data)) return;
	rebuild_layout();
	const int64_t target = layout_document.source_at_point(p_position);
	const bool moving = get_viewport()->gui_get_drag_data() == p_data && edit_drag_pending;
	if (moving) apply_edit(editor.move_range(target));
	else { editor.select(target, target); apply_edit(editor.replace(String(p_data))); }
	edit_drag_pending = false; edit_dragging = false; edit_drag_update_pending = false;
	grab_focus();
}
