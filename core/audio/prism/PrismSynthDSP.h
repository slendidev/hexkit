#pragma once

namespace HexKit {

struct PrismSynthDSP {
    struct Controls {
        int engine = 8;
        float note = 60.0f;
        float harmonics = 0.5f;
        float timbre = 0.5f;
        float morph = 0.5f;
        float decay = 0.5f;
        float colour = 0.5f;
    };
    struct Frame { float main; float aux; };
    static constexpr int engine_count = 24;

    PrismSynthDSP();
    ~PrismSynthDSP();
    PrismSynthDSP(const PrismSynthDSP&) = delete;
    PrismSynthDSP& operator=(const PrismSynthDSP&) = delete;

    void reset();
    void trigger();
    void release();
    Frame render(const Controls&, double sample_rate);

private:
    struct State;
    State* state_;
};

} // namespace HexKit
