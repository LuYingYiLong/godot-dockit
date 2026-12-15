#include "markdown_label.h"
#include "markdown_label_canvas.h"
#include "formats/remote_images.h"

#include "formats/html/markup/html_markup.h"
#include "formats/html/resources/html_resource_paths.h"
#include "formats/html/html_dialog_host_helper.h"
#include "formats/html/elements/html_element.h"
#include "formats/html/layout/html_geometry.h"
#include "formats/html/paint/html_paint_run.h"
#include "formats/word_boundaries.h"

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/editor_settings.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_event_pan_gesture.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/popup_menu.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/resource_uid.hpp>
#include <godot_cpp/classes/style_box_empty.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/style_box_line.hpp>
#include <godot_cpp/classes/text_line.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <algorithm>
#include <climits>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

using namespace godot;

namespace {
	static bool packed_string_array_has(const PackedStringArray& p_array, const StringName& p_name) {
		const String name = String(p_name);
		for (int32_t i = 0; i < p_array.size(); i++) {
			if (p_array[i] == name) {
				return true;
			}
		}
		return false;
	}

	static int32_t get_explicit_theme_constant(Control* p_owner, const StringName& p_type, const StringName& p_name) {
		if (p_owner != nullptr && p_owner->has_theme_constant_override(p_name)) {
			return p_owner->get_theme_constant(p_name, p_type);
		}
		const Ref<Theme> theme = p_owner == nullptr ? Ref<Theme>() : p_owner->get_theme();
		if (theme.is_valid() && packed_string_array_has(theme->get_constant_list(String(p_type)), p_name)) {
			return theme->get_constant(p_name, p_type);
		}
		if (p_owner != nullptr && p_owner->has_theme_constant(p_name, p_type)) {
			return p_owner->get_theme_constant(p_name, p_type);
		}
		return INT_MIN;
	}

	static int32_t get_theme_constant_or(Control* p_owner, const StringName& p_type, const StringName& p_name, int32_t p_default) {
		const int32_t explicit_constant = get_explicit_theme_constant(p_owner, p_type, p_name);
		return explicit_constant != INT_MIN ? explicit_constant : p_default;
	}

