#include "html_edit_controller.h"

#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>

#include <algorithm>

using namespace godot;

std::optional<dockit::HTMLEditIntent> dockit::HTMLEditController::intent_from_key(const InputEventKey& p_key) {
	if (!p_key.is_pressed()) return std::nullopt;
	const Key key = p_key.get_keycode() != KEY_NONE ? p_key.get_keycode() : p_key.get_physical_keycode();
	const bool command = p_key.is_ctrl_pressed() || p_key.is_meta_pressed();
	if (p_key.is_alt_pressed() && !command) return std::nullopt;
	if (command) {
		if (key == KEY_V) return HTMLEditIntent{ StringName("insertFromPaste"), {} };
		return std::nullopt;
	}
	if (key == KEY_BACKSPACE) return HTMLEditIntent{ StringName("deleteContentBackward"), {} };
	if (key == KEY_DELETE) return HTMLEditIntent{ StringName("deleteContentForward"), {} };
	if (key == KEY_ENTER || key == KEY_KP_ENTER) {
		return HTMLEditIntent{ p_key.is_shift_pressed() ? StringName("insertLineBreak") : StringName("insertParagraph"), {} };
	}
	const char32_t codepoint = p_key.get_unicode();
	if (codepoint < 0x20 || codepoint == 0x7f) return std::nullopt;
	return HTMLEditIntent{ StringName("insertText"), String::chr(codepoint) };
}

int64_t dockit::HTMLEditController::adjacent_grapheme(const String& p_text, int64_t p_offset, int p_direction,
	const String& p_language) {
	const int64_t offset = std::clamp<int64_t>(p_offset, 0, p_text.length());
	const Ref<TextServer> server = TextServerManager::get_singleton()->get_primary_interface();
	if (server.is_null()) return std::clamp<int64_t>(offset + (p_direction < 0 ? -1 : 1), 0, p_text.length());
	const PackedInt32Array breaks = server->string_get_character_breaks(p_text, p_language);
	if (p_direction < 0) {
		for (int64_t index = breaks.size(); index > 0; --index) {
			if (breaks[index - 1] < offset) return breaks[index - 1];
		}
		return 0;
	}
	for (const int32_t boundary : breaks) {
		if (boundary > offset) return boundary;
	}
	return p_text.length();
}
