#pragma once

#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include <optional>

namespace dockit {

struct HTMLEditIntent {
	godot::StringName input_type;
	godot::String data;
};

// 在不同编辑宿主之间共享按键语义和文本边界规则
class HTMLEditController {
public:
	static std::optional<HTMLEditIntent> intent_from_key(const godot::InputEventKey& p_key);
	static int64_t adjacent_grapheme(const godot::String& p_text, int64_t p_offset, int p_direction,
		const godot::String& p_language = {});
};

}
