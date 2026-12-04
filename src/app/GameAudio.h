#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

struct IXAudio2;
struct IXAudio2MasteringVoice;
struct IXAudio2SourceVoice;

namespace prince {

class GameAudio {
public:
    // GameApp이 생성될 때 빈 오디오 상태를 준비한다. 장치와 에셋은 실제 Run 시점까지 열지 않는다.
    GameAudio() = default;

    // 보이스와 PCM 소유권이 중복되지 않도록 앱 인스턴스에 고정한다.
    GameAudio(const GameAudio&) = delete;
    GameAudio& operator=(const GameAudio&) = delete;

    // 앱의 수명 종료 시 호출된다. 모든 비동기 보이스를 닫은 뒤 PCM과 Media Foundation을 해제한다.
    ~GameAudio();

    // 앱 시작 시 EXE 옆 에셋 경로를 전달받아 MP3를 PCM으로 디코딩한다. 준비에 실패한 음원만 생략한다.
    bool Initialize(const std::filesystem::path& assetFolder);

    // 지면 이동 거리가 기준을 넘거나 착지한 프레임에 앱이 호출한다.
    void PlayWalk() const;

    // 지면에서 공중으로 이륙한 프레임에 앱이 호출한다.
    void PlayJump() const;

    // 세션의 수집 마스크에 새 비트가 생겼을 때 앱이 호출한다.
    void PlayItem() const;

    // 창의 포커스 상실, 재시작, 탈출 전환 시 반복 음원을 중단하고 큐를 비운다.
    void Reset() const;

private:
    struct Clip {
        std::vector<std::uint8_t> pcm;
        IXAudio2SourceVoice* voice = nullptr;
    };

    // Initialize에서 COM, Media Foundation, 출력 장치가 준비된 뒤 개별 음원을 읽는다.
    bool LoadClip(const std::filesystem::path& file, Clip& clip) const;

    // 앱 이벤트가 요청한 PCM을 처음부터 비동기로 큐에 넣는다. 실패한 음원은 보이스가 비어 있다.
    static void Play(const Clip& clip);

    // 재생을 다시 시작하거나 중단할 때 보이스를 멈추고 이전 PCM 큐를 비운다.
    static void Stop(const Clip& clip);

    Clip walk_; // 걷기와 착지의 PCM 및 소스 보이스다.
    Clip jump_; // 이륙의 PCM 및 소스 보이스다.
    Clip item_; // 아이템 수집의 PCM 및 소스 보이스다.
    IXAudio2* engine_ = nullptr;
    IXAudio2MasteringVoice* output_ = nullptr;
    bool ownsCom_ = false;
    bool ownsMediaFoundation_ = false;
};

}
