#include "html_form_actions.h"

#include "formats/html/dom/html_dom.h"
#include "formats/html/elements/html_dialog_element.h"
#include "formats/html/elements/html_form_elements.h"
#include "formats/html/elements/html_form_state.h"
#include "formats/html/events/html_event.h"
#include "formats/html/html_layout.h"

#include <litehtml/html.h>

using namespace godot;
namespace forms = dockit::forms;

namespace dockit {

HTMLFormActions::SubmitResult HTMLFormActions::submit(HTMLLayout& p_layout,
	const Ref<HTMLFormElement>& p_form, const Ref<HTMLElement>& p_submitter,
	const Vector2i& p_image_coordinates) {
	SubmitResult result;
	if (p_form.is_null() || !p_layout.is_element_connected(p_form)) return result;
	const auto form = p_form->lock_element();
	const auto submitter = p_form->lock_related_element(p_submitter);
	if (!form || (p_submitter.is_valid() && (!submitter ||
		forms::button_action(*submitter) != forms::ButtonAction::SUBMIT ||
		forms::owner(*submitter) != form || forms::is_disabled(*submitter)))) return result;

	if (!p_form->has_attribute("novalidate") &&
		!(p_submitter.is_valid() && p_submitter->has_attribute("formnovalidate"))) {
		for (const auto& control : forms::invalid_controls(*form)) {
			const Ref<HTMLElement> element = p_layout.get_dom().make_element(control);
			if (!result.first_invalid.is_valid()) result.first_invalid = element;
			Ref<HTMLEvent> invalid;
			invalid.instantiate();
			invalid->set_type(StringName("invalid"));
			invalid->set_bubbles(false);
			invalid->set_cancelable(false);
			invalid->set_composed(false);
			invalid->mark_trusted();
			p_layout.get_dom().dispatch_event(element, invalid);
		}
		if (result.first_invalid.is_valid()) {
			result.status = SubmitStatus::INVALID;
			return result;
		}
	}

	Ref<HTMLSubmitEvent> submit_event;
	submit_event.instantiate();
	submit_event->set_type(StringName("submit"));
	submit_event->set_bubbles(true);
	submit_event->set_cancelable(true);
	submit_event->set_composed(true);
	submit_event->mark_trusted();
	submit_event->set_submitter(p_submitter);
	p_layout.get_dom().dispatch_event(p_form, submit_event);
	if (submit_event->is_default_prevented() || !p_layout.is_element_connected(p_form)) {
		result.status = SubmitStatus::CANCELED;
		return result;
	}

	Ref<HTMLFormDataEvent> formdata_event;
	formdata_event.instantiate();
	formdata_event->set_type(StringName("formdata"));
	formdata_event->set_bubbles(false);
	formdata_event->set_cancelable(false);
	formdata_event->set_composed(false);
	formdata_event->mark_trusted();
	formdata_event->set_form_data(p_form->collect_form_data(p_submitter, p_image_coordinates));
	p_layout.get_dom().dispatch_event(p_form, formdata_event);
	result.form_data = formdata_event->get_form_data();

	String method = p_submitter.is_valid() ? p_submitter->get_attribute("formmethod") : String();
	if (method.is_empty()) method = p_form->get_attribute("method");
	if (method.to_lower() == "dialog") {
		for (auto ancestor = form->parent(); ancestor; ancestor = ancestor->parent()) {
			if (ancestor->tag() != litehtml::_id("dialog")) continue;
			const Ref<HTMLDialogElement> dialog = p_layout.get_dom().make_element(ancestor);
			if (dialog.is_valid()) {
				result.error = dialog->close(p_submitter.is_valid() ?
					Variant(p_submitter->get_attribute("value")) : Variant());
			}
			break;
		}
	}
	result.status = SubmitStatus::SUBMITTED;
	return result;
}

Error HTMLFormActions::reset(HTMLLayout& p_layout, const Ref<HTMLFormElement>& p_form,
	bool& r_prevented) {
	r_prevented = false;
	if (p_form.is_null() || !p_layout.is_element_connected(p_form)) return ERR_INVALID_PARAMETER;
	Ref<HTMLEvent> reset_event = make_dom_event(StringName("reset"), true, true);
	p_layout.get_dom().dispatch_event(p_form, reset_event);
	r_prevented = reset_event->is_default_prevented();
	return r_prevented ? OK : p_form->reset();
}

}
