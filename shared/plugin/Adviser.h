#pragma once
#include "Base.h"
#include "Catch.h"
#include "Skin.h"
#include <mutex>

class Adviser : public juce::Component
{
public:
    struct Words { const char *purpose, *less, *more, *use, *note; };
    Adviser (Base&, Skin&, Catch& main, Catch* other, Words);
    ~Adviser() override;
    void turn (bool on);
    void listen (bool);
    void hear (std::vector<float> main, std::vector<float> other, double rate);
    void advance();
    void aim (double way) { slider.setValue (way * 100, juce::sendNotificationSync); }
    void use();
    bool working() const { return busy; }
    bool open() const { return isVisible(); }
    virtual bool ready() const = 0;
    void paint (juce::Graphics&) override;
    void resized() override;
    Tool door { "Suggest" };
    std::function<void()> changed;

protected:
    struct Row { juce::String name, value, unit; };
    using Publish = std::function<void()>;
    using Work = std::function<Publish (const std::vector<float>&, const std::vector<float>&, double rate, const std::atomic<int>& turn, int mine)>;
    virtual Work work() = 0;
    virtual void picture (juce::Graphics&, juce::Rectangle<float>) = 0;
    virtual std::vector<Row> rows() const = 0;
    virtual void write() = 0;
    virtual void forget() = 0;
    virtual juce::String depends() const = 0;
    virtual juce::String trouble() const { return {}; }
    virtual int extra() const { return 0; }
    juce::Rectangle<int> more() const { return getLocalBounds().removeFromRight (side).reduced (16, 14).withTrimmedTop (112).withHeight (extra()); }
    void stop();
    double way() const { return slider.getValue() / 100; }
    juce::Rectangle<float> canvas() const { return getLocalBounds().toFloat().withTrimmedRight ((float) side); }
    static void text (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification, juce::Colour, float size = 13, Skin::Weight weight = Skin::medium);
    static juce::String number (double v, int digits = 1);
    static constexpr int side = 318;
    Base& base;

private:
    void begin();
    Catch& caught;
    Catch* beside;
    Words words;
    std::shared_ptr<const std::vector<float>> sound, second;
    double rate = 48000;
    juce::String message, around;
    int quiet = 0;
    std::atomic<int> round { 0 };
    std::atomic<bool> busy { false };
    std::mutex desk;
    Publish arrived;
    Tool ear { "Listen" }, apply;
    juce::Slider slider;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork suggest").withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::low) };
};
