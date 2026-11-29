#include "html_interaction_controller.h"

#include "formats/html/dom/html_dom.h"
#include "formats/html/elements/html_details_element.h"
#include "formats/html/elements/html_dialog_element.h"
#include "formats/html/elements/html_form_elements.h"
#include "formats/html/elements/html_form_state.h"
#include "formats/html/elements/html_input_element.h"
#include "formats/html/elements/html_input_node.h"
#include "formats/html/events/html_event.h"
#include "formats/html/html_layout.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>

#include <algorithm>
#include <iterator>
#include <vector>

using namespace godot;

namespace dockit {
	namespace {
		int touch_pointer_id(int p_device, int p_index) {
			const uint32_t device = static_cast<uint32_t>(p_device) & 0x7fff;
			const uint32_t index = static_cast<uint32_t>(p_index) & 0xff;
			return static_cast<int>(0x40000000u | (device << 8) | index);
		}

		Ref<HTMLFocusEvent> make_focus_event(const StringName& p_type, bool p_bubbles,
			const Ref<HTMLElement>& p_related_target) {
			Ref<HTMLFocusEvent> event;
			event.instantiate();
			event->set_type(p_type);
			event->set_bubbles(p_bubbles);
			event->set_cancelable(false);
			event->set_composed(true);
			event->set_related_target(p_related_target);
			event->mark_trusted();
			return event;
		}
	}

	std::optional<bool> html_tab_direction(const InputEventKey& p_event) {
		const Key key = p_event.get_keycode() != KEY_NONE ? p_event.get_keycode() : p_event.get_physical_keycode();
		if (key == KEY_TAB) return p_event.is_shift_pressed();
		if (p_event.is_action_pressed("ui_focus_prev", true, true)) return true;
		if (p_event.is_action_pressed("ui_focus_next", true, true)) return false;
		return std::nullopt;
	}

	HTMLPointerInput pointer_input_from_mouse(const InputEventMouseButton& p_event, const Vector2& p_local_position,
		int p_detail) {
		HTMLPointerInput result;
		result.position = p_local_position;
		result.button = int(p_event.get_button_index());
		result.buttons = int(p_event.get_button_mask());
		result.detail = p_detail;
		result.shift = p_event.is_shift_pressed();
		result.ctrl = p_event.is_ctrl_pressed();
		result.alt = p_event.is_alt_pressed();
		result.meta = p_event.is_meta_pressed();
		return result;
	}

	HTMLPointerInput pointer_input_from_touch(const InputEventScreenTouch& p_event, const Vector2& p_local_position) {
		HTMLPointerInput result;
		result.position = p_local_position;
		result.button = 0;
		result.buttons = p_event.is_pressed() ? 1 : 0;
		result.detail = p_event.is_double_tap() ? 2 : 1;
		result.pointer_id = touch_pointer_id(p_event.get_device(), p_event.get_index());
		result.pointer_kind = 1;
		result.primary = p_event.get_index() == 0;
		return result;
	}

	HTMLPointerInput pointer_input_from_touch_drag(const InputEventScreenDrag& p_event, const Vector2& p_local_position) {
		HTMLPointerInput result;
		result.position = p_local_position;
		result.button = -1;
		result.buttons = 1;
		result.pointer_id = touch_pointer_id(p_event.get_device(), p_event.get_index());
		result.pointer_kind = 1;
		result.primary = p_event.get_index() == 0;
		return result;
	}

