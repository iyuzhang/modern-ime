#pragma once

#include "contracts/contracts.h"
#include "contracts/hotkeys.h"

namespace modernime {

inline const char *voiceStatusText(VoiceState state) {
    switch (state) {
    case VoiceState::Starting: return "↻ 正在连接麦克风";
    case VoiceState::Listening: return "聆听中";
    case VoiceState::Finalizing: return "正在整理";
    case VoiceState::Review: return "识别完成";
    case VoiceState::Error: return "! 语音错误";
    default: return nullptr;
    }
}

inline std::string voiceControlHint(VoiceState state, const ConfigSnapshot &config) {
    const auto cancel = hotkeyLabel(config.cancel_hotkey) + " 取消";
    if (state == VoiceState::Review) return hotkeyLabel(config.commit_raw_hotkey) + " 提交  " + cancel;
    if (state == VoiceState::Listening && !config.voice_hotkey.empty()) {
        const auto *stop = config.voice_trigger == VoiceTriggerMode::Toggle ? "再按 " : "松开 ";
        return stop + hotkeyLabel(config.voice_hotkey) + " 结束  " + cancel;
    }
    return cancel;
}

inline const char *voiceErrorText(ErrorCode error) {
    switch (error) {
    case ErrorCode::AudioDeviceMissing: return "未找到可用麦克风";
    case ErrorCode::AudioPermissionDenied: return "麦克风权限被拒绝";
    case ErrorCode::AudioBufferOverrun: return "录音缓冲区溢出";
    case ErrorCode::AudioStreamSilent: return "麦克风连接无音频";
    case ErrorCode::ModelMissing: return "语音模型未安装";
    case ErrorCode::ModelCorrupt: return "语音模型已损坏";
    case ErrorCode::ModelLoadFailed: return "语音模型无法加载";
    case ErrorCode::RecognizerTooSlow: return "语音识别速度过慢";
    case ErrorCode::FocusChanged: return "输入焦点已改变";
    case ErrorCode::EmptySpeech: return "未检测到语音";
    case ErrorCode::RecognizerNoResult: return "听到了语音，但未识别出文字";
    case ErrorCode::StorageFailure: return "语音配置无法保存";
    default: return "语音请求未完成";
    }
}

inline const char *voiceErrorHint(ErrorCode error) {
    switch (error) {
    case ErrorCode::AudioDeviceMissing: return "请在设置的「语音」页选择麦克风";
    case ErrorCode::AudioStreamSilent: return "请重连耳机或切换到内置麦克风";
    case ErrorCode::EmptySpeech: return "靠近麦克风说话，或检查输入音量";
    case ErrorCode::ModelMissing:
    case ErrorCode::ModelCorrupt:
    case ErrorCode::ModelLoadFailed: return "在设置的「语音」页重新下载并校验模型";
    case ErrorCode::RecognizerNoResult: return "短词或专名可加入个人词库后重试";
    default: return "请稍后重试";
    }
}

} // namespace modernime
