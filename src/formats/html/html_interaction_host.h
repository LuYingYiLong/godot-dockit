#pragma once

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <functional>

class HTMLAudioElement;
class HTMLDialogElement;
class HTMLInputElement;
class HTMLElement;
class HTMLLayout;
class HTMLVideoElement;

namespace dockit {

// 宿主提供 HTML 交互需要调用的 Godot 能力
struct HTMLInteractionHost {
	std::function<bool(HTMLLayout&, const godot::Ref<HTMLElement>&, const godot::Vector2&)> activate_control;
	std::function<godot::Error(HTMLLayout&, const godot::Ref<HTMLInputElement>&)> open_input_picker;
	std::function<void(HTMLLayout&, const godot::Ref<HTMLDialogElement>&, bool)> remember_dialog_focus;
	std::function<void(HTMLLayout&)> dialog_opened;
	std::function<bool(HTMLLayout&, const godot::Ref<HTMLDialogElement>&, const godot::String&)> dialog_closed;

	std::function<godot::Error(HTMLLayout&, const godot::Ref<HTMLAudioElement>&)> play_audio;
	std::function<void(HTMLLayout&, const HTMLAudioElement&)> pause_audio;
	std::function<void(HTMLLayout&, const godot::Ref<HTMLAudioElement>&, double)> seek_audio;
	std::function<void(HTMLLayout&, const HTMLAudioElement&)> set_audio_volume;

	std::function<godot::Error(HTMLLayout&, const godot::Ref<HTMLVideoElement>&)> play_video;
	std::function<void(HTMLLayout&, const HTMLVideoElement&)> pause_video;
	std::function<godot::Error(HTMLLayout&, const godot::Ref<HTMLVideoElement>&, double)> seek_video;
	std::function<void(HTMLLayout&, const HTMLVideoElement&)> set_video_volume;
	std::function<godot::Error(HTMLLayout&, const godot::Ref<HTMLVideoElement>&)> enter_video_fullscreen;
	std::function<void(HTMLLayout&)> leave_video_fullscreen;
	std::function<godot::Ref<HTMLVideoElement>(HTMLLayout&)> get_fullscreen_video;
};

}