	bool dispatch_html_pointer_event(HTMLLayout& p_layout, const StringName& p_type,
		const Ref<HTMLElement>& p_target, const HTMLPointerInput& p_input, bool p_cancelable,
		const Ref<HTMLElement>& p_related_target) {
		auto& dom = p_layout.get_dom();
		const bool pointer = p_type == StringName("pointerdown") || p_type == StringName("pointerup") ||
			p_type == StringName("pointermove") || p_type == StringName("pointerover") || p_type == StringName("pointerout") ||
			p_type == StringName("pointerenter") || p_type == StringName("pointerleave") || p_type == StringName("pointercancel");
		if (p_type == StringName("pointerdown")) dom.begin_pointer(p_input.pointer_id);
		if (p_target.is_null() || !p_target->is_valid()) {
			if (p_type == StringName("pointerup") || p_type == StringName("pointercancel")) dom.end_pointer(p_input.pointer_id);
			return true;
		}
		Ref<HTMLElement> dispatch_target = p_target;
		if (pointer && p_type != StringName("pointerdown")) {
			if (const Ref<HTMLElement> captured = dom.get_pointer_capture(p_input.pointer_id); captured.is_valid()) dispatch_target = captured;
		}
		Ref<HTMLMouseEvent> event;
		Ref<HTMLPointerEvent> pointer_event;
		if (pointer) {
			pointer_event.instantiate();
			event = pointer_event;
		}
		else event.instantiate();
		event->set_type(p_type);
		event->set_bubbles(p_type != StringName("mouseenter") && p_type != StringName("mouseleave") &&
			p_type != StringName("pointerenter") && p_type != StringName("pointerleave"));
		event->set_cancelable(p_cancelable);
		event->set_composed(true);
		event->mark_trusted();
		event->set_button(p_input.button);
		event->set_buttons(p_input.buttons);
		event->set_detail(p_input.detail);
		event->set_position(p_input.position);
		event->set_related_target(p_related_target);
		event->set_shift_pressed(p_input.shift);
		event->set_ctrl_pressed(p_input.ctrl);
		event->set_alt_pressed(p_input.alt);
		event->set_meta_pressed(p_input.meta);
		if (pointer_event.is_valid()) {
			pointer_event->set_pointer_id(p_input.pointer_id);
			pointer_event->set_pointer_type(p_input.pointer_kind == 1 ? StringName("touch") :
				p_input.pointer_kind == 2 ? StringName("pen") : StringName("mouse"));
			pointer_event->set_is_primary(p_input.primary);
		}
		dom.dispatch_event(dispatch_target, event);
		const bool allowed = !event->is_default_prevented();
		if (p_type == StringName("pointerup") || p_type == StringName("pointercancel")) dom.end_pointer(p_input.pointer_id);
		return allowed;
	}

	void dispatch_html_hover_events(HTMLLayout& p_layout, const TypedArray<HTMLElement>& p_previous,
		const Vector2& p_position) {
		const TypedArray<HTMLElement> next = p_layout.get_hovered_elements();
		std::vector<Ref<HTMLElement>> leaving;
		std::vector<Ref<HTMLElement>> entering;
		Ref<HTMLElement> old_target;
		Ref<HTMLElement> new_target;
		for (int64_t index = 0; index < p_previous.size(); ++index) {
			const Ref<HTMLElement> element = p_previous[index];
			if (element.is_null() || !element->is_valid() || !element->is_connected()) continue;
			if (old_target.is_null()) old_target = element;
			bool present = false;
			for (int64_t other = 0; other < next.size(); ++other) {
				const Ref<HTMLElement> candidate = next[other];
				if (candidate.ptr() == element.ptr()) { present = true; break; }
			}
			if (!present) leaving.push_back(element);
		}
		for (int64_t index = next.size() - 1; index >= 0; --index) {
			const Ref<HTMLElement> element = next[index];
			if (element.is_null() || !element->is_valid() || !element->is_connected()) continue;
			new_target = element;
			bool present = false;
			for (int64_t other = 0; other < p_previous.size(); ++other) {
				const Ref<HTMLElement> candidate = p_previous[other];
				if (candidate.ptr() == element.ptr()) { present = true; break; }
			}
			if (!present) entering.push_back(element);
		}
		HTMLPointerInput input;
		input.position = p_position;
		input.button = -1;
		input.buttons = int(Input::get_singleton()->get_mouse_button_mask());
		if (old_target != new_target && old_target.is_valid()) {
			dispatch_html_pointer_event(p_layout, StringName("pointerout"), old_target, input, false, new_target);
			for (const auto& element : leaving)
				dispatch_html_pointer_event(p_layout, StringName("pointerleave"), element, input, false, new_target);
			dispatch_html_pointer_event(p_layout, StringName("mouseout"), old_target, input, false, new_target);
			for (const auto& element : leaving)
				dispatch_html_pointer_event(p_layout, StringName("mouseleave"), element, input, false, new_target);
		}
		if (old_target != new_target && new_target.is_valid()) {
			dispatch_html_pointer_event(p_layout, StringName("pointerover"), new_target, input, false, old_target);
			for (const auto& element : entering)
				dispatch_html_pointer_event(p_layout, StringName("pointerenter"), element, input, false, old_target);
			dispatch_html_pointer_event(p_layout, StringName("mouseover"), new_target, input, false, old_target);
			for (const auto& element : entering)
				dispatch_html_pointer_event(p_layout, StringName("mouseenter"), element, input, false, old_target);
		}
	}

