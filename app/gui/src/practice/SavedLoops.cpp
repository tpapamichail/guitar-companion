#include "gc/gui/practice/SavedLoops.h"
#include "gc/gui/Typography.h"

#include "gc/gui/practice/PracticeFormat.h"
#include "gc/support/Localization.h"

namespace gc::gui
{
namespace
{
const juce::Font headlineFont() { return Typography::font (TextStyle::body, FontWeight::semibold); }
const juce::Font captionFont() { return Typography::font (TextStyle::caption); }
constexpr int headerHeight = 24;

juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }

/** A round "repeat.circle.fill": the repeat glyph knocked out of a disc. */
juce::Path activeRepeat (juce::Rectangle<float> area)
{
    juce::Path p;
    const auto side = juce::jmin (area.getWidth(), area.getHeight());
    const auto disc = area.withSizeKeepingCentre (side, side);
    p.addEllipse (disc);
    auto inner = practice::glyphs::repeat (disc.reduced (side * 0.22f));
    inner.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f, disc.getCentreX(), 0.0f));
    p.addPath (inner);
    p.setUsingNonZeroWinding (false);
    return p;
}
} // namespace

/** One saved loop. Rows are reused, never deleted while the list lives, so a
    row's own button or editor can change the list safely. */
class SavedLoops::Row final : public juce::Component
{
public:
    Row (SavedLoops& owner, int index)
        : list (owner),
          activate ("savedLoop." + juce::String (index) + ".activate", practice::glyphs::repeat),
          rename ("savedLoop." + juce::String (index) + ".rename", practice::glyphs::pencil),
          remove ("savedLoop." + juce::String (index) + ".delete", practice::glyphs::trash)
    {
        activate.setTint (accentColourId);
        activate.setFont (Typography::font (TextStyle::body));
        rename.setTint (secondaryTextColourId);
        remove.setTint (secondaryTextColourId);
        name.setComponentID ("savedLoop." + juce::String (index) + ".name");
        name.setFont (Typography::font (TextStyle::body));
        for (juce::Component* child : std::initializer_list<juce::Component*> { &activate, &rename, &remove })
            addAndMakeVisible (child);
        addChildComponent (name);

        activate.onClick = [this] { list.app.activate (loop); };
        rename.onClick = [this] {
            list.editing = loop.id;
            list.refresh();
            // Only a component on screen can take the focus (JUCE asserts otherwise).
            if (name.isShowing())
                name.grabKeyboardFocus();
        };
        remove.onClick = [this] {
            if (const auto song = list.currentSong())
                list.app.remove (loop, *song);
            list.refresh();
        };
        name.onReturnKey = [this] {
            if (const auto song = list.currentSong())
                list.app.rename (loop, name.getText().toStdString(), *song);
            list.editing.reset();
            list.refresh();
        };
        name.onEscapeKey = [this] {
            list.editing.reset();
            list.refresh();
        };
    }

    void show (const SavedLoop& saved, bool isActive, bool isEditing)
    {
        const auto startEditing = isEditing && ! name.isVisible();
        loop = saved;
        activate.setText (utf8 (saved.name));
        activate.setGlyph (isActive ? practice::IconButton::Glyph (activeRepeat) : practice::IconButton::Glyph (practice::glyphs::repeat));
        rename.setTooltip (gc::tr ("Rename"));
        remove.setTooltip (gc::tr ("Delete loop"));
        name.setTextToShowWhenEmpty (gc::tr ("Loop name"), Theme::colour (*this, secondaryTextColourId));
        if (startEditing)
            name.setText (utf8 (saved.name), false);
        name.setVisible (isEditing);
        activate.setVisible (! isEditing);
        range = practice::loopRangeText (saved.region);
        resized();
        repaint();
    }

    void resized() override
    {
        auto bounds = getLocalBounds();
        remove.setBounds (bounds.removeFromRight (24));
        bounds.removeFromRight (4);
        rename.setBounds (bounds.removeFromRight (24));
        bounds.removeFromRight (8);
        const auto leading = juce::jmin (220, bounds.getWidth() - practice::textWidth (captionFont(), range) - 8);
        activate.setBounds (bounds.withWidth (juce::jmin (activate.idealWidth(), leading)));
        name.setBounds (bounds.withWidth (leading).withSizeKeepingCentre (leading, 24));
        rangeArea = bounds.withTrimmedLeft ((name.isVisible() ? leading : activate.getWidth()) + 8);
    }

    void paint (juce::Graphics& g) override
    {
        g.setFont (captionFont());
        g.setColour (Theme::colour (*this, secondaryTextColourId));
        g.drawText (range, rangeArea, juce::Justification::centredLeft, false);
    }

    SavedLoops& list;
    SavedLoop loop = SavedLoop::make ("", LoopRegion::unchecked (0, 1));
    practice::IconButton activate, rename, remove;
    juce::TextEditor name;
    juce::String range;
    juce::Rectangle<int> rangeArea;
};

SavedLoops::SavedLoops (app::AppController& controller) : app (controller)
{
    setComponentID ("savedLoops");
    refresh();
}

SavedLoops::~SavedLoops() = default;

std::optional<Song> SavedLoops::currentSong() const
{
    const auto& id = app.loadedSongID();
    return id ? app.song (*id) : std::nullopt;
}

void SavedLoops::refresh()
{
    const auto song = currentSong();
    const auto loops = song ? song->loops : std::vector<SavedLoop> {};
    count = static_cast<int> (loops.size());
    while (static_cast<int> (rows.size()) < count)
    {
        rows.push_back (std::make_unique<Row> (*this, static_cast<int> (rows.size())));
        addChildComponent (*rows.back());
    }
    if (editing && std::none_of (loops.begin(), loops.end(), [this] (const SavedLoop& l) { return l.id == *editing; }))
        editing.reset();
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const auto visible = static_cast<int> (i) < count;
        rows[i]->setVisible (visible);
        if (visible)
            rows[i]->show (loops[i], app.loop() == loops[i].region, editing == loops[i].id);
    }
    resized();
    repaint();
}

int SavedLoops::rowCount() const { return count; }

int SavedLoops::preferredHeight() const { return count == 0 ? 0 : headerHeight + 6 + count * rowHeight; }

void SavedLoops::resized()
{
    auto bounds = getLocalBounds();
    bounds.removeFromTop (headerHeight + 6);
    for (int i = 0; i < count; ++i)
        rows[static_cast<std::size_t> (i)]->setBounds (bounds.removeFromTop (rowHeight));
}

void SavedLoops::paint (juce::Graphics& g)
{
    if (count == 0)
        return;
    g.setFont (headlineFont());
    g.setColour (Theme::colour (*this, primaryTextColourId));
    g.drawText (gc::tr ("Saved Loops"), getLocalBounds().removeFromTop (headerHeight), juce::Justification::centredLeft, false);
}
} // namespace gc::gui
