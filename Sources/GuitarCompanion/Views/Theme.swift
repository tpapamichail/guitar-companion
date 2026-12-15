import GuitarCompanionCore
import SwiftUI

enum Theme {
    /// Refined teal accent, readable on graphite and on light surfaces.
    static let accent = Color(red: 0.10, green: 0.68, blue: 0.62)
    /// Higher contrast for text, including light-mode chord names.
    static let ink = Color(nsColor: NSColor(name: nil) { appearance in
        appearance.bestMatch(from: [.darkAqua, .aqua]) == .darkAqua
            ? NSColor(srgbRed: 0.35, green: 0.90, blue: 0.81, alpha: 1)
            : NSColor(srgbRed: 0.0, green: 0.39, blue: 0.35, alpha: 1)
    })
    static let panel = Color(nsColor: .controlBackgroundColor)
    static let corner: CGFloat = 10

    static func color(for stem: StemKind) -> Color {
        switch stem {
        case .vocals: Color(red: 0.95, green: 0.55, blue: 0.35)
        case .instrumental: Color(red: 0.35, green: 0.62, blue: 0.95)
        case .drums: Color(red: 0.85, green: 0.40, blue: 0.55)
        case .bass: Color(red: 0.55, green: 0.45, blue: 0.95)
        case .guitar: accent
        case .piano: Color(red: 0.85, green: 0.75, blue: 0.35)
        case .other: Color.gray
        }
    }

    static func symbol(for stem: StemKind) -> String {
        switch stem {
        case .vocals: "music.mic"
        case .instrumental: "music.note.list"
        case .drums: "circle.circle"
        case .bass: "waveform.path"
        case .guitar: "guitars"
        case .piano: "pianokeys"
        case .other: "ellipsis.circle"
        }
    }
}

extension StemKind {
    var localizedName: String {
        switch self {
        case .vocals: String(localized: "Vocals", bundle: .module)
        case .instrumental: String(localized: "Instrumental", bundle: .module)
        case .drums: String(localized: "Drums", bundle: .module)
        case .bass: String(localized: "Bass", bundle: .module)
        case .guitar: String(localized: "Guitar", bundle: .module)
        case .piano: String(localized: "Piano", bundle: .module)
        case .other: String(localized: "Other", bundle: .module)
        }
    }
}

extension SeparationMode {
    var localizedName: String {
        switch self {
        case .vocals: String(localized: "Vocals / Instrumental", bundle: .module)
        case .band4: String(localized: "Standard band (4 stems)", bundle: .module)
        case .band6: String(localized: "Extended band (6 stems)", bundle: .module)
        }
    }
}

extension QualityTier {
    var localizedName: String {
        switch self {
        case .fast: String(localized: "Fast", bundle: .module)
        case .balanced: String(localized: "Balanced", bundle: .module)
        case .max: String(localized: "Maximum quality", bundle: .module)
        case .studio: String(localized: "Studio Quality", bundle: .module)
        }
    }
}

extension SeparationStage {
    var localizedName: String {
        switch self {
        case .downloadingModel: String(localized: "Downloading model…", bundle: .module)
        case .loadingModel: String(localized: "Loading model…", bundle: .module)
        case .separating: String(localized: "Separating stems on the GPU…", bundle: .module)
        case .finalizing: String(localized: "Writing stems…", bundle: .module)
        }
    }
}

/// Album artwork or a neutral placeholder.
struct ArtworkView: View {
    let url: URL?
    var size: CGFloat = 44

    var body: some View {
        Group {
            if let url, let image = NSImage(contentsOf: url) {
                Image(nsImage: image).resizable().aspectRatio(contentMode: .fill)
            } else {
                ZStack {
                    LinearGradient(colors: [Theme.accent.opacity(0.55), Color.black.opacity(0.6)],
                                   startPoint: .topLeading, endPoint: .bottomTrailing)
                    Image(systemName: "guitars").font(.system(size: size * 0.4)).foregroundStyle(.white.opacity(0.85))
                }
            }
        }
        .frame(width: size, height: size)
        .clipShape(RoundedRectangle(cornerRadius: size * 0.14))
        .accessibilityHidden(true)
    }
}

extension PracticePreset {
    var localizedName: String {
        switch self {
        case .originalMix: String(localized: "Original Mix", bundle: .module)
        case .vocalsOnly: String(localized: "Vocals Only", bundle: .module)
        case .guitarPractice: String(localized: "Guitar Practice (No Guitar)", bundle: .module)
        case .rhythmSection: String(localized: "Rhythm Section", bundle: .module)
        case .withoutVocals: String(localized: "No vocals", bundle: .module)
        case .guitarSolo: String(localized: "Guitar Solo", bundle: .module)
        }
    }
}