	bool dispatch_html_key_event(HTMLLayout& p_layout, const StringName& p_type,
		const Ref<HTMLElement>& p_target, const InputEventKey& p_event) {
		Ref<HTMLElement> target = p_target;
		if (target.is_null() || !target->is_valid()) target = p_layout.get_body();
		if (target.is_null()) return false;
		Ref<HTMLKeyboardEvent> event;
		event.instantiate();
		event->set_type(p_type);
		event->set_bubbles(true);
		event->set_cancelable(p_type == StringName("keydown"));
		event->set_composed(true);
		event->mark_trusted();
		event->set_keycode(int(p_event.get_keycode()));
		event->set_physical_keycode(int(p_event.get_physical_keycode()));
		event->set_key_label(int(p_event.get_key_label()));
		event->set_unicode(int(p_event.get_unicode()));
		event->set_shift_pressed(p_event.is_shift_pressed());
		event->set_ctrl_pressed(p_event.is_ctrl_pressed());
		event->set_alt_pressed(p_event.is_alt_pressed());
		event->set_meta_pressed(p_event.is_meta_pressed());
		event->set_echo(p_event.is_echo());
		p_layout.get_dom().dispatch_event(target, event);
		return event->is_default_prevented();
	}

	void HTMLInteractionController::set_layout(const Ref<HTMLLayout>& p_layout) {
		if (layout == p_layout) return;
		set_focused_element({}, keyboard_modality);
		cancel();
		dialog_focus.clear();
		if (layout.is_valid()) layout->set_interaction_host({});
		layout = p_layout;
		if (layout.is_valid()) layout->set_interaction_host(host);
		bool has_focusable_elements = false;
		refresh_focus_order(has_focusable_elements);
	}

	void HTMLInteractionController::set_focus_hooks(FocusHooks p_hooks) {
		focus_hooks = std::move(p_hooks);
	}

	void HTMLInteractionController::set_host(std::shared_ptr<HTMLInteractionHost> p_host) {
		host = std::move(p_host);
		if (layout.is_valid()) layout->set_interaction_host(host);
	}

	void HTMLInteractionController::remember_dialog_focus(const Ref<HTMLDialogElement>& p_dialog, bool p_modal) {
		if (p_dialog.is_null()) return;
		const auto entry = std::find_if(dialog_focus.begin(), dialog_focus.end(),
			[&](const DialogFocusState& p_state) { return p_state.dialog == p_dialog; });
		if (entry != dialog_focus.end()) {
			entry->modal = p_modal;
			return;
		}
		dialog_focus.push_back({ p_dialog, focused_element, p_modal });
	}

	void HTMLInteractionController::dialog_opened() {
		if (layout.is_null()) return;
		const Ref<HTMLDialogElement> modal = layout->top_modal();
		if (modal.is_valid()) focus(layout->dialog_focus_target(modal), true);
	}

	void HTMLInteractionController::dialog_closed(const Ref<HTMLDialogElement>& p_dialog) {
		if (layout.is_null() || p_dialog.is_null()) return;
		const auto entry = std::find_if(dialog_focus.begin(), dialog_focus.end(),
			[&](const DialogFocusState& p_state) { return p_state.dialog == p_dialog; });
		const Ref<HTMLElement> previous = entry == dialog_focus.end() ? Ref<HTMLElement>() : entry->previous;
		if (entry != dialog_focus.end()) dialog_focus.erase(entry);
		const Ref<HTMLDialogElement> modal = layout->top_modal();
		if (modal.is_valid()) {
			focus(layout->dialog_focus_target(modal), true);
			return;
		}
		if (previous.is_valid() && layout->is_element_connected(previous) && layout->is_focusable(previous)) focus(previous, false);
		else blur();
	}

	bool HTMLInteractionController::handle_dialog_escape(const InputEventKey& p_event) {
		if (layout.is_null() || !p_event.is_pressed() || p_event.is_echo() || p_event.is_alt_pressed() ||
			p_event.is_ctrl_pressed() || p_event.is_meta_pressed()) return false;
		const Key key = p_event.get_keycode() != KEY_NONE ? p_event.get_keycode() : p_event.get_physical_keycode();
		if (key != KEY_ESCAPE) return false;
		const Ref<HTMLDialogElement> modal = layout->top_modal();
		if (modal.is_null()) return false;
		modal->dispatch_close_request(HTMLDialogCloseRequest::ESCAPE);
		return true;
	}

	void HTMLInteractionController::refresh_focus_order(bool& r_has_focusable_elements) {
		tab_elements.clear();
		r_has_focusable_elements = false;
		if (!layout.is_valid()) {
			focused_element.unref();
			pressed_element.unref();
			pressed_button.unref();
			pressed_link = 0;
			pointer_active = false;
			dialog_focus.clear();
			return;
		}
		tab_elements = layout->get_tab_elements(r_has_focusable_elements);
		if (focused_element.is_valid() && (!layout->is_interaction_target_available(focused_element, false) ||
			!layout->is_focusable(focused_element) || !layout->allows_modal_interaction(focused_element))) {
			blur();
		}
		if (pointer_active && pressed_element.is_valid() &&
			!layout->is_interaction_target_available(pressed_element, false)) cancel();
		dialog_focus.erase(std::remove_if(dialog_focus.begin(), dialog_focus.end(), [&](const DialogFocusState& p_state) {
			return !p_state.dialog.is_valid() || !layout->is_element_connected(p_state.dialog);
		}), dialog_focus.end());
	}

