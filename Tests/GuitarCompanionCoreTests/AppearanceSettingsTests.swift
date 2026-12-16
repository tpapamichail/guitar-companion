import Foundation
import Testing
@testable import GuitarCompanionCore

@MainActor
struct AppearanceSettingsTests {
    @Test func appliesAtLaunchAndOnChangeAndRemembersEachChoice() throws {
        let suite = "AppearanceSettingsTests-\(UUID().uuidString)"
        let defaults = try #require(UserDefaults(suiteName: suite))
        defer { defaults.removePersistentDomain(forName: suite) }

        var applied: [AppearanceSettings.Mode] = []
        let settings = AppearanceSettings(defaults: defaults) { applied.append($0) }
        #expect(applied == [.system])

        for mode in [AppearanceSettings.Mode.dark, .light, .system] {
            applied.removeAll()
            settings.selection = mode
            #expect(applied == [mode])

            applied.removeAll()
            let restored = AppearanceSettings(defaults: defaults) { applied.append($0) }
            #expect(restored.selection == mode)
            #expect(applied == [mode])
        }
        #expect(defaults.object(forKey: "appAppearance") == nil)
    }

    @Test func unknownValueFollowsSystemWithoutChangingLanguage() throws {
        let suite = "AppearanceSettingsTests-\(UUID().uuidString)"
        let defaults = try #require(UserDefaults(suiteName: suite))
        defer { defaults.removePersistentDomain(forName: suite) }
        defaults.set("unknown", forKey: "appAppearance")
        defaults.set("el", forKey: "appLanguage")

        let settings = AppearanceSettings(defaults: defaults) { _ in }
        #expect(settings.selection == .system)
        settings.selection = .light
        #expect(defaults.string(forKey: "appLanguage") == "el")
    }
}
