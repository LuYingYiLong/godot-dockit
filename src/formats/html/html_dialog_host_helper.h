#pragma once

#include "html_interaction_controller.h"
#include "html_interaction_host.h"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/variant/callable.hpp>

#include <functional>
#include <memory>

namespace dockit {

inline std::shared_ptr<HTMLDialogHost> make_html_dialog_host(Control* p_canvas,
	HTMLInteractionController* p_interaction, Callable p_focus_modal,
	std::function<bool()> p_interaction_enabled) {
	auto host = std::make_shared<HTMLDialogHost>();
	host->remember_dialog_focus = [p_interaction](HTMLLayout&, const godot::Ref<HTMLDialogElement>& p_dialog, bool) {
		if (p_interaction) p_interaction->remember_dialog_focus(p_dialog);
	};
	host->dialog_opened = [p_canvas, p_focus_modal](HTMLLayout&) {
		if (!p_canvas) return;
		p_canvas->set_focus_mode(Control::FOCUS_ALL);
		p_canvas->grab_focus();
		p_focus_modal.call_deferred();
	};
	host->dialog_closed = [p_canvas, p_interaction, p_interaction_enabled](HTMLLayout&,
		const godot::Ref<HTMLDialogElement>& p_dialog, const godot::String&) {
		if (!p_canvas || !p_interaction) return false;
		p_interaction->dialog_closed(p_dialog);
		bool has_focusable = false;
		p_interaction->refresh_focus_order(has_focusable);
		p_canvas->set_focus_mode(p_interaction_enabled && p_interaction_enabled() && has_focusable ?
			Control::FOCUS_ALL : Control::FOCUS_CLICK);
		return false;
	};
	return host;
}

}
