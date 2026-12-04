#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <xaudio2.h>

#include "app/GameAudio.h"

#include <memory>
#include <string>

namespace prince {
namespace {

using Microsoft::WRL::ComPtr;
constexpr DWORD FirstAudioStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);

// Initialize가 개별 파일을 열 수 없거나 장치를 준비하지 못했을 때 부른다. 게임을 멈추는 대신
// 경로명을 Windows 디버그 출력으로 남겨 에셋 배치 문제를 확인할 수 있게 한다.
void ReportAudioIssue(const std::filesystem::path& path)
{
    const std::wstring message = L"Escape Mirror | 효과음 준비 실패: " + path.wstring() + L"\n";
    OutputDebugStringW(message.c_str());
}

// LoadClip의 시작 시점에 Media Foundation Source Reader를 호출한다. PCM 샘플을 끝까지 읽어
// XAudio2가 재생 이벤트에서 곧바로 참조할 연속 버퍼를 만들고 스트림·크기 실패를 전달한다.
bool ReadPcm(IMFSourceReader& reader, std::vector<std::uint8_t>& output)
{
    for (;;) {
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        const HRESULT result = reader.ReadSample(FirstAudioStream, 0, nullptr,
                                                 &flags, nullptr, sample.GetAddressOf());
        if (FAILED(result) || (flags & MF_SOURCE_READERF_ERROR) != 0) {
            return false;
        }
        if (sample) {
            ComPtr<IMFMediaBuffer> buffer;
            if (FAILED(sample->ConvertToContiguousBuffer(buffer.GetAddressOf()))) {
                return false;
            }
            BYTE* data = nullptr;
            DWORD length = 0;
            if (FAILED(buffer->Lock(&data, nullptr, &length))) {
                return false;
            }
            const bool fits = length <= XAUDIO2_MAX_BUFFER_BYTES - output.size();
            if (fits && data && length > 0) {
                output.insert(output.end(), data, data + length);
            }
            buffer->Unlock();
            if (!fits) {
                return false;
            }
        }
        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
            return !output.empty();
        }
    }
}

}

// GameApp의 멤버 소멸에서 호출된다. 비동기 소스 보이스의 참조를 먼저 끊어 PCM 수명과 맞추고,
// 마스터 보이스와 오디오 엔진을 정리한 뒤 이 객체가 초기화한 COM/MF의 균형을 맞춘다.
GameAudio::~GameAudio()
{
    if (motion_.voice) {
        motion_.voice->DestroyVoice();
    }
    if (item_.voice) {
        item_.voice->DestroyVoice();
    }
    if (output_) {
        output_->DestroyVoice();
    }
    if (engine_) {
        engine_->Release();
    }
    if (ownsMediaFoundation_) {
        MFShutdown();
    }
    if (ownsCom_) {
        CoUninitialize();
    }
}

// GameApp::Run이 창을 만들기 전에 한 번 호출한다. EXE 기준 sound 폴더에서 두 MP3를 로드하고
// 독립 XAudio2 소스 보이스를 만들며 준비되지 않은 장치 또는 파일은 조용히 건너뛸 수 있게 한다.
bool GameAudio::Initialize(const std::filesystem::path& assetFolder)
{
    const auto sound = assetFolder / L"sound";
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ownsCom_ = SUCCEEDED(apartment);
    if (!ownsCom_ && apartment != RPC_E_CHANGED_MODE) {
        ReportAudioIssue(sound);
        return false;
    }
    ownsMediaFoundation_ = SUCCEEDED(MFStartup(MF_VERSION));
    if (!ownsMediaFoundation_ || FAILED(XAudio2Create(&engine_)) ||
        FAILED(engine_->CreateMasteringVoice(&output_))) {
        ReportAudioIssue(sound);
        return false;
    }

    const auto motionFile = sound / L"jump.mp3";
    const auto itemFile = sound / L"item.mp3";
    const bool motionReady = LoadClip(motionFile, motion_);
    const bool itemReady = LoadClip(itemFile, item_);
    if (!motionReady) {
        ReportAudioIssue(motionFile);
    }
    if (!itemReady) {
        ReportAudioIssue(itemFile);
    }
    return motionReady && itemReady;
}

