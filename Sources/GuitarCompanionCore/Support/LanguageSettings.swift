import Foundation
import Observation

/// An app-only override. Automatic respects the language macOS chose for
/// this app, including a per-app preference in System Settings.
@MainActor @Observable
public final class LanguageSettings {
    public enum Language: String, Sendable {
        case automatic, greek = "el", english = "en"
    }

    private static let key = "appLanguage"
    private let defaults: UserDefaults
    private let automatic: Language
    private let bundles: [Language: Bundle]

    public var selection: Language {
        didSet {
            if selection == .automatic {
                defaults.removeObject(forKey: Self.key)
            } else {
                defaults.set(selection.rawValue, forKey: Self.key)
            }
        }
    }

    public init(resources: Bundle, defaults: UserDefaults = .standard) {
        self.defaults = defaults
        selection = defaults.string(forKey: Self.key).flatMap(Language.init(rawValue:)) ?? .automatic
        automatic = resources.preferredLocalizations.first == "el" ? .greek : .english
        var translations: [Language: Bundle] = [.automatic: resources]
        for language in [Language.greek, .english] {
            if let url = resources.url(forResource: language.rawValue, withExtension: "lproj") {
                translations[language] = Bundle(url: url)
            }
        }
        bundles = translations
    }

    public var locale: Locale {
        Locale(identifier: (selection == .automatic ? automatic : selection).rawValue)
    }

    public var strings: Bundle { bundles[selection] ?? bundles[.automatic]! }
}
