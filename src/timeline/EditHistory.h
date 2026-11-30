#pragma once

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kadris::timeline
{
// Bounded snapshot history for non-real-time project editing.
// Store snapshots on the message/UI thread, never from the audio callback.
// For audio projects, keep sample payloads in shared immutable source objects so
// copying a State duplicates metadata/shared_ptr handles, not decoded audio.
template <typename State>
class EditHistory
{
public:
    explicit EditHistory(std::size_t maximumStates = 100) noexcept
        : maximumStates_(maximumStates)
    {
    }

    void record(const State& current)
    {
        if (maximumStates_ == 0)
            return;

        undoStates_.push_back(current);
        if (undoStates_.size() > maximumStates_)
            undoStates_.erase(undoStates_.begin());
        redoStates_.clear();
    }

    [[nodiscard]] const State* peekUndo() const noexcept
    {
        return undoStates_.empty() ? nullptr : &undoStates_.back();
    }

    [[nodiscard]] const State* peekRedo() const noexcept
    {
        return redoStates_.empty() ? nullptr : &redoStates_.back();
    }

    [[nodiscard]] std::optional<State> undo(const State& current)
    {
        if (undoStates_.empty())
            return std::nullopt;

        redoStates_.push_back(current);
        State previous = std::move(undoStates_.back());
        undoStates_.pop_back();
        return previous;
    }

    [[nodiscard]] std::optional<State> redo(const State& current)
    {
        if (redoStates_.empty())
            return std::nullopt;

        undoStates_.push_back(current);
        if (undoStates_.size() > maximumStates_)
            undoStates_.erase(undoStates_.begin());
        State next = std::move(redoStates_.back());
        redoStates_.pop_back();
        return next;
    }

    void clear() noexcept
    {
        undoStates_.clear();
        redoStates_.clear();
    }

    [[nodiscard]] bool canUndo() const noexcept { return !undoStates_.empty(); }
    [[nodiscard]] bool canRedo() const noexcept { return !redoStates_.empty(); }
    [[nodiscard]] std::size_t undoCount() const noexcept { return undoStates_.size(); }
    [[nodiscard]] std::size_t redoCount() const noexcept { return redoStates_.size(); }

private:
    std::size_t maximumStates_;
    std::vector<State> undoStates_;
    std::vector<State> redoStates_;
};
} // namespace kadris::timeline
