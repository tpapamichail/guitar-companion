import AppKit
import GuitarCompanionCore
import SwiftUI
import UniformTypeIdentifiers

struct LyricsEditor: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    let song: Song
    private let draftState: State<String>
    private let titleState: State<String>
    private let artistState: State<String>
    private let languageState = State(initialValue: "auto")
    private let transcribingState = State(initialValue: false)
    private var transcribing: Bool { transcribingState.wrappedValue }
    private let searchingState = State(initialValue: false)
    private let resultsState = State<[LyricsSearch.Match]>(initialValue: [])
    private let messageState = State<String?>(initialValue: nil)

    init(song: Song) {
        self.song = song
        draftState = State(initialValue: song.lyrics ?? "")
        titleState = State(initialValue: song.title)
        artistState = State(initialValue: song.artist)
    }

    private var canTranscribe: Bool { draft.isEmpty && song.stems[.vocals] != nil }
    private var title: String { titleState.wrappedValue.trimmingCharacters(in: .whitespacesAndNewlines) }
    private var draft: String { draftState.wrappedValue.trimmingCharacters(in: .whitespacesAndNewlines) }

    var body: some View {
        let parsed = Lyrics(draft)
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Text("Lyrics", bundle: .appStrings).font(.title2.bold())
                Spacer()
                Text(TimeFormatting.clock(song.durationSeconds)).monospacedDigit().foregroundStyle(.secondary)
            }
            HStack {
                TextField(String(localized: "Title", bundle: .appStrings), text: titleState.projectedValue)
                TextField(String(localized: "Artist", bundle: .appStrings), text: artistState.projectedValue)
                if searchingState.wrappedValue { ProgressView().controlSize(.small) }
                Button(String(localized: "Search LRCLIB", bundle: .appStrings)) {
                    searchingState.wrappedValue = true
                }
                .disabled(title.isEmpty)
            }
            .disabled(searchingState.wrappedValue || transcribing)
            Text("Search sends the title and artist to LRCLIB. Audio stays on this Mac.", bundle: .appStrings)
                .font(.callout).foregroundStyle(.secondary)
            if let message = messageState.wrappedValue { Text(message).foregroundStyle(.secondary) }
            if !resultsState.wrappedValue.isEmpty {
                ScrollView {
                    VStack(spacing: 3) {
                        ForEach(resultsState.wrappedValue) { match in
                            Button {
                                draftState.wrappedValue = match.text
                                messageState.wrappedValue = nil
                            } label: {
                                HStack {
                                    Text(match.title).bold().lineLimit(1)
                                    Text(match.artist).foregroundStyle(.secondary).lineLimit(1)
                                    Spacer()
                                    if match.isSynced { Text("Synced", bundle: .appStrings).foregroundStyle(Theme.ink) }
                                    Text(TimeFormatting.clock(match.duration)).monospacedDigit()
                                }
                                .padding(6)
                                .background(match.text == draftState.wrappedValue ? Theme.accent.opacity(0.15) : Color.secondary.opacity(0.06),
                                            in: RoundedRectangle(cornerRadius: 6))
                                .contentShape(Rectangle())
                            }
                            .buttonStyle(.plain)
                        }
                    }
                }
                .frame(maxHeight: 96)
                .disabled(transcribing)
            }
            if canTranscribe {
                transcriptionControls
            }
            Divider()
            HStack {
                Text("Paste plain text or start each line with a time like [01:23.45].", bundle: .appStrings)
                    .foregroundStyle(.secondary)
                Spacer()
                Button(String(localized: "Import LRC or TXT…", bundle: .appStrings), action: importText)
            }
            .disabled(transcribing)
            TextEditor(text: draftState.projectedValue)
                .disabled(transcribing)
                .font(.body.monospaced()).padding(6)
                .background(Color(nsColor: .textBackgroundColor), in: RoundedRectangle(cornerRadius: 6))
                .accessibilityLabel(Text("Lyrics", bundle: .appStrings))
            HStack {
                if !draft.isEmpty {
                    if parsed.isSynced { Text("Synced", bundle: .appStrings).foregroundStyle(Theme.ink) }
                    else { Text("Plain text", bundle: .appStrings).foregroundStyle(.secondary) }
                }
                Spacer()
                Button(String(localized: "Cancel", bundle: .appStrings), role: .cancel) { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button(draft.isEmpty && song.lyrics != nil ? String(localized: "Remove Lyrics", bundle: .appStrings)
                                     : String(localized: "Save", bundle: .appStrings)) {
                    guard var current = model.songs.first(where: { $0.id == song.id }) else { return }
                    current.lyrics = draft.isEmpty ? nil : draft
                    model.save(current)
                    dismiss()
                }
                .disabled(transcribing || (draft.isEmpty ? song.lyrics == nil : parsed.lines.isEmpty))
            }
        }
        .padding(22)
        .frame(width: 660, height: 590)
        .task(id: transcribing) {
            guard transcribing else { return }
            await transcribe()
        }
        .task(id: searchingState.wrappedValue) {
            guard searchingState.wrappedValue else { return }
            defer { searchingState.wrappedValue = false }
            messageState.wrappedValue = nil
            resultsState.wrappedValue = []
            do {
                let matches = try await LyricsSearch.shared.search(title: title, artist: artistState.wrappedValue,
                                                                   duration: song.durationSeconds)
                guard !Task.isCancelled else { return }
                resultsState.wrappedValue = matches
                if matches.isEmpty {
                    messageState.wrappedValue = canTranscribe
                        ? String(localized: "No lyrics found. Try transcribing the vocals below.", bundle: .appStrings)
                        : String(localized: "No lyrics found. Try a different title or artist.", bundle: .appStrings)
                }
            } catch LyricsSearch.Failure.throttled {
                messageState.wrappedValue = String(localized: "Please wait before searching again.", bundle: .appStrings)
            } catch {
                messageState.wrappedValue = String(localized: "Could not reach LRCLIB. Try again later.", bundle: .appStrings)
            }
        }
    }

    private var transcriptionControls: some View {
        VStack(alignment: .leading, spacing: 5) {
            HStack {
                Label("Cohere Transcribe 2 Nano", systemImage: "waveform").font(.headline)
                Spacer()
                if transcribing {
                    ProgressView().controlSize(.small)
                    Text("Preparing model and transcribing…", bundle: .appStrings)
                    Button(String(localized: "Stop", bundle: .appStrings)) { transcribingState.wrappedValue = false }
                } else {
                    Picker(String(localized: "Language", bundle: .appStrings), selection: languageState.projectedValue) {
                        ForEach(Lyrics.transcriptionLanguages, id: \.self) { code in
                            Text(code == "auto" ? String(localized: "Detect language", bundle: .appStrings)
                                 : Locale.current.localizedString(forLanguageCode: code) ?? code).tag(code)
                        }
                    }
                    .labelsHidden().frame(width: 148)
                    Button(String(localized: "Transcribe Vocals", bundle: .appStrings)) {
                        transcribingState.wrappedValue = true
                    }
                    .disabled(searchingState.wrappedValue || model.job != nil)
                }
            }
            Text("Runs on this Mac. First use downloads about 570 MB. Check the lyrics before saving.", bundle: .appStrings)
                .font(.callout).foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(10)
        .background(Theme.accent.opacity(0.09), in: RoundedRectangle(cornerRadius: 8))
    }

    private func transcribe() async {
        messageState.wrappedValue = nil
        defer { if !Task.isCancelled { transcribingState.wrappedValue = false } }
        do {
            let text = try await model.transcribeVocals(for: song, language: languageState.wrappedValue)
            guard !Task.isCancelled, draft.isEmpty else { return }
            draftState.wrappedValue = text
            resultsState.wrappedValue = []
            messageState.wrappedValue = String(localized: "Draft from vocals. Check the words and timing before saving.", bundle: .appStrings)
        } catch {
            guard !Task.isCancelled else { return }
            switch error {
            case TranscriptionError.noWords:
                messageState.wrappedValue = String(localized: "No timed words detected. Choose the song language and try again.", bundle: .appStrings)
            case TranscriptionError.unavailable:
                messageState.wrappedValue = String(localized: "Transcription is unavailable. Update the worker and try again.", bundle: .appStrings)
            case WorkerClientError.worker(code: "busy", message: _):
                messageState.wrappedValue = String(localized: "The worker is busy. Try again shortly.", bundle: .appStrings)
            default:
                messageState.wrappedValue = String(localized: "Transcription failed. Check the vocals and the model download.", bundle: .appStrings)
            }
        }
    }

    private func importText() {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.plainText, UTType(filenameExtension: "lrc") ?? .text]
        guard panel.runModal() == .OK, let url = panel.url else { return }
        do {
            draftState.wrappedValue = try Lyrics.read(url)
            messageState.wrappedValue = nil
        } catch {
            messageState.wrappedValue = String(localized: "Choose a nonempty UTF-8 lyrics file up to 1 MB.", bundle: .appStrings)
        }
    }
}
