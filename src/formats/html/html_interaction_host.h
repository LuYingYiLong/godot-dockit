#pragma once

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <functional>
#include <memory>

class HTMLAudioElement;
class HTMLDialogElement;
class HTMLInputElement;
class HTMLElement;
class HTMLLayout;
class HTMLVideoElement;

namespace dockit {

// 宿主提供控件激活与原生选择器能力
struct HTMLControlHost {
	std::function<bool(HTMLLayout&, const godot::Ref<HTMLElement>&, const godot::Vector2&)> activate_control;
	std::function<godot::Error(HTMLLayout&, const godot::Ref<HTMLInputElement>&)> open_input_picker;
};

// 宿主提供对话框焦点与关闭行为
struct HTMLDialogHost {
	std::function<void(HTMLLayout&, const godot::Ref<HTMLDialogElement>&, bool)> remember_dialog_focus;
	std::function<void(HTMLLayout&)> dialog_opened;
	std::function<bool(HTMLLayout&, const godot::Ref<HTMLDialogElement>&, const godot::String&)> dialog_closed;
};

// 宿主提供音频、视频和全屏能力
struct HTMLMediaHost {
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

// 布局弱引用宿主能力集合，避免延长宿主控件的生命周期
struct HTMLInteractionHost {
	std::shared_ptr<HTMLControlHost> controls;
	std::shared_ptr<HTMLDialogHost> dialogs;
	std::shared_ptr<HTMLMediaHost> media;
};

}