	void HTMLInteractionController::cancel() {
		if (pointer_active && layout.is_valid())
			dispatch_html_pointer_event(*layout.ptr(), StringName("pointercancel"), pressed_element, active_pointer, false);
		if (layout.is_valid() && keyboard_activation_key != KEY_NONE)
			layout->set_interaction_pseudo(focused_element, "active", false);
		keyboard_activation_key = KEY_NONE;
		pressed_element.unref();
		pressed_button.unref();
		pressed_link = 0;
		pointer_active = false;
		mouse_suppressed = false;
	}

	void HTMLInteractionController::blur() {
		set_focused_element({}, keyboard_modality);
	}

	bool HTMLInteractionController::set_focused_element(const Ref<HTMLElement>& p_element, bool p_keyboard) {
		if (layout.is_null()) return false;
		if (p_element.is_valid() && (!layout->is_focusable(p_element) ||
			!layout->allows_modal_interaction(p_element))) return false;
		if (focused_element == p_element) {
			if (p_element.is_valid()) keyboard_modality = p_keyboard;
			const auto control = layout->text_control(focused_element);
			const bool focus_visible = keyboard_modality || (focused_element.is_valid() && focused_element->is_content_editable()) ||
				(control && control->is_text_control());
			layout->set_interaction_pseudo(focused_element, "focus-visible", focus_visible);
			return true;
		}
		const Ref<HTMLElement> previous = focused_element;
		if (p_element.is_valid() && !layout->prepare_content_focus(p_element)) return false;
		const uint64_t transition = ++focus_transition;
		if (focus_hooks.before_change && !focus_hooks.before_change(previous, p_element)) return false;
		if (transition != focus_transition) return false;
		if (previous.is_valid()) {
			layout->set_interaction_pseudo(previous, "focus", false);
			layout->set_interaction_pseudo(previous, "focus-visible", false);
			focused_element.unref();
			layout->get_dom().dispatch_event(previous, make_focus_event(StringName("blur"), false, p_element));
			if (transition != focus_transition) return false;
			layout->get_dom().dispatch_event(previous, make_focus_event(StringName("focusout"), true, p_element));
		}
		if (transition != focus_transition) return false;
		if (p_element.is_valid() && !layout->is_interaction_target_available(p_element, false)) return false;
		focused_element = p_element;
		if (p_element.is_valid()) keyboard_modality = p_keyboard;
		if (focused_element.is_valid()) {
			layout->set_interaction_pseudo(focused_element, "focus", true);
			const auto control = layout->text_control(focused_element);
			const bool focus_visible = keyboard_modality || focused_element->is_content_editable() ||
				(control && control->is_text_control());
			layout->set_interaction_pseudo(focused_element, "focus-visible", focus_visible);
			layout->get_dom().dispatch_event(focused_element, make_focus_event(StringName("focus"), false, previous));
			if (transition != focus_transition || focused_element != p_element) return false;
			layout->get_dom().dispatch_event(focused_element, make_focus_event(StringName("focusin"), true, previous));
		}
		if (transition != focus_transition) return false;
		if (focus_hooks.after_change) focus_hooks.after_change(focused_element, keyboard_modality);
		return true;
	}

	bool HTMLInteractionController::focus(const Ref<HTMLElement>& p_element, bool p_keyboard) {
		return set_focused_element(p_element, p_keyboard);
	}

	void HTMLInteractionController::note_keyboard_input() {
		if (keyboard_modality) return;
		keyboard_modality = true;
		if (layout.is_valid() && focused_element.is_valid())
			layout->set_interaction_pseudo(focused_element, "focus-visible", true);
	}

	void HTMLInteractionController::note_pointer_input() {
		if (!keyboard_modality) return;
		keyboard_modality = false;
		if (layout.is_valid() && focused_element.is_valid()) {
			const auto control = layout->text_control(focused_element);
			const bool visible = focused_element->is_content_editable() || (control && control->is_text_control());
			layout->set_interaction_pseudo(focused_element, "focus-visible", visible);
		}
	}

	void HTMLInteractionController::cancel_keyboard_activation() {
		if (keyboard_activation_key == KEY_NONE) return;
		if (layout.is_valid()) layout->set_interaction_pseudo(focused_element, "active", false);
		keyboard_activation_key = KEY_NONE;
	}

