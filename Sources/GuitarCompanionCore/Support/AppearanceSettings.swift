import Foundation
import Observation

/// An app-wide preference. System leaves the appearance under macOS control.
@MainActor @Observable
public final class AppearanceSettings {
    public enum Mode: String, Sendable {
        case system, light, dark
    }

    private static let key = "appAppearance"
    private let defaults: UserDefaults
    private let apply: (Mode) -> Void

    public var selection: Mode {
        didSet {
            if selection == .system {
                defaults.removeObject(forKey: Self.key)
            } else {
                defaults.set(selection.rawValue, forKey: Self.key)
            }
            apply(selection)
        }
    }

    public init(defaults: UserDefaults = .standard, apply: @escaping (Mode) -> Void) {
        self.defaults = defaults
        self.apply = apply
        selection = defaults.string(forKey: Self.key).flatMap(Mode.init(rawValue:)) ?? .system
        apply(selection)
    }
}