	static BitField<TextServer::LineBreakFlag> get_autowrap_trim_mask() {
		return TextServer::BREAK_TRIM_INDENT | TextServer::BREAK_TRIM_START_EDGE_SPACES | TextServer::BREAK_TRIM_END_EDGE_SPACES;
	}
}
// MarkdownLabel
void MarkdownLabel::_bind_methods() {
	// MarkdownLabel 的所见即所得编辑入口暂时停用，保留实现以便后续恢复
	/*
	GDVIRTUAL_BIND(_filter_edit_request, "request");
	GDVIRTUAL_BIND(_handle_edit_command, "command", "arguments");
	*/
	ClassDB::bind_method(D_METHOD("append_text", "delta"), &MarkdownLabel::append_text);
	ClassDB::bind_method(D_METHOD("finish_stream"), &MarkdownLabel::finish_stream);
	ClassDB::bind_method(D_METHOD("clear"), &MarkdownLabel::clear);
	ClassDB::bind_method(D_METHOD("flush_pending_layout"), &MarkdownLabel::flush_pending_layout);
	ClassDB::bind_method(D_METHOD("select_all"), &MarkdownLabel::select_all);
	ClassDB::bind_method(D_METHOD("clear_selection"), &MarkdownLabel::clear_selection);
	ClassDB::bind_method(D_METHOD("get_selected_text"), &MarkdownLabel::get_selected_text);
	ClassDB::bind_method(D_METHOD("search", "text", "flags", "from_line", "from_column"), &MarkdownLabel::search);
	ClassDB::bind_method(D_METHOD("get_link_uri_at_point", "position"), &MarkdownLabel::get_link_uri_at_point);
	ClassDB::bind_method(D_METHOD("activate_link_uri", "uri"), &MarkdownLabel::activate_link_uri);
	ClassDB::bind_method(D_METHOD("has_anchor", "anchor"), &MarkdownLabel::has_anchor);
	ClassDB::bind_method(D_METHOD("get_anchors"), &MarkdownLabel::get_anchors);
	ClassDB::bind_method(D_METHOD("scroll_to_anchor", "anchor", "align"), &MarkdownLabel::scroll_to_anchor, DEFVAL(0.0f));
	ClassDB::bind_method(D_METHOD("scroll_to_search_result", "align"), &MarkdownLabel::scroll_to_search_result, DEFVAL(0.0f));
	ClassDB::bind_method(D_METHOD("get_scroll_offset_for_source_line", "line", "line_count"), &MarkdownLabel::get_scroll_offset_for_source_line);
	ClassDB::bind_method(D_METHOD("get_source_line_at_scroll_offset", "offset", "line_count"), &MarkdownLabel::get_source_line_at_scroll_offset);
	ClassDB::bind_method(D_METHOD("load_markdown_file", "path"), &MarkdownLabel::load_markdown_file);
	ClassDB::bind_method(D_METHOD("refresh"), &MarkdownLabel::refresh);
	ClassDB::bind_method(D_METHOD("get_rendered_block_count"), &MarkdownLabel::get_rendered_block_count);
	ClassDB::bind_method(D_METHOD("get_html_layout"), &MarkdownLabel::get_html_layout);
	ClassDB::bind_method(D_METHOD("get_rendered_html"), &MarkdownLabel::get_rendered_html);
	ClassDB::bind_method(D_METHOD("get_content_height"), &MarkdownLabel::get_content_height);
	ClassDB::bind_method(D_METHOD("get_h_scroll_bar"), &MarkdownLabel::get_h_scroll_bar);
	ClassDB::bind_method(D_METHOD("get_v_scroll_bar"), &MarkdownLabel::get_v_scroll_bar);
	ClassDB::bind_method(D_METHOD("get_menu"), &MarkdownLabel::get_menu);
	ClassDB::bind_method(D_METHOD("is_menu_visible"), &MarkdownLabel::is_menu_visible);
	ClassDB::bind_method(D_METHOD("menu_option", "option"), &MarkdownLabel::menu_option);

	ClassDB::bind_method(D_METHOD("set_markdown_text", "text"), &MarkdownLabel::set_markdown_text);
	ClassDB::bind_method(D_METHOD("get_markdown_text"), &MarkdownLabel::get_markdown_text);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text", PROPERTY_HINT_MULTILINE_TEXT), "set_markdown_text", "get_markdown_text");

	ClassDB::bind_method(D_METHOD("set_access", "access"), &MarkdownLabel::set_access);
	ClassDB::bind_method(D_METHOD("get_access"), &MarkdownLabel::get_access);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "access", PROPERTY_HINT_ENUM, "Resources,User Data,File System"), "set_access", "get_access");

	ClassDB::bind_method(D_METHOD("set_root_subfolder", "root_subfolder"), &MarkdownLabel::set_root_subfolder);
	ClassDB::bind_method(D_METHOD("get_root_subfolder"), &MarkdownLabel::get_root_subfolder);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "root_subfolder", PROPERTY_HINT_DIR), "set_root_subfolder", "get_root_subfolder");

	ClassDB::bind_method(D_METHOD("set_parse_latex", "enabled"), &MarkdownLabel::set_parse_latex);
	ClassDB::bind_method(D_METHOD("is_parsing_latex"), &MarkdownLabel::is_parsing_latex);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "parse_latex"), "set_parse_latex", "is_parsing_latex");

	ClassDB::bind_method(D_METHOD("set_parse_html", "enabled"), &MarkdownLabel::set_parse_html);
	ClassDB::bind_method(D_METHOD("is_parsing_html"), &MarkdownLabel::is_parsing_html);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "parse_html"), "set_parse_html", "is_parsing_html");

	ClassDB::bind_method(D_METHOD("set_html_interaction_enabled", "enabled"), &MarkdownLabel::set_html_interaction_enabled);
	ClassDB::bind_method(D_METHOD("is_html_interaction_enabled"), &MarkdownLabel::is_html_interaction_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "html_interaction_enabled"), "set_html_interaction_enabled", "is_html_interaction_enabled");

	ClassDB::bind_method(D_METHOD("set_parse_gfm", "enabled"), &MarkdownLabel::set_parse_gfm);
	ClassDB::bind_method(D_METHOD("is_parsing_gfm"), &MarkdownLabel::is_parsing_gfm);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "parse_gfm"), "set_parse_gfm", "is_parsing_gfm");

	ClassDB::bind_method(D_METHOD("set_parse_mermaid", "enabled"), &MarkdownLabel::set_parse_mermaid);
	ClassDB::bind_method(D_METHOD("is_parsing_mermaid"), &MarkdownLabel::is_parsing_mermaid);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "parse_mermaid"), "set_parse_mermaid", "is_parsing_mermaid");

	ClassDB::bind_method(D_METHOD("set_stylesheet", "stylesheet"), &MarkdownLabel::set_stylesheet);
	ClassDB::bind_method(D_METHOD("get_stylesheet"), &MarkdownLabel::get_stylesheet);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "stylesheet", PROPERTY_HINT_RESOURCE_TYPE, "CSSStyleSheet"), "set_stylesheet", "get_stylesheet");

	ClassDB::bind_method(D_METHOD("set_extra_font_size", "size"), &MarkdownLabel::set_extra_font_size);
	ClassDB::bind_method(D_METHOD("get_extra_font_size"), &MarkdownLabel::get_extra_font_size);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "extra_font_size", PROPERTY_HINT_RANGE, "0,16"), "set_extra_font_size", "get_extra_font_size");

	/* 暂停 Markdown 所见即所得编辑 API
	ClassDB::bind_method(D_METHOD("insert_text_at_caret", "text"), &MarkdownLabel::insert_text_at_caret);
	ClassDB::bind_method(D_METHOD("delete_selection"), &MarkdownLabel::delete_selection);
	ClassDB::bind_method(D_METHOD("replace_source_range", "from", "to", "text"), &MarkdownLabel::replace_source_range);
	ClassDB::bind_method(D_METHOD("begin_edit_action"), &MarkdownLabel::begin_edit_action);
	ClassDB::bind_method(D_METHOD("end_edit_action"), &MarkdownLabel::end_edit_action);
	ClassDB::bind_method(D_METHOD("get_caret_source_offset"), &MarkdownLabel::get_caret_source_offset);
	ClassDB::bind_method(D_METHOD("set_caret_source_offset", "offset"), &MarkdownLabel::set_caret_source_offset);
	ClassDB::bind_method(D_METHOD("get_caret_rect"), &MarkdownLabel::get_caret_rect);
	ClassDB::bind_method(D_METHOD("ensure_caret_visible"), &MarkdownLabel::ensure_caret_visible);
	ClassDB::bind_method(D_METHOD("get_edit_revision"), &MarkdownLabel::get_edit_revision);
	ClassDB::bind_method(D_METHOD("is_composing"), &MarkdownLabel::is_composing);
	ClassDB::bind_method(D_METHOD("execute_named_edit_command", "command", "arguments"), &MarkdownLabel::execute_named_edit_command, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("undo"), &MarkdownLabel::undo);
	ClassDB::bind_method(D_METHOD("redo"), &MarkdownLabel::redo);
	ClassDB::bind_method(D_METHOD("has_undo"), &MarkdownLabel::has_undo);
	ClassDB::bind_method(D_METHOD("has_redo"), &MarkdownLabel::has_redo);
	ClassDB::bind_method(D_METHOD("select_source", "anchor", "caret"), &MarkdownLabel::select_source);
	ClassDB::bind_method(D_METHOD("get_source_selection"), &MarkdownLabel::get_source_selection);
	ClassDB::bind_method(D_METHOD("get_selected_source_text"), &MarkdownLabel::get_selected_source_text);
	ClassDB::bind_method(D_METHOD("get_edit_context"), &MarkdownLabel::get_edit_context);
	ClassDB::bind_method(D_METHOD("execute_edit_command", "command"), &MarkdownLabel::execute_edit_command);
	ClassDB::bind_method(D_METHOD("can_execute_edit_command", "command"), &MarkdownLabel::can_execute_edit_command);
	ClassDB::bind_method(D_METHOD("set_active_block_source_editing", "enabled"), &MarkdownLabel::set_active_block_source_editing);
	*/

	ClassDB::bind_method(D_METHOD("set_selection_enabled", "enabled"), &MarkdownLabel::set_selection_enabled);
	ClassDB::bind_method(D_METHOD("is_selection_enabled"), &MarkdownLabel::is_selection_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "selection_enabled"), "set_selection_enabled", "is_selection_enabled");

	ClassDB::bind_method(D_METHOD("set_deselect_on_focus_loss_enabled", "enabled"), &MarkdownLabel::set_deselect_on_focus_loss_enabled);
	ClassDB::bind_method(D_METHOD("is_deselect_on_focus_loss_enabled"), &MarkdownLabel::is_deselect_on_focus_loss_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deselect_on_focus_loss_enabled"), "set_deselect_on_focus_loss_enabled", "is_deselect_on_focus_loss_enabled");

	ClassDB::bind_method(D_METHOD("set_drag_and_drop_selection_enabled", "enabled"), &MarkdownLabel::set_drag_and_drop_selection_enabled);
	ClassDB::bind_method(D_METHOD("is_drag_and_drop_selection_enabled"), &MarkdownLabel::is_drag_and_drop_selection_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_and_drop_selection_enabled"), "set_drag_and_drop_selection_enabled", "is_drag_and_drop_selection_enabled");

	/* 暂停 editable 属性，避免从 Inspector 或脚本启用所见即所得编辑
	ClassDB::bind_method(D_METHOD("set_editable", "enabled"), &MarkdownLabel::set_editable);
	ClassDB::bind_method(D_METHOD("is_editable"), &MarkdownLabel::is_editable);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editable"), "set_editable", "is_editable");
	*/

	ClassDB::bind_method(D_METHOD("set_context_menu_enabled", "enabled"), &MarkdownLabel::set_context_menu_enabled);
	ClassDB::bind_method(D_METHOD("is_context_menu_enabled"), &MarkdownLabel::is_context_menu_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "context_menu_enabled"), "set_context_menu_enabled", "is_context_menu_enabled");

	ClassDB::bind_method(D_METHOD("set_shortcut_keys_enabled", "enabled"), &MarkdownLabel::set_shortcut_keys_enabled);
	ClassDB::bind_method(D_METHOD("is_shortcut_keys_enabled"), &MarkdownLabel::is_shortcut_keys_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shortcut_keys_enabled"), "set_shortcut_keys_enabled", "is_shortcut_keys_enabled");

	ClassDB::bind_method(D_METHOD("set_fit_content", "enabled"), &MarkdownLabel::set_fit_content);
	ClassDB::bind_method(D_METHOD("is_fit_content_enabled"), &MarkdownLabel::is_fit_content_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fit_content"), "set_fit_content", "is_fit_content_enabled");

	ClassDB::bind_method(D_METHOD("set_scroll_active", "active"), &MarkdownLabel::set_scroll_active);
	ClassDB::bind_method(D_METHOD("is_scroll_active"), &MarkdownLabel::is_scroll_active);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_active"), "set_scroll_active", "is_scroll_active");

	ClassDB::bind_method(D_METHOD("set_scroll_follow", "follow"), &MarkdownLabel::set_scroll_follow);
	ClassDB::bind_method(D_METHOD("is_scroll_following"), &MarkdownLabel::is_scroll_following);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_following"), "set_scroll_follow", "is_scroll_following");

	ClassDB::bind_method(D_METHOD("set_scroll_follow_visible_characters", "follow"), &MarkdownLabel::set_scroll_follow_visible_characters);
	ClassDB::bind_method(D_METHOD("is_scroll_following_visible_characters"), &MarkdownLabel::is_scroll_following_visible_characters);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_following_visible_characters"), "set_scroll_follow_visible_characters", "is_scroll_following_visible_characters");

	ClassDB::bind_method(D_METHOD("set_soft_break_mode", "mode"), &MarkdownLabel::set_soft_break_mode);
	ClassDB::bind_method(D_METHOD("get_soft_break_mode"), &MarkdownLabel::get_soft_break_mode);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "soft_break_mode", PROPERTY_HINT_ENUM, "Space,Line Break"), "set_soft_break_mode", "get_soft_break_mode");

	ClassDB::bind_method(D_METHOD("set_word_selection_mode", "mode"), &MarkdownLabel::set_word_selection_mode);
	ClassDB::bind_method(D_METHOD("get_word_selection_mode"), &MarkdownLabel::get_word_selection_mode);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "word_selection_mode", PROPERTY_HINT_ENUM, "Auto:0,TextServer:1,Jieba:2"),
		"set_word_selection_mode", "get_word_selection_mode");

	ClassDB::bind_method(D_METHOD("set_autowrap_mode", "autowrap_mode"), &MarkdownLabel::set_autowrap_mode);
	ClassDB::bind_method(D_METHOD("get_autowrap_mode"), &MarkdownLabel::get_autowrap_mode);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_mode", PROPERTY_HINT_ENUM, "Off,Arbitrary,Word,Word (Smart)"), "set_autowrap_mode", "get_autowrap_mode");

	ClassDB::bind_method(D_METHOD("set_autowrap_trim_flags", "autowrap_trim_flags"), &MarkdownLabel::set_autowrap_trim_flags);
	ClassDB::bind_method(D_METHOD("get_autowrap_trim_flags"), &MarkdownLabel::get_autowrap_trim_flags);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_trim_flags", PROPERTY_HINT_FLAGS, "Trim Spaces After Break:64,Trim Spaces Before Break:128"), "set_autowrap_trim_flags", "get_autowrap_trim_flags");

	ADD_GROUP("Markup", "");
	ClassDB::bind_method(D_METHOD("set_source_markup_selection_enabled", "enabled"), &MarkdownLabel::set_source_markup_selection_enabled);
	ClassDB::bind_method(D_METHOD("is_source_markup_selection_enabled"), &MarkdownLabel::is_source_markup_selection_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "source_markup_selection_enabled"),
		"set_source_markup_selection_enabled", "is_source_markup_selection_enabled");

	ADD_GROUP("Streaming", "");
	ClassDB::bind_method(D_METHOD("set_streaming_enabled", "enabled"), &MarkdownLabel::set_streaming_enabled);
	ClassDB::bind_method(D_METHOD("is_streaming_enabled"), &MarkdownLabel::is_streaming_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "streaming_enabled"), "set_streaming_enabled", "is_streaming_enabled");

	ClassDB::bind_method(D_METHOD("set_max_unstable_lines", "lines"), &MarkdownLabel::set_max_unstable_lines);
	ClassDB::bind_method(D_METHOD("get_max_unstable_lines"), &MarkdownLabel::get_max_unstable_lines);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_unstable_lines", PROPERTY_HINT_RANGE, "1,256"), "set_max_unstable_lines", "get_max_unstable_lines");

	ClassDB::bind_method(D_METHOD("set_deferred_layout_enabled", "enabled"), &MarkdownLabel::set_deferred_layout_enabled);
	ClassDB::bind_method(D_METHOD("is_deferred_layout_enabled"), &MarkdownLabel::is_deferred_layout_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deferred_layout_enabled"), "set_deferred_layout_enabled", "is_deferred_layout_enabled");

	ClassDB::bind_method(D_METHOD("set_layout_flush_interval_msec", "msec"), &MarkdownLabel::set_layout_flush_interval_msec);
	ClassDB::bind_method(D_METHOD("get_layout_flush_interval_msec"), &MarkdownLabel::get_layout_flush_interval_msec);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layout_flush_interval_msec", PROPERTY_HINT_RANGE, "1,1000,1"), "set_layout_flush_interval_msec", "get_layout_flush_interval_msec");

	ADD_SIGNAL(MethodInfo("link_pressed", PropertyInfo(Variant::STRING, "uri")));
	ADD_SIGNAL(MethodInfo("text_changed"));
	/* 暂停仅供所见即所得编辑使用的信号
	ADD_SIGNAL(MethodInfo("text_edited"));
	ADD_SIGNAL(MethodInfo("caret_changed", PropertyInfo(Variant::INT, "offset")));
	ADD_SIGNAL(MethodInfo("selection_changed", PropertyInfo(Variant::INT, "anchor"), PropertyInfo(Variant::INT, "caret")));
	ADD_SIGNAL(MethodInfo("edit_context_changed", PropertyInfo(Variant::DICTIONARY, "context")));
	ADD_SIGNAL(MethodInfo("undo_redo_state_changed", PropertyInfo(Variant::BOOL, "can_undo"), PropertyInfo(Variant::BOOL, "can_redo")));
	ADD_SIGNAL(MethodInfo("edit_committed", PropertyInfo(Variant::OBJECT, "change", PROPERTY_HINT_RESOURCE_TYPE, "MarkdownEditChange")));
	ADD_SIGNAL(MethodInfo("composition_started"));
	ADD_SIGNAL(MethodInfo("composition_updated", PropertyInfo(Variant::STRING, "text"), PropertyInfo(Variant::VECTOR2I, "selection")));
	ADD_SIGNAL(MethodInfo("composition_ended", PropertyInfo(Variant::BOOL, "canceled")));
	*/
	ADD_SIGNAL(MethodInfo("render_warning", PropertyInfo(Variant::STRING, "message"), PropertyInfo(Variant::INT, "line")));
	ADD_SIGNAL(MethodInfo("extra_font_size_changed", PropertyInfo(Variant::INT, "font_size")));

	BIND_ENUM_CONSTANT(SOFT_BREAK_SPACE);
	BIND_ENUM_CONSTANT(SOFT_BREAK_LINE_BREAK);

	BIND_ENUM_CONSTANT(MENU_COPY);
	BIND_ENUM_CONSTANT(MENU_SELECT_ALL);
	/* 暂停所见即所得编辑菜单命令
	BIND_ENUM_CONSTANT(MENU_CUT);
	BIND_ENUM_CONSTANT(MENU_PASTE);
	BIND_ENUM_CONSTANT(MENU_UNDO);
	BIND_ENUM_CONSTANT(MENU_REDO);
	*/
	BIND_ENUM_CONSTANT(MENU_MAX);

	BIND_ENUM_CONSTANT(ACCESS_RESOURCES);
	BIND_ENUM_CONSTANT(ACCESS_USER_DATA);
	BIND_ENUM_CONSTANT(ACCESS_FILE_SYSTEM);

	BIND_ENUM_CONSTANT(WORD_SELECTION_MODE_AUTO);
	BIND_ENUM_CONSTANT(WORD_SELECTION_MODE_TEXT_SERVER);
	BIND_ENUM_CONSTANT(WORD_SELECTION_MODE_JIEBA);

	/* 暂停表格结构编辑命令常量
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_INSERT_ROW_ABOVE);
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_INSERT_ROW_BELOW);
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_DELETE_ROW);
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_INSERT_COLUMN_LEFT);
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_INSERT_COLUMN_RIGHT);
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_DELETE_COLUMN);
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_ALIGN_LEFT);
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_ALIGN_CENTER);
	BIND_ENUM_CONSTANT(EDIT_COMMAND_TABLE_ALIGN_RIGHT);
	*/
}