	HTMLInteractionController::FocusNavigation HTMLInteractionController::move_tab_focus(bool p_backward,
		bool p_native_handoff_available) {
		if (layout.is_null()) return FocusNavigation::UNCHANGED;
		bool has_focusable_elements = false;
		refresh_focus_order(has_focusable_elements);
		const bool modal = layout->top_modal().is_valid();
		if (tab_elements.empty()) {
			if (modal) {
				const Ref<HTMLElement> target = layout->dialog_focus_target(layout->top_modal());
				return focus(target, true) ? FocusNavigation::MOVED : FocusNavigation::UNCHANGED;
			}
			return FocusNavigation::UNCHANGED;
		}
		auto current = std::find(tab_elements.begin(), tab_elements.end(), focused_element);
		if (current != tab_elements.end()) {
			if (p_backward && current != tab_elements.begin()) --current;
			else if (!p_backward && std::next(current) != tab_elements.end()) ++current;
			else if (!modal && p_native_handoff_available) return FocusNavigation::HANDOFF;
			else current = p_backward ? std::prev(tab_elements.end()) : tab_elements.begin();
		}
		else current = p_backward ? std::prev(tab_elements.end()) : tab_elements.begin();
		return focus(*current, true) ? FocusNavigation::MOVED : FocusNavigation::UNCHANGED;
	}

	bool HTMLInteractionController::dispatch_key_event(const InputEventKey& p_event) {
		if (layout.is_null()) return false;
		Ref<HTMLElement> target = focused_element;
		if (target.is_null() || !layout->is_element_connected(target)) target = layout->get_body();
		if (!target.is_valid()) return false;
		const bool prevented = dispatch_html_key_event(*layout.ptr(), p_event.is_pressed() ? StringName("keydown") : StringName("keyup"),
			target, p_event);
		if (p_event.is_pressed() && !p_event.is_echo()) note_keyboard_input();
		return prevented;
	}

	bool HTMLInteractionController::dispatch_pointer_event(const StringName& p_type, const Ref<HTMLElement>& p_target,
		const HTMLPointerInput& p_input, bool p_cancelable, const Ref<HTMLElement>& p_related_target) {
		return layout.is_valid() ? dockit::dispatch_html_pointer_event(*layout.ptr(), p_type, p_target, p_input,
			p_cancelable, p_related_target) : true;
	}

	void HTMLInteractionController::dispatch_hover_events(const TypedArray<HTMLElement>& p_previous,
		const Vector2& p_position) {
		if (layout.is_valid()) dockit::dispatch_html_hover_events(*layout.ptr(), p_previous, p_position);
	}

	HTMLInteractionController::ReleaseResult HTMLInteractionController::activate_focused_key(const InputEventKey& p_event) {
		ReleaseResult result;
		if (layout.is_null() || focused_element.is_null() || !layout->is_element_connected(focused_element) ||
			!layout->allows_modal_interaction(focused_element)) return result;
		const Key key = p_event.get_keycode() != KEY_NONE ? p_event.get_keycode() : p_event.get_physical_keycode();
		if (p_event.is_echo() || p_event.is_alt_pressed() || p_event.is_ctrl_pressed() || p_event.is_meta_pressed()) return result;
		const Ref<HTMLElement> target = focused_element;
		const auto input = std::dynamic_pointer_cast<HTMLInputNode>(layout->text_control(target));
		const Ref<HTMLElement> button = layout->get_button_ancestor(target);
		const bool link = target->get_tag_name() == "a" && !target->get_attribute("href").is_empty();
		const bool enter_activation = (key == KEY_ENTER || key == KEY_KP_ENTER) && (button.is_valid() || link);
		const bool space_activation = key == KEY_SPACE && (button.is_valid() || (input && input->is_toggle()));
		if (!enter_activation && !space_activation) return result;
		result.handled = true;
		if (p_event.is_pressed()) {
			if (keyboard_activation_key == KEY_NONE) {
				keyboard_activation_key = key;
				if (button.is_valid()) layout->set_interaction_pseudo(button, "active", true);
			}
			if (enter_activation) {
				HTMLPointerInput pointer;
				pointer.position = layout->get_element_scroll_bounds(target).value_or(Rect2()).get_center();
				pointer.button = MOUSE_BUTTON_LEFT;
				pointer.detail = 0;
				activate_click(target, pointer, result);
			}
		}
		else if (keyboard_activation_key == key) {
			keyboard_activation_key = KEY_NONE;
			if (button.is_valid()) layout->set_interaction_pseudo(button, "active", false);
			if (key == KEY_SPACE && !p_event.is_canceled()) {
				HTMLPointerInput pointer;
				pointer.position = layout->get_element_scroll_bounds(target).value_or(Rect2()).get_center();
				pointer.button = MOUSE_BUTTON_LEFT;
				pointer.detail = 0;
				activate_click(target, pointer, result);
			}
		}
		return result;
	}