// Initialize가 실패해도 한 음원의 문제로 다른 음원이 빠지지 않도록 개별 호출한다. Source Reader에서
// MP3를 PCM으로 요청하고 형식과 샘플이 유효할 때만 재생에 쓸 XAudio2 보이스를 생성한다.
bool GameAudio::LoadClip(const std::filesystem::path& file, Clip& clip) const
{
    ComPtr<IMFSourceReader> reader;
    ComPtr<IMFMediaType> pcm;
    if (FAILED(MFCreateSourceReaderFromURL(file.c_str(), nullptr, reader.GetAddressOf())) ||
        FAILED(MFCreateMediaType(pcm.GetAddressOf())) ||
        FAILED(pcm->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
        FAILED(pcm->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)) ||
        FAILED(reader->SetCurrentMediaType(FirstAudioStream, nullptr, pcm.Get()))) {
        return false;
    }

    ComPtr<IMFMediaType> format;
    WAVEFORMATEX* waveFormat = nullptr;
    UINT32 formatBytes = 0;
    if (FAILED(reader->GetCurrentMediaType(FirstAudioStream, format.GetAddressOf())) ||
        FAILED(MFCreateWaveFormatExFromMFMediaType(format.Get(), &waveFormat, &formatBytes))) {
        return false;
    }
    const std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> wave(waveFormat, CoTaskMemFree);
    if (!wave || formatBytes < sizeof(WAVEFORMATEX) || !ReadPcm(*reader.Get(), clip.pcm) ||
        FAILED(engine_->CreateSourceVoice(&clip.voice, wave.get()))) {
        clip.pcm.clear();
        return false;
    }
    return true;
}

// PlayMotion과 PlayItem에서 이벤트가 발생할 때 호출한다. 이전 동일 보이스의 큐를 비우고
// 수명이 보장된 PCM을 전달한다. XAudio2는 재생을 별도로 처리해 렌더링 콜백을 기다리게 하지 않는다.
void GameAudio::Play(const Clip& clip)
{
    if (!clip.voice) {
        return;
    }
    clip.voice->Stop();
    clip.voice->FlushSourceBuffers();

    XAUDIO2_BUFFER buffer{};
    buffer.Flags = XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes = static_cast<UINT32>(clip.pcm.size());
    buffer.pAudioData = clip.pcm.data();
    if (SUCCEEDED(clip.voice->SubmitSourceBuffer(&buffer))) {
        clip.voice->Start();
    }
}

// GameApp::UpdatePlaying이 점프 이륙과 실제 지면 이동 이벤트에서 호출한다. 두 이벤트 모두
// 같은 jump.mp3의 소스 보이스를 사용하므로 짧은 동작 효과음이 동시에 누적되지 않는다.
void GameAudio::PlayMotion() const
{
    Play(motion_);
}

// GameApp::UpdatePlaying이 수집 마스크가 바뀐 프레임에 호출한다. 아이템 보이스는 이동 보이스와
// 분리되어 걷는 중 수집해도 item.mp3가 재생된다.
void GameAudio::PlayItem() const
{
    Play(item_);
}

// GameApp의 포커스 상실과 재시작·탈출 이벤트에서 호출한다. 재생 중인 소스 큐를 비워
// 나중에 중단 상태 또는 우주 비행 화면으로 이동음이 이어지지 않게 한다.
void GameAudio::Reset() const
{
    for (IXAudio2SourceVoice* voice : {motion_.voice, item_.voice}) {
        if (voice) {
            voice->Stop();
            voice->FlushSourceBuffers();
        }
    }
}

}
