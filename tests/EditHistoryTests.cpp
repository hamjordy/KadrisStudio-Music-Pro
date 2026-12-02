#include "timeline/EditHistory.h"
#include "audio/MultitrackRenderPlan.h"

#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
void expect(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main()
{
    using State = std::vector<int>;
    kadris::timeline::EditHistory<State> history(3);

    State state { 1 };
    expect(!history.canUndo() && !history.canRedo(), "new history must start empty");

    history.record(state);
    expect(history.peekUndo() != nullptr && *history.peekUndo() == State { 1 },
           "peekUndo must expose the pending snapshot without changing history");
    expect(history.undoCount() == 1, "peekUndo must not consume the undo snapshot");
    state = { 1, 2 };
    auto previous = history.undo(state);
    expect(previous.has_value() && *previous == State { 1 },
           "undo must restore the previous snapshot");
    expect(history.canRedo(), "undo must make redo available");
    expect(history.peekRedo() != nullptr && *history.peekRedo() == State { 1, 2 },
           "peekRedo must expose the pending redo snapshot without changing history");
    expect(history.redoCount() == 1, "peekRedo must not consume the redo snapshot");

    state = std::move(*previous);
    auto next = history.redo(state);
    expect(next.has_value() && *next == State { 1, 2 },
           "redo must restore the state that was undone");
    state = std::move(*next);
    expect(!history.canRedo(), "redo stack must empty after redo");

    history.record(state);
    state.push_back(3);
    history.record(state);
    state.push_back(4);
    auto undone = history.undo(state);
    expect(undone.has_value() && *undone == State({ 1, 2, 3 }),
           "undo must return the most recent prior state");
    state = std::move(*undone);
    history.record(state);
    expect(!history.canRedo(), "a new edit after undo must clear redo history");

    kadris::timeline::EditHistory<State> bounded(2);
    State one { 1 }, two { 1, 2 }, three { 1, 2, 3 };
    bounded.record(one);
    bounded.record(two);
    bounded.record(three);
    expect(bounded.undoCount() == 2, "history must respect its configured limit");

    kadris::timeline::EditHistory<State> disabled(0);
    disabled.record(one);
    expect(!disabled.canUndo(), "zero-capacity history must disable snapshots");

    // Audio payloads remain shared across copied history snapshots.
    auto source = std::make_shared<kadris::audio::SharedAudioSource>();
    source->left = { 0.1f, 0.2f, 0.3f, 0.4f };
    kadris::audio::OwnedAudioClip clip;
    clip.sharedSource = source;
    clip.length = source->left.size();
    kadris::audio::OwnedAudioTrack audioTrack;
    audioTrack.clips.push_back(clip);
    using AudioState = std::vector<kadris::audio::OwnedAudioTrack>;
    kadris::timeline::EditHistory<AudioState> audioHistory(4);
    AudioState audioState { audioTrack };
    audioHistory.record(audioState);
    audioState[0].clips[0].timelineStart = 128;
    auto audioPrevious = audioHistory.undo(audioState);
    expect(audioPrevious.has_value(), "audio history must restore a shared-source snapshot");
    expect((*audioPrevious)[0].clips[0].sharedSource.get() == source.get(),
           "history snapshots must retain the same immutable audio source");
    expect((*audioPrevious)[0].clips[0].leftSamples().size() == 4,
           "shared audio samples must remain available after snapshot restore");

    std::cout << "All EditHistory tests passed.\n";
    return EXIT_SUCCESS;
}