void MarkdownLabel::_validate_property(PropertyInfo& p_property) const {
	if (p_property.name == StringName("word_selection_mode")) {
		p_property.hint_string = dockit::get_word_selection_mode_hint();
	}
}

void MarkdownLabel::ensure_controls() {
	if (scroll_container != nullptr) {
		return;
	}

	set_theme_type_variation("MarkdownLabel");

	scroll_container = memnew(ScrollContainer);
	scroll_container->set_name("_MarkdownScroll");
	scroll_container->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	scroll_container->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	scroll_container->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	scroll_container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(scroll_container, false, Node::INTERNAL_MODE_BACK);
	VScrollBar* v_scroll = scroll_container->get_v_scroll_bar();
	if (v_scroll != nullptr) {
		v_scroll->connect("value_changed", callable_mp(this, &MarkdownLabel::on_scroll_value_changed));
	}
	HScrollBar* h_scroll = scroll_container->get_h_scroll_bar();
	if (h_scroll != nullptr) {
		h_scroll->connect("value_changed", callable_mp(this, &MarkdownLabel::on_scroll_value_changed));
	}

	margin_container = memnew(MarginContainer);
	margin_container->set_name("_MarkdownMargin");
	margin_container->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	margin_container->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	margin_container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	scroll_container->add_child(margin_container, false, Node::INTERNAL_MODE_BACK);

	canvas = memnew(MarkdownLabelCanvas);
	canvas->set_name("_MarkdownCanvas");
	canvas->set_label(this);
	canvas->set_focus_mode(Control::FOCUS_CLICK);
	canvas->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	canvas->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	canvas->set_custom_minimum_size(Vector2(0.0, 1.0));
	canvas->set_streaming_enabled(streaming_enabled);
	canvas->set_max_unstable_lines(max_unstable_lines);
	canvas->set_deferred_layout_enabled(deferred_layout_enabled);
	canvas->set_layout_flush_interval_msec(layout_flush_interval_msec);
	canvas->set_markdown_text(raw_text);
	margin_container->add_child(canvas, false, Node::INTERNAL_MODE_BACK);
	margin_container->connect("gui_input", callable_mp(canvas, &MarkdownLabelCanvas::on_margin_gui_input));

	apply_theme_settings();
	apply_scroll_settings();
}

