#pragma once

#include <algorithm>
#include <cstdint>
#include <istream>
#include <stdexcept>
#include <vector>

namespace punchy::models {
// PHM2 stores a bounded schedule after each texture name. Frame zero of
// the schedule starts at simulation tick zero, independent of equip time.
class ItemTextureFrames {
    struct Step {
        std::uint32_t until;
        std::uint16_t index;
    };
    std::vector<Step> steps;
    std::uint16_t columns{1}, rows{1};
    bool interpolate{};

public:
    struct UV {
        float x{}, y{}, width{1}, height{1};
        float u(float value) const noexcept { return x + width * value; }
        float v(float value) const noexcept { return y + height * value; }
    };

    // Runtime-generated models can reference vanilla one-frame-per-tick strips.
    static ItemTextureFrames vertical(std::uint16_t count,std::uint16_t first) {
        if (!count || count>256 || first>=count) throw std::invalid_argument("Invalid vertical strip");
        ItemTextureFrames result;
        result.rows=count;
        result.steps.reserve(count);
        for (unsigned i=0;i<count;++i)
            result.steps.push_back({i+1,std::uint16_t((first+i)%count)});
        return result;
    }

    static ItemTextureFrames read(std::istream& input) {
        auto word = [&] {
            unsigned char b[2];
            if (!input.read(reinterpret_cast<char*>(b),2))
                throw std::runtime_error("Truncated texture animation");
            return std::uint16_t(b[0] | (unsigned(b[1]) << 8));
        };
        ItemTextureFrames result;
        unsigned count = word();
        if (!count) return result;
        result.columns = word();
        result.rows = word();
        unsigned flags = word();
        auto cells = unsigned(result.columns) * result.rows;
        if (!cells || cells > 256 || count > 256 || flags > 1)
            throw std::runtime_error("Invalid texture animation dimensions");
        result.interpolate = flags == 1;
        result.steps.reserve(count);
        std::uint32_t end = 0;
        for (unsigned i=0; i<count; ++i) {
            auto index = word();
            auto duration = word();
            if (index >= cells || !duration)
                throw std::runtime_error("Invalid texture animation frame");
            end += duration;
            result.steps.push_back({end,index});
        }
        return result;
    }

    // A true value means that the original strip was retained. at() then
    // selects discrete frames only. bake_texture supplies intermediate frames.
    bool needsInterpolation() const noexcept { return interpolate; }
    std::uint32_t period() const noexcept { return steps.empty() ? 0u : steps.back().until; }
    UV at(std::int64_t tick) const noexcept {
        if (steps.empty()) return {};
        auto time = std::uint32_t(std::max<std::int64_t>(tick,0) % period());
        auto it = std::upper_bound(steps.begin(),steps.end(),time,
            [](std::uint32_t t, Step const& step) { return t < step.until; });
        return {float(it->index % columns) / columns, float(it->index / columns) / rows,
                1.f / columns, 1.f / rows};
    }
};
} // namespace punchy::models
