#include "gc/gui/practice/MetronomeLights.h"
#include "gc/gui/Typography.h"

#include "gc/analysis/MetronomeBeat.h"
#include "gc/gui/Accessibility.h"
#include "gc/gui/Theme.h"
#include "gc/gui/practice/PracticeWidgets.h"
#include "gc/support/Localization.h"

namespace gc::gui
{
namespace
{
struct LightGeometry
{
    float size, spacing;
};

LightGeometry geometry (int beats) { return beats > 7 ? LightGeometry { 19.0f, 2.0f } : LightGeometry { 21.0f, 4.0f }; }
} // namespace

MetronomeLights::MetronomeLights (app::AppController& controller) : app (controller)
{
    setComponentID ("metronomeLights");
    setTooltip (gc::tr ("Orange marks beat one. Teal rings mark group starts. For a silent pulse, turn the metronome "
                        "volume down to zero."));
    setTitle (gc::tr ("Visual metronome"));
}

int MetronomeLights::lightCount() const { return app.analysis() ? app.analysis()->beatsPerBar() : 0; }

std::optional<int> MetronomeLights::activeNumber() const
{
    if (! app.analysis())
        return std::nullopt;
    if (const auto beat = app.engine().metronomeBeat (*app.analysis()))
        return beat->number;
    return std::nullopt;
}

juce::String MetronomeLights::beatText (int number, int beatsPerBar)
{
    return gc::tr ("Beat {1} of {2}", juce::String (number), juce::String (beatsPerBar));
}

std::unique_ptr<juce::AccessibilityHandler> MetronomeLights::createAccessibilityHandler()
{
    return accessibility::valueHandler (*this, juce::AccessibilityRole::group, [this] {
        const auto beat = activeNumber();
        return beat ? beatText (*beat, lightCount()) : juce::String();
    });
}

int MetronomeLights::idealWidth() const
{
    const auto count = lightCount();
    if (count == 0)
        return 0;
    const auto g = geometry (count);
    const auto groups = static_cast<float> (meterGroupStarts (app.analysis()->meter()).size());
    return static_cast<int> (std::ceil (6.0f + static_cast<float> (count) * g.size
                                        + static_cast<float> (count - 1) * g.spacing + groups * 4.0f));
}

void MetronomeLights::paint (juce::Graphics& g)
{
    const auto count = lightCount();
    if (count == 0)
        return;
    const auto& analysis = *app.analysis();
    const auto geo = geometry (count);
    const auto groups = meterGroupStarts (analysis.meter());
    const auto beat = app.engine().metronomeBeat (analysis);
    const auto reduceMotion = false;
    const auto secondary = Theme::colour (*this, secondaryTextColourId);

    auto x = 3.0f;
    const auto y = (static_cast<float> (getHeight()) - geo.size) / 2.0f;
    g.setFont (Typography::font (12.0f, FontWeight::bold)); // .system(size: 12, weight: .bold, design: .rounded)
    for (int index = 0; index < count; ++index)
    {
        const auto isGroup = groups.count (index) > 0;
        if (isGroup)
            x += 4.0f;
        const auto active = beat && beat->number == index + 1;
        const auto colour = index == 0 ? practice::orange() : Theme::colour (*this, accentColourId);
        const auto pulse = active && ! reduceMotion ? static_cast<float> (beat->pulse) : 0.0f;
        const juce::Rectangle<float> circle (x, y, geo.size, geo.size);

        if (pulse > 0.0f)
        {
            g.setColour (colour.withAlpha (pulse * 0.35f));
            g.fillEllipse (circle.expanded (4.0f * pulse));
        }
        g.setColour (active ? colour : secondary.withMultipliedAlpha (0.10f));
        g.fillEllipse (circle);
        if (index == 0 || isGroup)
        {
            g.setColour (colour.withAlpha (0.75f));
            g.drawEllipse (circle.reduced (0.75f), 1.5f);
        }
        g.setColour (active ? juce::Colours::black : secondary);
        g.drawText (juce::String (index + 1), circle, juce::Justification::centred, false);
        x += geo.size + geo.spacing;
    }
}
} // namespace gc::gui