void MarkdownLabel::on_scroll_value_changed(double p_value) {
	(void)p_value;
	update_scroll_following();
	if (canvas != nullptr) {
		canvas->pressed_html_link = 0;
		canvas->pressed_blank = false;
		canvas->queue_pointer_update();
		canvas->queue_redraw();
	}
}

void MarkdownLabel::apply_theme_settings() {
	if (margin_container == nullptr) {
		return;
	}

	margin_container->add_theme_constant_override("margin_left", get_theme_constant_or(this, "MarkdownLabel", "margin_left", 16));
	margin_container->add_theme_constant_override("margin_top", get_theme_constant_or(this, "MarkdownLabel", "margin_top", 16));
	margin_container->add_theme_constant_override("margin_right", get_theme_constant_or(this, "MarkdownLabel", "margin_right", 16));
	margin_container->add_theme_constant_override("margin_bottom", get_theme_constant_or(this, "MarkdownLabel", "margin_bottom", 0));
	if (fit_content) {
		update_minimum_size();
	}
}

void MarkdownLabel::apply_scroll_settings() {
	if (scroll_container == nullptr) {
		return;
	}

	scroll_container->set_vertical_scroll_mode(scroll_active ? ScrollContainer::SCROLL_MODE_AUTO : ScrollContainer::SCROLL_MODE_DISABLED);
}

