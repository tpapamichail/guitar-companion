import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct AppLanguageTests {
    @MainActor @Test func selectionChangesStringsImmediatelyAndSurvivesRelaunch() throws {
        let suite = "AppLanguageTests-\(UUID().uuidString)"
        let defaults = try #require(UserDefaults(suiteName: suite))
        defer { defaults.removePersistentDomain(forName: suite) }
        let resources = URL(fileURLWithPath: #filePath).deletingLastPathComponent()
            .deletingLastPathComponent().deletingLastPathComponent()
            .appendingPathComponent("Sources/GuitarCompanion/Resources")
        let bundle = try #require(Bundle(url: resources))
        let settings = LanguageSettings(resources: bundle, defaults: defaults)
        #expect(settings.selection == .automatic)
        let systemLocale = settings.locale
        settings.selection = .greek
        #expect(settings.locale.language.languageCode == "el")
        #expect(String(localized: "All Songs", bundle: settings.strings) == "Όλα τα τραγούδια")
        let restored = LanguageSettings(resources: bundle, defaults: defaults)
        #expect(restored.selection == .greek)
        restored.selection = .english
        #expect(restored.locale.language.languageCode == "en")
        #expect(String(localized: "All Songs", bundle: restored.strings) == "All Songs")
        restored.selection = .automatic
        #expect(restored.locale == systemLocale)
        #expect(LanguageSettings(resources: bundle, defaults: defaults).selection == .automatic)
    }

    @Test func onlyGreekAddsSolfegeAndKeepsTheOriginalSymbol() {
        let notes = ["ντο", "ντο♯", "ρε", "μι♭", "μι", "φα", "φα♯", "σολ", "λα♭", "λα", "σι♭", "σι"]
        for (root, note) in notes.enumerated() {
            let chord = Chord(root: root, quality: .major)
            #expect(chord.secondaryName(in: Locale(identifier: "el_GR")) == note)
            #expect(chord.secondaryName(in: Locale(identifier: "en_GR")) == nil)
            #expect(chord.secondaryName(in: Locale(identifier: "fr")) == nil)
            #expect(chord.name == PitchNames.names[root])
        }
    }

    @Test func greekNamesFollowQualityAndTransposedBass() {
        let greek = Locale(identifier: "el")
        let chord = Chord(root: 7, quality: .majorSeventh, bass: 11).transposed(by: 2)
        #expect(chord.name == "Amaj7/C#")
        #expect(chord.secondaryName(in: greek) == "λα maj7/ντο♯")
        #expect(Chord(root: 9, quality: .minor).secondaryName(in: greek) == "λα μινόρε")
        #expect(Chord(root: 2, quality: .minorSeventh).secondaryName(in: greek) == "ρε μινόρε 7")
        #expect(Chord(root: 7, quality: .dominantSeventh).secondaryName(in: greek) == "σολ 7")
        #expect(Chord(root: 2, quality: .sus2).secondaryName(in: greek) == "ρε sus2")
        #expect(Chord(root: 10, quality: .sus4).secondaryName(in: greek) == "σι♭ sus4")
    }
}
