#include "gc/gui/platform/WindowChrome.h"

#import <AppKit/AppKit.h>
#import <objc/runtime.h>

/** Keeps the traffic lights centred in the toolbar band: AppKit puts them
    back at their default place whenever it lays out the title bar. */
@interface GCWindowChromeKeeper : NSObject
@property (nonatomic) CGFloat bandHeight;
@property (nonatomic, assign) NSWindow* window; // owns this keeper
- (void) relayout;
@end

namespace
{
const void* keeperKey = &keeperKey;
constexpr CGFloat firstLightCentreX = 25.0;
constexpr CGFloat lightSpacing = 20.0;

NSWindow* nativeWindow (juce::Component& component)
{
    auto* top = component.getTopLevelComponent();
    auto* peer = top != nullptr ? top->getPeer() : nullptr;
    if (peer == nullptr)
        return nil;
    auto* view = (NSView*) peer->getNativeHandle();
    return view != nil ? view.window : nil;
}

NSView* juceView (juce::Component& component)
{
    auto* top = component.getTopLevelComponent();
    auto* peer = top != nullptr ? top->getPeer() : nullptr;
    return peer != nullptr ? (NSView*) peer->getNativeHandle() : nil;
}

NSArray<NSButton*>* lights (NSWindow* window)
{
    NSMutableArray<NSButton*>* buttons = [NSMutableArray array];
    for (auto kind : { NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton })
        if (NSButton* button = [window standardWindowButton: kind])
            [buttons addObject: button];
    return buttons;
}

bool isFullScreen (NSWindow* window) { return (window.styleMask & NSWindowStyleMaskFullScreen) != 0; }

void layoutLights (NSWindow* window, CGFloat bandHeight)
{
    auto* buttons = lights (window);
    if (buttons.count == 0 || isFullScreen (window))
        return;
    NSView* titlebar = buttons[0].superview;
    NSView* container = titlebar.superview;
    if (container == nil)
        return;
    auto frame = container.frame;
    frame.size.height = bandHeight;
    frame.origin.y = NSHeight (window.frame) - bandHeight;
    container.frame = frame;
    titlebar.frame = NSMakeRect (0, 0, NSWidth (frame), bandHeight);

    for (NSUInteger i = 0; i < buttons.count; ++i)
    {
        auto* button = buttons[i];
        const auto size = button.frame.size;
        const auto centreX = firstLightCentreX + lightSpacing * (CGFloat) i;
        [button setFrameOrigin: NSMakePoint (std::round (centreX - size.width * 0.5),
                                             std::round ((NSHeight (titlebar.bounds) - size.height) * 0.5))];
    }
}
} // namespace

@implementation GCWindowChromeKeeper
- (void) dealloc
{
    [[NSNotificationCenter defaultCenter] removeObserver: self];
    [super dealloc];
}

- (void) relayout
{
    if (NSWindow* window = self.window)
        layoutLights (window, self.bandHeight);
}
@end

namespace gc::gui::platform
{
bool supportsUnifiedTitleBar() { return true; }

bool applyUnifiedTitleBar (juce::Component& window, int toolbarHeight)
{
    NSWindow* ns = nativeWindow (window);
    if (ns == nil)
        return false;
    ns.styleMask |= NSWindowStyleMaskFullSizeContentView;
    ns.titlebarAppearsTransparent = YES;
    ns.titleVisibility = NSWindowTitleHidden;

    GCWindowChromeKeeper* keeper = objc_getAssociatedObject (ns, keeperKey);
    if (keeper == nil)
    {
        keeper = [GCWindowChromeKeeper new];
        keeper.window = ns;
        objc_setAssociatedObject (ns, keeperKey, keeper, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [keeper release]; // the window holds it now
        auto* centre = [NSNotificationCenter defaultCenter];
        for (NSNotificationName name : { NSWindowDidResizeNotification, NSWindowDidEndLiveResizeNotification,
                                         NSWindowDidExitFullScreenNotification, NSWindowDidBecomeKeyNotification,
                                         NSWindowDidResignKeyNotification, NSWindowDidChangeBackingPropertiesNotification })
            [centre addObserver: keeper selector: @selector (relayout) name: name object: ns];
    }
    keeper.bandHeight = (CGFloat) toolbarHeight;
    [keeper relayout];
    // The content now covers the title bar: let JUCE re-read its bounds.
    if (auto* peer = window.getTopLevelComponent()->getPeer())
        peer->handleMovedOrResized();
    return true;
}

bool hasUnifiedTitleBar (juce::Component& window)
{
    NSWindow* ns = nativeWindow (window);
    return ns != nil && (ns.styleMask & NSWindowStyleMaskFullSizeContentView) != 0 && ns.titlebarAppearsTransparent;
}

std::vector<juce::Rectangle<float>> trafficLightFrames (juce::Component& window)
{
    std::vector<juce::Rectangle<float>> frames;
    NSWindow* ns = nativeWindow (window);
    if (ns == nil)
        return frames;
    const auto height = NSHeight (ns.frame);
    for (NSButton* button in lights (ns))
    {
        const auto r = [button convertRect: button.bounds toView: nil]; // window coordinates, bottom-left origin
        frames.push_back ({ (float) r.origin.x, (float) (height - NSMaxY (r)), (float) r.size.width, (float) r.size.height });
    }
    return frames;
}

int trafficLightsTrailingEdge (juce::Component& window)
{
    NSWindow* ns = nativeWindow (window);
    if (ns == nil || ! hasUnifiedTitleBar (window) || isFullScreen (ns))
        return 0;
    const auto frames = trafficLightFrames (window);
    return frames.empty() ? 0 : (int) std::ceil (frames.back().getRight());
}

bool juceViewReceivesClickAt (juce::Component& window, juce::Point<int> point)
{
    NSWindow* ns = nativeWindow (window);
    NSView* view = juceView (window);
    if (ns == nil || view == nil)
        return false;
    NSView* frameView = ns.contentView.superview;
    const auto p = NSMakePoint (point.x, NSHeight (ns.frame) - point.y);
    NSView* hit = [frameView hitTest: p];
    return hit != nil && (hit == view || [hit isDescendantOf: view]);
}

bool beginWindowDrag (juce::Component& component)
{
    NSWindow* ns = nativeWindow (component);
    NSEvent* event = [NSApp currentEvent];
    if (ns == nil || event == nil || event.type != NSEventTypeLeftMouseDown)
        return false;
    [ns performWindowDragWithEvent: event];
    return true;
}

void titleBarDoubleClicked (juce::Component& component)
{
    NSWindow* ns = nativeWindow (component);
    if (ns == nil)
        return;
    NSString* action = [[NSUserDefaults standardUserDefaults] stringForKey: @"AppleActionOnDoubleClick"];
    if ([action isEqualToString: @"Minimize"])
        [ns performMiniaturize: nil];
    else if (! [action isEqualToString: @"None"])
        [ns performZoom: nil];
}
} // namespace gc::gui::platform