	HTMLInteractionController::ReleaseResult HTMLInteractionController::dispatch_click(const Ref<HTMLElement>& p_target,
		const HTMLPointerInput& p_input, uintptr_t p_expected_link) {
		ReleaseResult result;
		if (layout.is_null() || p_target.is_null()) return result;
		result.handled = true;
		activate_click(p_target, p_input, result, p_expected_link);
		return result;
	}

	bool HTMLInteractionController::submit_form(const Ref<HTMLFormElement>& p_form, const Ref<HTMLElement>& p_submitter) {
		if (layout.is_null() || p_form.is_null() || p_submitter.is_null() ||
			!layout->is_element_connected(p_form) || !layout->is_element_connected(p_submitter)) return false;
		const auto form = p_form->lock_element();
		const auto submitter = p_submitter->lock_element();
		if (!form || !submitter || forms::button_action(*submitter) != forms::ButtonAction::SUBMIT ||
			forms::owner(*submitter) != form || forms::is_disabled(*submitter)) return false;
		if (!p_form->has_attribute("novalidate") && !p_submitter->has_attribute("formnovalidate")) {
			const auto invalid_controls = forms::invalid_controls(*form);
			Ref<HTMLElement> first_invalid;
			for (const auto& control : invalid_controls) {
				const Ref<HTMLElement> element = layout->get_dom().make_element(control);
				if (!first_invalid.is_valid()) first_invalid = element;
				Ref<HTMLEvent> invalid;
				invalid.instantiate();
				invalid->set_type(StringName("invalid"));
				invalid->set_bubbles(false);
				invalid->set_cancelable(true);
				invalid->set_composed(true);
				invalid->mark_trusted();
				layout->get_dom().dispatch_event(element, invalid);
			}
			if (first_invalid.is_valid()) {
				if (layout->is_element_connected(first_invalid)) focus(first_invalid, true);
				return true;
			}
		}
		Ref<HTMLSubmitEvent> submit;
		submit.instantiate();
		submit->set_type(StringName("submit"));
		submit->set_bubbles(true);
		submit->set_cancelable(true);
		submit->set_composed(true);
		submit->mark_trusted();
		submit->set_submitter(p_submitter);
		layout->get_dom().dispatch_event(p_form, submit);
		if (submit->is_default_prevented() || !layout->is_element_connected(p_form)) return true;

		String method = p_submitter->get_attribute("formmethod");
		if (method.is_empty()) method = p_form->get_attribute("method");
		if (method.to_lower() == "dialog") {
			for (auto ancestor = form->parent(); ancestor; ancestor = ancestor->parent()) {
				if (ancestor->tag() != litehtml::_id("dialog")) continue;
				const Ref<HTMLDialogElement> dialog = layout->get_dom().make_element(ancestor);
				if (dialog.is_valid()) dialog->close(p_submitter->get_attribute("value"));
				break;
			}
		}
		Ref<HTMLEvent> formdata;
		formdata.instantiate();
		formdata->set_type(StringName("formdata"));
		formdata->set_bubbles(false);
		formdata->set_cancelable(false);
		formdata->set_composed(false);
		formdata->mark_trusted();
		layout->get_dom().dispatch_event(p_form, formdata);
		return true;
	}

	bool HTMLInteractionController::activate_form_button(const Ref<HTMLElement>& p_button) {
		if (layout.is_null() || p_button.is_null() || !layout->is_enabled_button(p_button)) return false;
		const auto node = p_button->lock_element();
		if (!node) return false;
		const auto action = forms::button_action(*node);
		if (action == forms::ButtonAction::NONE || action == forms::ButtonAction::BUTTON) return false;
		Ref<HTMLFormElement> form;
		if (const Ref<HTMLButtonElement> button = p_button; button.is_valid()) form = button->get_form();
		else if (const Ref<HTMLInputElement> input = p_button; input.is_valid()) form = input->get_form();
		if (form.is_null()) return true;
		if (action == forms::ButtonAction::RESET) {
			Ref<HTMLEvent> reset = make_dom_event(StringName("reset"), true, true);
			layout->get_dom().dispatch_event(form, reset);
			if (!reset->is_default_prevented()) form->reset();
			return true;
		}
		return submit_form(form, p_button);
	}

