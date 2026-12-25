#pragma once
#include "Bench.h"

// Runs a plugin in a layout with one level for each speaker and returns the levels coming out

struct Surround
{
    explicit Surround (juce::AudioChannelSet s) : set (s)
    {
        made.reset (createPluginFilter());
        juce::AudioProcessor::BusesLayout l = made->getBusesLayout();
        l.inputBuses.getReference (0) = l.outputBuses.getReference (0) = set;
        fits = made->setBusesLayout (l);
        for (auto* q : p().getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        made->setRateAndBufferSizeDetails (48000, 512);
        made->prepareToPlay (48000, 512);
    }
    Base& p() { return dynamic_cast<Base&> (*made); }
    int at (const char* name) { return p().speakers().labels.indexOf (name); }
    std::vector<double> play (int blocks, const std::function<double (int channel, juce::int64 clock)>& wave)
    {
        std::vector<double> sum ((size_t) set.size(), 0);
        juce::AudioBuffer<float> b (made->getTotalNumInputChannels(), 512);
        juce::MidiBuffer none;
        for (int k = 0; k < blocks; ++k)
        {
            b.clear();
            for (int i = 0; i < 512; ++i, ++clock)
                for (int c = 0; c < set.size(); ++c) b.setSample (c, i, (float) wave (c, clock));
            made->processBlock (b, none);
            if (k < blocks - 8) continue;
            for (int c = 0; c < set.size(); ++c)
                for (int i = 0; i < 512; ++i) sum[(size_t) c] += b.getSample (c, i) * (double) b.getSample (c, i) / (8 * 512);
        }
        for (auto& x : sum) x = 10 * std::log10 (2 * x + 1e-20);
        return sum;
    }
    std::vector<double> tones (int blocks, const std::vector<double>& levels) { return play (blocks, [&] (int c, juce::int64 t) { return std::pow (10, levels[(size_t) c] / 20) * std::sin (2 * juce::MathConstants<double>::pi * 1000 * (double) (t % 48000) / 48000); }); }

    void window (Bench& bench, const std::vector<double>& levels)
    {
        const std::unique_ptr<juce::AudioProcessorEditor> shown (p().createEditor());
        auto& frame = dynamic_cast<Frame&> (*shown);
        frame.tick();
        auto* a = frame.speakers();
        bench.check ("the speaker panel is offered in surround", a != nullptr && a->door.isVisible() && ! a->isVisible());
        if (a == nullptr) return;
        a->turn (true);
        tones (60, levels);
        for (int i = 0; i < 4; ++i) frame.tick();
        bool apart = true;
        const auto& pairs = p().speakers().pairs;
        std::vector<juce::Rectangle<float>> boxes;
        for (int i = 0; i < (int) pairs.size(); ++i) for (bool second : { false, true }) if (! second || ! pairs[(size_t) i].single()) boxes.push_back (a->box (i, second));
        for (size_t i = 0; i < boxes.size(); ++i)
        {
            apart = apart && a->getLocalBounds().toFloat().contains (boxes[i]);
            for (size_t k = i + 1; k < boxes.size(); ++k) apart = apart && ! boxes[i].intersects (boxes[k]);
        }
        bench.check ("  no two speakers cover each other", apart && (int) boxes.size() == set.size());
        if (const char* to = std::getenv ("SURROUND_PICTURE"))
        {
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (to));
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (frame.createComponentSnapshot (frame.getLocalBounds()), out);
        }
        frame.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        bench.check ("  Escape closes it", ! a->isVisible());
    }

    juce::AudioChannelSet set;
    std::unique_ptr<juce::AudioProcessor> made;
    bool fits = false;
    juce::int64 clock = 0;
};