void MarkdownLabel::update_scroll_following() {
	if (!scroll_follow) {
		scroll_following = false;
		return;
	}

	if (scroll_container == nullptr) {
		scroll_following = true;
		return;
	}

	VScrollBar* v_scroll = scroll_container->get_v_scroll_bar();
	if (v_scroll == nullptr || !v_scroll->is_visible_in_tree()) {
		scroll_following = true;
		return;
	}

	scroll_following = v_scroll->get_value() > (v_scroll->get_max() - v_scroll->get_page() - 1.0);
}

void MarkdownLabel::scroll_to_following() {
	if (!scroll_follow || !scroll_following || scroll_container == nullptr || canvas == nullptr) {
		return;
	}

	const float target_height = canvas->get_content_height();
	scroll_container->call_deferred("set_deferred", "scroll_vertical", static_cast<int32_t>(target_height));
}

void MarkdownLabel::_notification(int p_what) {
	if (p_what == NOTIFICATION_POSTINITIALIZE || p_what == NOTIFICATION_POST_ENTER_TREE) {
		ensure_controls();
	}

	if (p_what == NOTIFICATION_READY) {
		refresh();
	}
	if (p_what == NOTIFICATION_RESIZED && canvas != nullptr && !fit_content) {
		canvas->mark_layout_dirty();
	}

	if (p_what == NOTIFICATION_THEME_CHANGED) {
		apply_theme_settings();
		if (canvas != nullptr) {
			refresh();
		}
	}
}

Vector2 MarkdownLabel::_get_minimum_size() const {
	if (!fit_content) {
		return Vector2();
	}

	Control* self = const_cast<MarkdownLabel*>(this);
	const int32_t top = get_theme_constant_or(self, "MarkdownLabel", "margin_top", 16);
	const int32_t bottom = get_theme_constant_or(self, "MarkdownLabel", "margin_bottom", 0);
	const float text_height = canvas == nullptr ? 1.0f : canvas->get_content_height();
	return Vector2(0.0f, text_height + top + bottom);
}

void MarkdownLabel::set_markdown_text(const String& p_text) {
	set_markdown_source(p_text, String());
}

void MarkdownLabel::set_markdown_source(const String& p_text, const String& p_source_path) {
	source_path = p_source_path;
	update_scroll_following();
	raw_text = editable ? dockit::MarkdownEditController::normalize(p_text) : p_text;
	if (canvas != nullptr) {
		canvas->set_markdown_text(raw_text);
	}
	notify_canvas_layout_changed();
	emit_signal("text_changed");
}

String MarkdownLabel::get_resource_base_dir() const {
	return dockit::resolve_html_resource_base_dir(access, root_subfolder, source_path);
}

void MarkdownLabel::set_stylesheet(const Ref<CSSStyleSheet>& p_stylesheet) {
	if (stylesheet == p_stylesheet) return;
	const Callable changed = callable_mp(this, &MarkdownLabel::refresh);
	if (stylesheet.is_valid() && stylesheet->is_connected("changed", changed)) stylesheet->disconnect("changed", changed);
	stylesheet = p_stylesheet;
	if (stylesheet.is_valid()) stylesheet->connect("changed", changed);
	refresh();
}

Ref<CSSStyleSheet> MarkdownLabel::get_stylesheet() const { return stylesheet; }