	void HTMLInteractionController::press(const HTMLPointerInput& p_input) {
		cancel();
		if (layout.is_null()) return;
		note_pointer_input();
		pressed_position = p_input.position;
		active_pointer = p_input;
		pressed_element = layout->get_element_at(p_input.position);
		pressed_button = layout->get_button_ancestor(pressed_element);
		pressed_link = layout->find_link_at(p_input.position).id;
		if (p_input.button == MOUSE_BUTTON_LEFT)
			set_focused_element(layout->is_focusable(pressed_element) ? pressed_element : Ref<HTMLElement>(), false);
		pointer_active = true;
		mouse_suppressed = !dispatch_html_pointer_event(*layout.ptr(), StringName("pointerdown"), pressed_element, p_input, true);
		if (!mouse_suppressed)
			dispatch_html_pointer_event(*layout.ptr(), StringName("mousedown"), pressed_element, p_input, true);
	}

	HTMLInteractionController::ReleaseResult HTMLInteractionController::dispatch_key(const InputEventKey& p_event,
		bool p_native_handoff_available) {
		ReleaseResult result;
		if (layout.is_null()) return result;
		if (focused_element.is_valid() && !layout->is_element_connected(focused_element)) {
			set_focused_element({}, keyboard_modality);
		}
		if (focused_element.is_null()) {
			const Ref<HTMLDialogElement> modal = layout->top_modal();
			if (modal.is_valid()) set_focused_element(layout->dialog_focus_target(modal), keyboard_modality);
		}
		Ref<HTMLElement> target = focused_element.is_valid() ? focused_element : layout->get_body();
		if (target.is_null()) return result;
		result.handled = true;
		result.default_allowed = !dispatch_key_event(p_event);
		if (!result.default_allowed || p_event.is_echo()) return result;
		if (handle_dialog_escape(p_event)) {
			result.default_allowed = false;
			return result;
		}
		if (p_event.is_pressed()) {
			if (const auto direction = html_tab_direction(p_event)) {
				const bool modal = layout->top_modal().is_valid();
				const FocusNavigation navigation = move_tab_focus(*direction, p_native_handoff_available);
				if (navigation == FocusNavigation::MOVED) result.default_allowed = false;
				else if (navigation == FocusNavigation::HANDOFF && !modal) result.focus_handoff = true;
				if (navigation != FocusNavigation::UNCHANGED) return result;
			}
		}
		if (focused_element.is_null()) return result;
		ReleaseResult activation = activate_focused_key(p_event);
		if (activation.handled) result.handled = true;
		result.default_allowed = result.default_allowed && activation.default_allowed;
		result.disclosure_changed = activation.disclosure_changed;
		result.input_changed = activation.input_changed;
		result.link_uri = activation.link_uri;
		result.activation_target = activation.activation_target;
		return result;
	}

	void HTMLInteractionController::move(const HTMLPointerInput& p_input) {
		if (layout.is_null()) return;
		if (pointer_active) active_pointer = p_input;
		const Ref<HTMLElement> target = layout->get_element_at(p_input.position);
		dispatch_html_pointer_event(*layout.ptr(), StringName("pointermove"), target, p_input, true);
		if (!mouse_suppressed) dispatch_html_pointer_event(*layout.ptr(), StringName("mousemove"), target, p_input, true);
	}

