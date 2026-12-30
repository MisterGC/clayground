// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "place.h"

#include <algorithm>
#include <cmath>

namespace clay::sound {

namespace {
// The far ear's delay and the end of its dullness
constexpr double TAIL_SECONDS = 0.005;
} // namespace

void Place::process(const float *mono, float *out, int frames, int sampleRate)
{
    if (rate_ != sampleRate) {
        rate_ = sampleRate;
        ears_ = std::make_unique<Ears>(sampleRate);
        size_t size = 8;
        while (size < size_t(Ears::FAR_SECONDS * sampleRate) + 8) size *= 2;
        line_.assign(size, 0.0f);
        left_ = 0;
    }
    if (mono)
        left_ = std::max(1, int(TAIL_SECONDS * sampleRate));
    const float pan = this->pan(), volume = this->volume();
    // What was `back` samples ago. The curve needs one more after it: right
    // now that one is not known yet, and goes on as the last two did.
    const auto ago = [this](double seconds) {
        const double back = seconds * rate_;
        const auto whole = int64_t(std::ceil(back));
        const int64_t b = now_ - whole;
        const float c = whole > 0 ? at(b + 1) : at(b);
        const float d = whole > 1 ? at(b + 2) : 2.0f * c - at(b);
        return betweenSamples(at(b - 1), at(b), c, d, float(whole - back));
    };
    const int heard = mono ? frames : std::min(frames, left_);
    for (int i = 0; i < heard; ++i) {
        line_[size_t(now_) & (line_.size() - 1)] = mono ? mono[i] : 0.0f;
        float left = 0.0f, right = 0.0f;
        ears_->hear(ago, pan, volume, left, right);
        out[2 * i] += left;
        out[2 * i + 1] += right;
        ++now_;
    }
    if (mono)
        return;
    left_ -= heard;
    if (left_ == 0) {
        ears_->rest();
        std::fill(line_.begin(), line_.end(), 0.0f);
    }
}

} // namespace clay::sound