void MarkdownLabel::set_soft_break_mode(SoftBreakMode p_mode) {
	ERR_FAIL_COND(p_mode != SOFT_BREAK_SPACE && p_mode != SOFT_BREAK_LINE_BREAK);
	if (soft_break_mode == p_mode) return;
	soft_break_mode = p_mode;
	if (canvas != nullptr) { if (editable) canvas->mark_layout_dirty(); else canvas->set_markdown_text(raw_text); }
	notify_canvas_layout_changed();
}

MarkdownLabel::SoftBreakMode MarkdownLabel::get_soft_break_mode() const {
	return soft_break_mode;
}

void MarkdownLabel::set_parse_html(bool p_enabled) {
	if (parse_html == p_enabled) {
		return;
	}
	parse_html = p_enabled;
	if (canvas != nullptr) {
		if (editable) canvas->mark_layout_dirty();
		else canvas->set_markdown_text(raw_text);
	}
	notify_canvas_layout_changed();
}

bool MarkdownLabel::is_parsing_html() const {
	return parse_html;
}

void MarkdownLabel::set_html_interaction_enabled(bool p_enabled) {
	if (html_interaction_enabled == p_enabled) return;
	html_interaction_enabled = p_enabled;
	if (canvas != nullptr) {
		if (!p_enabled) {
			canvas->html_interaction.cancel();
			canvas->html_interaction.blur();
			canvas->touch_layout.unref();
			canvas->touch_layout_origin = {};
			canvas->touch_pointer_id = -1;
		}
		bool has_html_focusable = false;
		canvas->html_interaction.refresh_focus_order(has_html_focusable);
		canvas->set_focus_mode(editable || (p_enabled && has_html_focusable) ? Control::FOCUS_ALL : Control::FOCUS_CLICK);
		canvas->queue_pointer_update();
	}
}

bool MarkdownLabel::is_html_interaction_enabled() const {
	return html_interaction_enabled;
}

String MarkdownLabel::get_markdown_text() const {
	return raw_text;
}

void MarkdownLabel::set_parse_latex(bool p_enabled) {
	if (parse_latex == p_enabled) {
		return;
	}
	parse_latex = p_enabled;
	if (canvas != nullptr) {
		if (editable) canvas->mark_layout_dirty();
		else canvas->set_markdown_text(raw_text);
	}
	notify_canvas_layout_changed();
}

bool MarkdownLabel::is_parsing_latex() const {
	return parse_latex;
}

void MarkdownLabel::set_parse_gfm(bool p_enabled) {
	if (parse_gfm == p_enabled) {
		return;
	}
	parse_gfm = p_enabled;
	if (canvas != nullptr) {
		if (editable) canvas->mark_layout_dirty();
		else canvas->set_markdown_text(raw_text);
	}
	notify_canvas_layout_changed();
}

bool MarkdownLabel::is_parsing_gfm() const {
	return parse_gfm;
}

void MarkdownLabel::set_parse_mermaid(bool p_enabled) {
	if (parse_mermaid == p_enabled) {
		return;
	}
	parse_mermaid = p_enabled;
	if (canvas != nullptr) {
		canvas->mark_layout_dirty();
	}
	notify_canvas_layout_changed();
}

bool MarkdownLabel::is_parsing_mermaid() const {
	return parse_mermaid;
}


void MarkdownLabel::set_access(int32_t p_access) {
	if (p_access < ACCESS_RESOURCES || p_access > ACCESS_FILE_SYSTEM || access == p_access) return;
	access = p_access;
	if (canvas != nullptr) {
		canvas->mark_layout_dirty();
	}
	notify_canvas_layout_changed();
}

int32_t MarkdownLabel::get_access() const {
	return access;
}

void MarkdownLabel::set_root_subfolder(const String& p_root_subfolder) {
	if (root_subfolder == p_root_subfolder) return;
	root_subfolder = p_root_subfolder;
	if (canvas != nullptr) {
		canvas->mark_layout_dirty();
	}
	notify_canvas_layout_changed();
}

String MarkdownLabel::get_root_subfolder() const {
	return root_subfolder;
}

void MarkdownLabel::append_text(const String& p_delta) {
	ensure_controls();
	update_scroll_following();

	raw_text += editable ? dockit::MarkdownEditController::normalize(p_delta) : p_delta;
	canvas->set_streaming_enabled(streaming_enabled);
	canvas->set_max_unstable_lines(max_unstable_lines);
	canvas->set_deferred_layout_enabled(deferred_layout_enabled);
	canvas->set_layout_flush_interval_msec(layout_flush_interval_msec);
	canvas->append_text_incremental(editable ? dockit::MarkdownEditController::normalize(p_delta) : p_delta);
	if (!deferred_layout_enabled || !streaming_enabled) {
		notify_canvas_layout_changed();
	}
	emit_signal("text_changed");
}

void MarkdownLabel::finish_stream() {
	update_scroll_following();

	if (canvas != nullptr) {
		canvas->finish_stream();
	}
	notify_canvas_layout_changed();
}

void MarkdownLabel::clear() {
	raw_text = String();
	if (canvas != nullptr) {
		canvas->clear_document();
	}
	if (scroll_follow) {
		scroll_following = true;
	}
	notify_canvas_layout_changed();
	emit_signal("text_changed");
}

void MarkdownLabel::set_streaming_enabled(bool p_enabled) {
	streaming_enabled = p_enabled;
	if (canvas != nullptr) {
		canvas->set_streaming_enabled(p_enabled);
	}
}

bool MarkdownLabel::is_streaming_enabled() const {
	return streaming_enabled;
}

void MarkdownLabel::set_max_unstable_lines(int32_t p_lines) {
	max_unstable_lines = p_lines;
	if (canvas != nullptr) {
		canvas->set_max_unstable_lines(p_lines);
	}
}

int32_t MarkdownLabel::get_max_unstable_lines() const {
	return max_unstable_lines;
}

void MarkdownLabel::set_deferred_layout_enabled(bool p_enabled) {
	if (deferred_layout_enabled == p_enabled) {
		return;
	}

	deferred_layout_enabled = p_enabled;
	if (canvas != nullptr) {
		canvas->set_deferred_layout_enabled(p_enabled);
	}
}

