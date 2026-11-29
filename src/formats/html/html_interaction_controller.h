#pragma once

#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <optional>

class HTMLElement;
class HTMLLayout;

namespace dockit {

	enum class HTMLHoverUpdate;

	struct HTMLPointerInput {
		godot::Vector2 position;
		int button = 0;
		int buttons = 0;
		int detail = 0;
		int pointer_id = 0;
		int pointer_kind = 0;
		bool primary = true;
		bool shift = false;
		bool ctrl = false;
		bool alt = false;
		bool meta = false;
	};

	bool dispatch_html_pointer_event(
		HTMLLayout& p_layout,
		const godot::StringName& p_type,
		const godot::Ref<HTMLElement>& p_target,
		const HTMLPointerInput& p_input,
		bool p_cancelable,
		const godot::Ref<HTMLElement>& p_related_target = {}
	);																							// 派发 HTML 指针或鼠标事件并遵循指针捕获
	void dispatch_html_hover_events(
		HTMLLayout& p_layout,
		const godot::TypedArray<HTMLElement>& p_previous,
		const godot::Vector2& p_position
	);																							// 派发 HTML 布局中的悬停事件并同步 related_target
	bool dispatch_html_key_event(
		HTMLLayout& p_layout,
		const godot::StringName& p_type,
		const godot::Ref<HTMLElement>& p_target,
		const godot::InputEventKey& p_event
	);																							// 将 Godot 键盘输入派发为 DOM 键盘事件

	// 跨宿主保存按下目标，HTML 默认动作始终由同一个 DOM 事件路径决定
	class HTMLInteractionController {
	public:
		struct ReleaseResult {
			bool handled = false;
			bool clicked = false;
			bool default_allowed = true;
			bool disclosure_changed = false;
			bool input_changed = false;
			godot::String link_uri;
		};

	private:
		godot::Ref<HTMLLayout> layout;
		godot::Ref<HTMLElement> pressed_element;
		godot::Ref<HTMLElement> pressed_button;
		godot::Ref<HTMLElement> focused_element;
		uintptr_t pressed_link = 0;
		godot::Vector2 pressed_position;
		HTMLPointerInput active_pointer;
		bool pointer_active = false;
		bool mouse_suppressed = false;
		godot::Vector2 last_hover_position;
		bool keyboard_modality = false;
		bool activate_click(
			const godot::Ref<HTMLElement>& p_target,
			const HTMLPointerInput& p_input,
			ReleaseResult& r_result
		);
		void set_focused_element(const godot::Ref<HTMLElement>& p_element, bool p_keyboard);

	public:
		void set_layout(const godot::Ref<HTMLLayout>& p_layout);								// 关联布局并清理旧指针状态
		void cancel();																			// 取消活动指针并结束 DOM 焦点
		void blur();																			// 清除 DOM 焦点并派发失焦事件
		void press(const HTMLPointerInput& p_input);											// 派发鼠标按下、移动、键盘和释放事件
		void move(const HTMLPointerInput& p_input);
		HTMLHoverUpdate hover(const std::optional<godot::Vector2>& p_position);
		ReleaseResult dispatch_key(const godot::InputEventKey& p_event);
		ReleaseResult release(const HTMLPointerInput& p_input, bool p_click_allowed);
		// 检查指针是否处于按下状态
		bool is_pointer_active() const { return pointer_active; }
		// 检查是否存在 DOM 焦点元素
		bool has_focused_element() const { return focused_element.is_valid(); }
	};

	// 从 Godot 鼠标按键事件提取 DOM 指针参数
	HTMLPointerInput pointer_input_from_mouse(
		const godot::InputEventMouseButton& p_event,
		const godot::Vector2& p_local_position,
		int p_detail = 1
	);

}
