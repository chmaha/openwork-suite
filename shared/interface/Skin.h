#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

class Skin : public juce::LookAndFeel_V4
{
public:
    enum Weight { light, medium, bold };
    enum class Icon { none, undo, redo, back, next, listen, remove, power, size, star, starred, close, down, link };

    Skin();
    static juce::Font font (float height, Weight weight = medium);
    static juce::Colour glass (int band);
    static juce::Path lozenge (juce::Point<float> centre, float radius);
    static juce::Path icon (Icon, juce::Rectangle<float>);

    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getPopupMenuFont() override { return font (14.5f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (14); }
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool, bool, bool, bool, bool, const juce::String&, const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;

    static const juce::Colour night, dusk, panel, raised, rim, ivory, muted, faint;
};

class Tool : public juce::TextButton
{
public:
    Tool (const juce::String& name, Skin::Icon i = Skin::Icon::none) : juce::TextButton (name), icon (i) { setTitle (name); }
    Skin::Icon icon;
    bool dot = false;
    std::function<void()> onMenu;
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (onMenu == nullptr || ! e.mods.isPopupMenu()) return juce::TextButton::mouseDown (e);
        onMenu();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onMenu == nullptr || ! e.mods.isPopupMenu()) juce::TextButton::mouseUp (e);
    }
};

class Choice : public juce::ComboBox
{
public:
    std::function<void (juce::PopupMenu&)> more;
    void showPopup() override;
};

class Grip
{
public:
    void press (const juce::MouseEvent&);
    void drag (const juce::MouseEvent&);
    void release (juce::Component&, const juce::MouseEvent&);

private:
    juce::Point<float> home;
    bool held = false;
};

class Dial : public juce::Slider
{
public:
    Dial() : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow)
    {
        setTextBoxStyle (juce::Slider::TextBoxBelow, false, 86, 22);
        setMouseDragSensitivity (220);
    }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    juce::Point<float> last, slow;
    Grip grip;
};

class Stepper : public juce::Slider
{
public:
    Stepper() : juce::Slider (juce::Slider::LinearBarVertical, juce::Slider::NoTextBox) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void put (double value);
    std::vector<double> steps;
    std::function<bool (double)> fits;
    std::function<juce::String()> words;

private:
    void menu();
    double inside (double value) const;
    juce::Point<float> last;
    double from = 0, wheel = 0;
    std::unique_ptr<ScopedDragNotification> drag;
    Grip grip;
};