bool MarkdownLabel::is_deferred_layout_enabled() const {
	return deferred_layout_enabled;
}

void MarkdownLabel::set_layout_flush_interval_msec(int32_t p_msec) {
	layout_flush_interval_msec = std::max<int32_t>(1, std::min<int32_t>(p_msec, 1000));
	if (canvas != nullptr) {
		canvas->set_layout_flush_interval_msec(layout_flush_interval_msec);
	}
}

int32_t MarkdownLabel::get_layout_flush_interval_msec() const {
	return layout_flush_interval_msec;
}

bool MarkdownLabel::flush_pending_layout() {
	if (canvas == nullptr) {
		return false;
	}
	return canvas->flush_pending_layout();
}

void MarkdownLabel::set_fit_content(bool p_enabled) {
	if (fit_content == p_enabled) {
		return;
	}

	fit_content = p_enabled;
	refresh();
	update_minimum_size();
}

bool MarkdownLabel::is_fit_content_enabled() const {
	return fit_content;
}

void MarkdownLabel::set_scroll_active(bool p_active) {
	if (scroll_active == p_active) {
		return;
	}

	scroll_active = p_active;
	apply_scroll_settings();
	queue_redraw();
	if (canvas != nullptr) {
		canvas->queue_redraw();
	}
}

bool MarkdownLabel::is_scroll_active() const {
	return scroll_active;
}

void MarkdownLabel::set_scroll_follow(bool p_follow) {
	scroll_follow = p_follow;
	if (scroll_follow) {
		if (scroll_container == nullptr) {
			scroll_following = true;
		}
		else {
			VScrollBar* v_scroll = scroll_container->get_v_scroll_bar();
			scroll_following = v_scroll == nullptr || !v_scroll->is_visible_in_tree() || v_scroll->get_value() > (v_scroll->get_max() - v_scroll->get_page() - 1.0);
		}
	}
	else {
		scroll_following = false;
	}
}

bool MarkdownLabel::is_scroll_following() const {
	return scroll_follow;
}

void MarkdownLabel::set_scroll_follow_visible_characters(bool p_follow) {
	scroll_follow_visible_characters = p_follow;
}

bool MarkdownLabel::is_scroll_following_visible_characters() const {
	return scroll_follow_visible_characters;
}

void MarkdownLabel::set_autowrap_mode(TextServer::AutowrapMode p_mode) {
	if (autowrap_mode == p_mode) {
		return;
	}

	autowrap_mode = p_mode;
	if (canvas != nullptr) {
		canvas->mark_layout_dirty();
	}
	update_minimum_size();
}

TextServer::AutowrapMode MarkdownLabel::get_autowrap_mode() const {
	return autowrap_mode;
}

void MarkdownLabel::set_autowrap_trim_flags(BitField<TextServer::LineBreakFlag> p_flags) {
	const BitField<TextServer::LineBreakFlag> trimmed_flags = p_flags & get_autowrap_trim_mask();
	if (autowrap_flags_trim == trimmed_flags) {
		return;
	}

	autowrap_flags_trim = trimmed_flags;
	if (canvas != nullptr) {
		canvas->mark_layout_dirty();
	}
	update_minimum_size();
}

BitField<TextServer::LineBreakFlag> MarkdownLabel::get_autowrap_trim_flags() const {
	return autowrap_flags_trim;
}

void MarkdownLabel::set_extra_font_size(int32_t p_extra) {
	extra_font_size = std::max<int32_t>(0, std::min<int32_t>(p_extra, 16));
	emit_signal("extra_font_size_changed", extra_font_size);
	if (canvas != nullptr) {
		canvas->mark_layout_dirty();
	}
}

int32_t MarkdownLabel::get_extra_font_size() const {
	return extra_font_size;
}

void MarkdownLabel::set_selection_enabled(bool p_enabled) {
	selection_enabled = p_enabled;
	if (canvas != nullptr) canvas->queue_pointer_update();
}

bool MarkdownLabel::is_selection_enabled() const {
	return selection_enabled;
}

void MarkdownLabel::set_source_markup_selection_enabled(bool p_enabled) {
	if (source_markup_selection_enabled == p_enabled) return;
	source_markup_selection_enabled = p_enabled;
	if (canvas != nullptr) {
		if (!editable) { canvas->cached_blocks.clear(); canvas->parser_state.reset(); }
		canvas->mark_layout_dirty();
	}
}

bool MarkdownLabel::is_source_markup_selection_enabled() const {
	return source_markup_selection_enabled;
}

void MarkdownLabel::set_word_selection_mode(WordSelectionMode p_mode) {
	if (p_mode < WORD_SELECTION_MODE_AUTO || p_mode > WORD_SELECTION_MODE_JIEBA) p_mode = WORD_SELECTION_MODE_AUTO;
	if (word_selection_mode == p_mode) return;
	word_selection_mode = p_mode;
	notify_property_list_changed();
}

MarkdownLabel::WordSelectionMode MarkdownLabel::get_word_selection_mode() const {
	return word_selection_mode;
}

void MarkdownLabel::set_deselect_on_focus_loss_enabled(bool p_enabled) {
	deselect_on_focus_loss_enabled = p_enabled;
}

bool MarkdownLabel::is_deselect_on_focus_loss_enabled() const {
	return deselect_on_focus_loss_enabled;
}

void MarkdownLabel::set_drag_and_drop_selection_enabled(bool p_enabled) {
	drag_and_drop_selection_enabled = p_enabled;
}

bool MarkdownLabel::is_drag_and_drop_selection_enabled() const {
	return drag_and_drop_selection_enabled;
}

void MarkdownLabel::set_context_menu_enabled(bool p_enabled) {
	context_menu_enabled = p_enabled;
}

bool MarkdownLabel::is_context_menu_enabled() const {
	return context_menu_enabled;
}

void MarkdownLabel::set_shortcut_keys_enabled(bool p_enabled) {
	shortcut_keys_enabled = p_enabled;
}

bool MarkdownLabel::is_shortcut_keys_enabled() const {
	return shortcut_keys_enabled;
}

PopupMenu* MarkdownLabel::get_menu() {
	ensure_controls();
	return canvas->get_menu();
}