	bool HTMLInteractionController::activate_click(const Ref<HTMLElement>& p_target, const HTMLPointerInput& p_input,
		ReleaseResult& r_result, uintptr_t p_expected_link) {
		r_result.clicked = true;
		r_result.default_allowed = dispatch_html_pointer_event(*layout.ptr(), StringName("click"), p_target, p_input, true);
		if (!r_result.default_allowed || !layout->is_element_connected(p_target)) return r_result.default_allowed;
		const auto link = layout->find_link_at(p_input.position);
		if (link.id != 0 && (p_input.detail == 0 || link.id == (p_expected_link != 0 ? p_expected_link : pressed_link))) {
			r_result.link_uri = link.uri;
			return true;
		}
		if (p_target->get_tag_name() == "summary") {
			const Ref<HTMLDetailsElement> details = p_target->get_parent();
			if (details.is_valid()) {
				const bool before = details->is_open();
				details->set_open(!before);
				r_result.disclosure_changed = before != details->is_open();
				return true;
			}
		}
		const Ref<HTMLElement> button = layout->get_button_ancestor(p_target);
		if (button.is_valid() && layout->is_enabled_button(button)) {
			Ref<HTMLDetailsElement> details = button;
			if (details.is_null() && button->get_tag_name() == "summary") details = button->get_parent();
			if (details.is_valid()) {
				const bool before = details->is_open();
				details->set_open(!before);
				r_result.disclosure_changed = before != details->is_open();
			}
			else {
				r_result.activation_target = button;
				if (host && host->activate_control) {
					r_result.host_default_action = host->activate_control(*layout.ptr(), button, p_input.position);
				} else {
					r_result.host_default_action = activate_form_button(button);
				}
			}
			return true;
		}
		const auto input = std::dynamic_pointer_cast<HTMLInputNode>(layout->text_control(p_target));
		if (input && input->is_toggle() && !forms::is_disabled(*input)) {
			if (input->type() == HTMLInputNode::Type::CHECKBOX) input->set_indeterminate(false);
			if (input->set_checked(input->type() == HTMLInputNode::Type::RADIO || !input->is_checked())) {
				layout->update_input(*input);
				Ref<HTMLInputEvent> change;
				change.instantiate();
				change->set_type(StringName("input"));
				change->set_bubbles(true);
				change->set_composed(true);
				change->mark_trusted();
				layout->get_dom().dispatch_event(p_target, change);
				if (layout->is_element_connected(p_target))
					layout->get_dom().dispatch_event(p_target, make_dom_event(StringName("change"), true, false));
				r_result.input_changed = true;
			}
		}
		if (input && input->is_toggle()) return true;
		Ref<HTMLElement> control_target;
		if (input) {
			const auto* field = dynamic_cast<const HTMLInputNode*>(input.get());
			if (field && (field->type() == HTMLInputNode::Type::FILE || field->type() == HTMLInputNode::Type::COLOR))
				control_target = p_target;
			else return true;
		}
		for (Ref<HTMLElement> ancestor = p_target; ancestor.is_valid(); ancestor = ancestor->get_parent()) {
			if (control_target.is_valid()) break;
			if (ancestor->get_tag_name() == "label") {
				const Ref<HTMLLabelElement> label_element = ancestor;
				if (label_element.is_valid()) control_target = label_element->get_control();
				break;
			}
			if (ancestor->get_tag_name() == "select") {
				control_target = ancestor;
				break;
			}
			const auto field_node = std::dynamic_pointer_cast<HTMLInputNode>(layout->text_control(ancestor));
			if (field_node && (field_node->type() == HTMLInputNode::Type::FILE ||
				field_node->type() == HTMLInputNode::Type::COLOR)) {
				control_target = ancestor;
				break;
			}
		}
		if (control_target.is_valid()) {
			if (host && host->activate_control) {
				r_result.host_default_action = host->activate_control(*layout.ptr(), control_target, p_input.position);
			} else if (control_target->get_tag_name() == "select") {
				r_result.host_default_action = focus(control_target, false);
			} else if (const Ref<HTMLInputElement> picker = control_target; picker.is_valid()) {
				const Error error = picker->show_picker();
				r_result.host_default_action = error == OK;
			} else {
				r_result.host_default_action = focus(control_target, false);
			}
		}
		return true;
	}

	HTMLHoverUpdate HTMLInteractionController::hover(const std::optional<Vector2>& p_position) {
		if (layout.is_null()) return HTMLHoverUpdate::unchanged;
		if (p_position) note_pointer_input();
		const auto previous = layout->get_hovered_elements();
		const HTMLHoverUpdate update = layout->update_hover(p_position);
		if (p_position) last_hover_position = *p_position;
		dispatch_html_hover_events(*layout.ptr(), previous, last_hover_position);
		if (p_position) {
			HTMLPointerInput input;
			input.position = *p_position;
			input.button = -1;
			input.buttons = int(Input::get_singleton()->get_mouse_button_mask());
			move(input);
		}
		return update;
	}

	HTMLInteractionController::ReleaseResult HTMLInteractionController::release(const HTMLPointerInput& p_input,
		bool p_click_allowed) {
		ReleaseResult result;
		if (!pointer_active || layout.is_null()) return result;
		const Ref<HTMLElement> target = layout->get_element_at(p_input.position);
		const Ref<HTMLElement> button = layout->get_button_ancestor(target);
		result.handled = true;
		dispatch_html_pointer_event(*layout.ptr(), StringName("pointerup"), target.is_valid() ? target : pressed_element, p_input, false);
		if (!mouse_suppressed) dispatch_html_pointer_event(*layout.ptr(), StringName("mouseup"), target, p_input, false);
		result.clicked = p_input.button == MOUSE_BUTTON_LEFT && p_click_allowed && !mouse_suppressed &&
			p_input.position.distance_squared_to(pressed_position) <= 16.0f &&
			(target == pressed_element || (button.is_valid() && button == pressed_button));
		if (result.clicked) activate_click(target, p_input, result);
		pointer_active = false;
		cancel();
		return result;
	}
}
