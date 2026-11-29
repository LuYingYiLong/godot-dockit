#pragma once

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector2i.hpp>

class HTMLElement;
class HTMLFormElement;
class HTMLLayout;

namespace dockit {

class HTMLFormActions {
public:
	enum class SubmitStatus {
		REJECTED,
		INVALID,
		CANCELED,
		SUBMITTED,
	};

	struct SubmitResult {
		SubmitStatus status = SubmitStatus::REJECTED;
		godot::Ref<HTMLElement> first_invalid;
		godot::TypedArray<godot::Dictionary> form_data;
		godot::Error error = godot::OK;
	};

	static SubmitResult submit(HTMLLayout& p_layout, const godot::Ref<HTMLFormElement>& p_form,
		const godot::Ref<HTMLElement>& p_submitter, const godot::Vector2i& p_image_coordinates = {});
	static godot::Error reset(HTMLLayout& p_layout, const godot::Ref<HTMLFormElement>& p_form,
		bool& r_prevented);
};

}