bool MarkdownLabel::is_menu_visible() const {
	if (canvas == nullptr) {
		return false;
	}
	return canvas->is_menu_visible();
}

void MarkdownLabel::menu_option(int p_option) {
	if (canvas == nullptr) {
		return;
	}
	canvas->menu_option(p_option);
}

void MarkdownLabel::select_all() {
	ensure_controls();
	canvas->select_all();
}

void MarkdownLabel::clear_selection() {
	if (canvas != nullptr) {
		canvas->clear_selection();
	}
}

String MarkdownLabel::get_selected_text() const {
	if (canvas == nullptr) {
		return String();
	}
	return canvas->get_selected_text();
}

Vector2i MarkdownLabel::search(const String& p_text, int32_t p_flags, int32_t p_from_line, int32_t p_from_column) {
	ensure_controls();
	return canvas->search(p_text, p_flags, p_from_line, p_from_column);
}

String MarkdownLabel::get_link_uri_at_point(const Vector2& p_position) {
	ensure_controls();
	return canvas->get_link_uri_at_point(p_position);
}

void MarkdownLabel::activate_link_uri(const String& p_uri) {
	if (p_uri.begins_with("#")) {
		scroll_to_anchor(dockit::decode_html_fragment(p_uri.substr(1)));
	}
	emit_signal("link_pressed", p_uri);
}

bool MarkdownLabel::has_anchor(const String& p_anchor) const {
	if (canvas == nullptr) {
		return false;
	}
	return canvas->has_anchor(p_anchor);
}

PackedStringArray MarkdownLabel::get_anchors() const {
	if (canvas == nullptr) {
		return PackedStringArray();
	}
	return canvas->get_anchors();
}

bool MarkdownLabel::scroll_to_anchor(const String& p_anchor, float p_align) {
	ensure_controls();
	if (scroll_container == nullptr || canvas == nullptr) {
		return false;
	}

	const float offset = canvas->get_anchor_offset(p_anchor);
	if (offset < 0.0f) {
		return false;
	}

	ScrollContainer* target_scroll = scroll_container;
	float target_offset = canvas->scroll_to_html_anchor(p_anchor, p_align).value_or(offset);
	if (is_inside_tree() && (fit_content || !scroll_active)) {
		Control* child = this;
		for (Control* parent = get_parent_control(); parent; parent = parent->get_parent_control()) {
			auto* ancestor = Object::cast_to<ScrollContainer>(parent);
			if (ancestor && ancestor->get_vertical_scroll_mode() != ScrollContainer::SCROLL_MODE_DISABLED) {
				target_scroll = ancestor;
				// Measure from the scrollable child so a deferred container sort cannot affect the offset.
				const Vector2 target = canvas->get_global_transform_with_canvas().xform(Vector2(0.0f, target_offset));
				const Vector2 origin = child->get_global_transform_with_canvas().get_origin();
				target_offset = ancestor->get_global_transform_with_canvas().affine_inverse().basis_xform(target - origin).y;
				break;
			}
			child = parent;
		}
	}
	VScrollBar* v_scroll = target_scroll->get_v_scroll_bar();
	const float align = std::isfinite(p_align) ? std::clamp(p_align, 0.0f, 1.0f) : 0.0f;
	v_scroll->set_value(target_offset - v_scroll->get_page() * align);
	return true;
}

bool MarkdownLabel::scroll_to_search_result(float p_align) {
	ensure_controls();
	if (scroll_container == nullptr || canvas == nullptr) {
		return false;
	}

	const float y = canvas->get_search_result_y();
	if (y < 0.0f) {
		return false;
	}

	VScrollBar* v_scroll = scroll_container->get_v_scroll_bar();
	if (v_scroll == nullptr) {
		return false;
	}

	const float viewport_height = scroll_container->get_size().y;
	const float target = std::max<float>(0.0f, y - viewport_height * p_align);
	v_scroll->set_value(std::min<float>(target, v_scroll->get_max() - v_scroll->get_page()));
	return true;
}

double MarkdownLabel::get_scroll_offset_for_source_line(double p_line, int32_t p_line_count) {
	return canvas ? canvas->get_offset_for_source_line(p_line, p_line_count) : 0.0;
}

double MarkdownLabel::get_source_line_at_scroll_offset(double p_offset, int32_t p_line_count) {
	return canvas ? canvas->get_source_line_at_offset(p_offset, p_line_count) : 0.0;
}

Error MarkdownLabel::load_markdown_file(const String& p_path) {
	const String path = ProjectSettings::get_singleton()->localize_path(ResourceUID::ensure_path(p_path));
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::READ);
	if (file.is_null()) {
		return ERR_FILE_CANT_OPEN;
	}

	const String content = file->get_as_text();
	file->close();

	set_markdown_source(content, path);
	return OK;
}

void MarkdownLabel::refresh() {
	if (canvas != nullptr) {
		canvas->mark_layout_dirty();
	}
}

void MarkdownLabel::notify_canvas_layout_changed() {
	if (fit_content) {
		update_minimum_size();
	}
	scroll_to_following();
}

int32_t MarkdownLabel::get_rendered_block_count() const {
	if (canvas == nullptr) {
		return 0;
	}
	return canvas->get_rendered_block_count();
}

Ref<HTMLLayout> MarkdownLabel::get_html_layout() const {
	return canvas == nullptr ? Ref<HTMLLayout>() : canvas->get_html_layout();
}

String MarkdownLabel::get_rendered_html() const {
	return canvas == nullptr ? String() : canvas->get_rendered_html();
}

float MarkdownLabel::get_content_height() const {
	if (canvas == nullptr) {
		return 1.0f;
	}
	return canvas->get_content_height();
}

HScrollBar* MarkdownLabel::get_h_scroll_bar() const {
	if (scroll_container == nullptr) {
		return nullptr;
	}
	return scroll_container->get_h_scroll_bar();
}

VScrollBar* MarkdownLabel::get_v_scroll_bar() const {
	if (scroll_container == nullptr) {
		return nullptr;
	}
	return scroll_container->get_v_scroll_bar();
}
