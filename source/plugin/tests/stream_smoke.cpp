#include "StreamEngine.h"
#include <juce_events/juce_events.h>
#include <array>
#include <cmath>
#include <iostream>

int main(int argc, char* argv[])
{
    if (argc != 2)
        return 2;

    juce::ScopedJuceInitialiser_GUI init;
    fmradio::StreamEngine engine;
    engine.play(juce::String::fromUTF8(argv[1]));

    const auto deadline = juce::Time::getMillisecondCounterHiRes() + 15000.0;
    std::array<float, 8192> samples {};
    while (juce::Time::getMillisecondCounterHiRes() < deadline)
    {
        if (engine.isPrimed())
        {
            const auto frames = engine.popStereo(samples.data(), (int) samples.size() / 2);
            double energy = 0.0;
            for (int i = 0; i < frames * 2; ++i)
            {
                const auto sample = samples[(size_t) i];
                if (!std::isfinite(sample))
                    return 3;
                energy += sample * sample;
            }

            if (frames > 0 && energy / (frames * 2) > 0.00001)
            {
                std::cout << "Decoded signal from " << argv[1] << '\n';
                return 0;
            }
        }
        juce::Thread::sleep(10);
    }

    std::cerr << "No decoded signal from " << argv[1] << '\n';
    return 1;
}
