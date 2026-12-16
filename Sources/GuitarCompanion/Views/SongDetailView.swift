import GuitarCompanionCore
import SwiftUI

struct SongDetailView: View {
    @Environment(AppModel.self) private var model
    let song: Song
    private let reseparateState = State<Bool>(initialValue: false)

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                header
                if model.job?.songID == song.id {
                    SeparationProgressView()
                } else if song.hasStems && model.loadedSongID == song.id {
                    if reseparateState.wrappedValue {
                        SeparationSetupView(song: song, onCancel: { reseparateState.wrappedValue = false })
                    }
                    PracticeView(song: song)
                    MixerView(song: song)
                    TakesView(song: song)
                } else if !song.hasStems {
                    SeparationSetupView(song: song)
                }
            }
            .padding(18)
            .frame(maxWidth: model.focusMode ? 1250 : 930, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
        .onChange(of: model.job?.songID) { _, id in
            if id == song.id { reseparateState.wrappedValue = false; model.focusMode = false }
        }
        .navigationTitle(song.title)
        .navigationSubtitle(song.artist)
    }

    private var header: some View {
        HStack(spacing: 12) {
            ArtworkView(url: model.artworkURL(for: song), size: song.hasStems ? 54 : 76)
            VStack(alignment: .leading, spacing: 3) {
                Text(song.title).font(.title2.weight(.semibold)).lineLimit(1).help(song.title)
                let artist = song.artist.isEmpty ? String(localized: "Unknown Artist", bundle: .appStrings) : song.artist
                Text([artist, song.album, TimeFormatting.clock(song.durationSeconds)].filter { !$0.isEmpty }.joined(separator: " · "))
                    .foregroundStyle(.secondary).lineLimit(1)
            }
            Spacer(minLength: 0)
            Button { model.toggleFavorite(song) } label: {
                Image(systemName: song.isFavorite ? "star.fill" : "star")
                    .foregroundStyle(song.isFavorite ? .yellow : .secondary)
            }
            .buttonStyle(.borderless)
            .accessibilityLabel(Text(song.isFavorite ? "Remove from Favorites" : "Add to Favorites", bundle: .appStrings))
            if song.hasStems && model.job == nil { ExportMenu(song: song) }
            Menu {
                Button(String(localized: "Edit Info…", bundle: .appStrings)) { model.editingInfo = song }
                if song.hasStems && model.job == nil {
                    Button(String(localized: "Separate Again…", bundle: .appStrings)) { reseparateState.wrappedValue.toggle() }
                }
                Divider()
                Text(String(format: "%.1f kHz", song.sampleRate / 1000))
                if let record = song.separation { Text(record.modelName) }
            } label: { Image(systemName: "ellipsis.circle") }
            .menuStyle(.borderlessButton).fixedSize()
            .accessibilityLabel(Text("Song options", bundle: .appStrings))
            if model.loadedSongID == song.id || model.focusMode {
                Button { model.focusMode.toggle() } label: {
                    Label(model.focusMode ? String(localized: "Show Library", bundle: .appStrings)
                                          : String(localized: "Focus Mode", bundle: .appStrings),
                          systemImage: model.focusMode ? "sidebar.left" : "arrow.up.left.and.arrow.down.right")
                }
                .fixedSize()
                .help(String(localized: "Toggle focus (⇧⌘F)", bundle: .appStrings))
            }
        }
    }
}

struct ExportMenu: View {
    @Environment(AppModel.self) private var model
    let song: Song

    var body: some View {
        @Bindable var model = model
        Menu {
            Toggle(String(format: String(localized: "At Practice Speed and Pitch (%d%%, %+d)", bundle: .appStrings),
                          Int((model.practice.rate * 100).rounded()), Int(model.practice.pitchSemitones)),
                   isOn: $model.exportWithPracticeSettings)
                .disabled(model.loadedSongID != song.id || (model.practice.rate == 1 && model.practice.pitchSemitones == 0))
            Divider()
            ForEach(ExportFormat.allCases, id: \.self) { format in
                Menu(format.rawValue.uppercased()) {
                    Button(String(localized: "Vocals Only", bundle: .appStrings)) { model.export(song, selection: .vocalsOnly, format: format) }
                        .disabled(song.stems[.vocals] == nil)
                    Button(String(localized: "Backing Track (No Vocals)", bundle: .appStrings)) { model.export(song, selection: .withoutVocals, format: format) }
                    Button(String(localized: "Current Mix", bundle: .appStrings)) { model.export(song, selection: .currentMix, format: format) }
                    Divider()
                    Menu(String(localized: "Single Stem", bundle: .appStrings)) {
                        ForEach(song.stems.keys.sorted(), id: \.self) { kind in
                            Button(kind.localizedName) { model.export(song, selection: .stem(kind), format: format) }
                        }
                    }
                    Button(String(localized: "All Stems to a Folder…", bundle: .appStrings)) { model.exportAllStems(song, format: format) }
                }
                .disabled(format.needsExternalEncoder && model.mp3Encoder == nil)
            }
            if model.mp3Encoder == nil {
                Text("MP3 export needs FFmpeg (brew install ffmpeg)", bundle: .appStrings)
            }
        } label: {
            if model.exportInProgress {
                ProgressView().controlSize(.small)
            } else {
                Label(String(localized: "Export", bundle: .appStrings), systemImage: "square.and.arrow.up")
            }
        }
        .fixedSize()
        .disabled(model.exportInProgress)
    }
}

private extension PracticeGoal {
    @MainActor var title: String {
        switch self {
        case .playAlong: String(localized: "Play along with the band", bundle: .appStrings)
        case .studyGuitar: String(localized: "Study the guitar part", bundle: .appStrings)
        case .backing: String(localized: "Remove vocals", bundle: .appStrings)
        case .rhythm: String(localized: "Play with drums and bass", bundle: .appStrings)
        }
    }

    var symbol: String {
        switch self {
        case .playAlong: "guitars"
        case .studyGuitar: "headphones"
        case .backing: "mic.slash"
        case .rhythm: "music.note.list"
        }
    }
}

struct SeparationSetupView: View {
    @Environment(AppModel.self) private var model
    let song: Song
    var onCancel: (() -> Void)?

    var body: some View {
        let selection = model.selection
        let chosen = selection.model(for: model.mode, tier: model.quality)
        VStack(alignment: .leading, spacing: 14) {
            Text("What do you want to do?", bundle: .appStrings).font(.title2.weight(.semibold))
            if case .ready = model.workerStatus, !selection.availableModes.isEmpty {
                LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 8) {
                    ForEach(PracticeGoal.allCases, id: \.self) { goal in
                        goalButton(goal, available: selection.availableGoals.contains(goal))
                    }
                }
                DisclosureGroup(String(localized: "Advanced settings", bundle: .appStrings)) {
                    advanced(selection, chosen: chosen)
                }
                if let chosen {
                    if model.quality == .studio {
                        Label(String(localized: "Studio Quality combines several models and takes longer.", bundle: .appStrings),
                              systemImage: "waveform").font(.callout)
                    }
                    Text(modelNote(chosen)).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                }
                HStack {
                    Button { model.startSeparation(for: song) } label: {
                        Label(String(localized: "Separate", bundle: .appStrings), systemImage: "wand.and.stars")
                            .padding(.horizontal, 8)
                    }
                    .buttonStyle(.borderedProminent).controlSize(.large)
                    .disabled(chosen == nil || model.job != nil || !model.canChangeSongFiles(song))
                    if let onCancel { Button(String(localized: "Cancel", bundle: .appStrings), action: onCancel) }
                    Spacer()
                    Text((model.practiceGoal?.preset ?? .originalMix).localizedName)
                        .font(.callout.weight(.medium)).foregroundStyle(Theme.ink)
                }
                if model.job != nil {
                    Text("Another song is being separated.", bundle: .appStrings).font(.callout)
                } else if !model.canChangeSongFiles(song) {
                    Text("Finish recording or saving before separating.", bundle: .appStrings).font(.callout)
                }
            } else {
                WorkerStatusView()
            }
            Text("Extract the original recorded parts locally on your Mac. Nothing is uploaded.", bundle: .appStrings)
                .font(.callout).foregroundStyle(.secondary)
        }
        .padding(20)
        .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
    }

    private func goalButton(_ goal: PracticeGoal, available: Bool) -> some View {
        let selected = model.practiceGoal == goal
        return Button { model.chooseGoal(goal) } label: {
            HStack(spacing: 10) {
                Image(systemName: goal.symbol).font(.title2).frame(width: 26).foregroundStyle(Theme.ink)
                VStack(alignment: .leading, spacing: 3) {
                    Text(goal.title).font(.body.weight(.semibold))
                    Text(available ? goal.mode.localizedName : String(localized: "Model unavailable", bundle: .appStrings))
                        .font(.caption).foregroundStyle(.secondary)
                }
                Spacer(minLength: 0)
                Image(systemName: selected ? "checkmark.circle.fill" : "circle")
                    .foregroundStyle(selected ? Theme.ink : Color.secondary)
            }
            .padding(12)
            .frame(maxWidth: .infinity, minHeight: 68, alignment: .leading)
            .background(selected ? Theme.accent.opacity(0.13) : Color.secondary.opacity(0.07),
                        in: RoundedRectangle(cornerRadius: 9))
            .overlay(RoundedRectangle(cornerRadius: 9).stroke(selected ? Theme.ink : Color.clear))
        }
        .buttonStyle(.plain)
        .disabled(!available)
        .accessibilityAddTraits(selected ? .isSelected : [])
    }

    private func advanced(_ selection: ModelSelection, chosen: SeparationModel?) -> some View {
        @Bindable var model = model
        return VStack(alignment: .leading, spacing: 10) {
            Picker(String(localized: "Stems", bundle: .appStrings), selection: $model.mode) {
                ForEach(selection.availableModes, id: \.self) { Text($0.localizedName).tag($0) }
            }.fixedSize()
            let tiers = selection.availableTiers(for: model.mode)
            if tiers.count > 1 {
                Picker(String(localized: "Quality", bundle: .appStrings), selection: $model.quality) {
                    ForEach(tiers, id: \.self) { Text($0.localizedName).tag($0) }
                }.pickerStyle(.segmented).fixedSize()
            }
            if let chosen {
                Text(chosen.displayName).fontWeight(.medium)
                Text(chosen.stems.map(\.localizedName).joined(separator: " · ")).foregroundStyle(.secondary)
            }
            ForEach(selection.unavailableModels(for: model.mode)) { unavailable in
                Label(String(format: String(localized: "%@ needs the model converter. Run scripts/setup-worker.sh to install it.", bundle: .appStrings), unavailable.displayName),
                      systemImage: "info.circle").font(.caption)
            }
        }.frame(maxWidth: .infinity, alignment: .leading).padding(.vertical, 8)
    }
}

@MainActor private func modelNote(_ model: SeparationModel) -> String {
    if model.isInstalled { return String(localized: "Installed", bundle: .appStrings) }
    if model.requiresConversion {
        return String(format: String(localized: "First use downloads about %d MB and converts it for the GPU once, then works offline", bundle: .appStrings), model.approxDownloadMB)
    }
    return String(format: String(localized: "Downloads about %d MB on first use, then works offline", bundle: .appStrings), model.approxDownloadMB)
}

/// Dedicated processing view: stage, measurable progress, elapsed, ETA when reliable.
struct SeparationProgressView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        if let job = model.job {
            VStack(alignment: .leading, spacing: 14) {
                Label(String(localized: "Separating", bundle: .appStrings), systemImage: "cpu")
                    .font(.title2.weight(.semibold))
                Text(job.modelName).foregroundStyle(.secondary)
                if let fraction = job.fraction {
                    ProgressView(value: fraction)
                } else {
                    ProgressView().progressViewStyle(.linear)
                }
                TimelineView(.periodic(from: .now, by: 0.5)) { context in
                    let elapsed = context.date.timeIntervalSince(job.started)
                    HStack {
                        Text((job.stage ?? .loadingModel).localizedName)
                        if let fraction = job.fraction, job.stage == .downloadingModel {
                            Text(fraction >= 0.999 ? String(localized: "· preparing for the GPU (first use only)…", bundle: .appStrings)
                                                   : String(format: "%d%%", Int(fraction * 100)))
                                .monospacedDigit()
                        }
                        Spacer()
                        Text("Elapsed \(TimeFormatting.clock(elapsed))", bundle: .appStrings).monospacedDigit()
                        if let fraction = job.fraction, fraction >= 0.15, fraction < 1, job.stage == .separating {
                            let remaining = elapsed * (1 - fraction) / fraction
                            Text("· about \(TimeFormatting.clock(remaining)) left", bundle: .appStrings).monospacedDigit()
                        }
                    }
                    .font(.callout).foregroundStyle(.secondary)
                }
                Button(role: .cancel) {
                    model.cancelSeparation()
                } label: {
                    Text("Cancel", bundle: .appStrings)
                }
            }
            .padding(20)
            .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
        }
    }
}

/// Edits a song's title, artist and album.
struct SongInfoSheet: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    let song: Song
    private let titleState: State<String>
    private let artistState: State<String>
    private let albumState: State<String>

    init(song: Song) {
        self.song = song
        titleState = State(initialValue: song.title)
        artistState = State(initialValue: song.artist)
        albumState = State(initialValue: song.album)
    }

    var body: some View {
        let title = titleState.wrappedValue.trimmingCharacters(in: .whitespaces)
        VStack(alignment: .leading, spacing: 16) {
            Text("Song Info", bundle: .appStrings).font(.title2.weight(.semibold))
            Form {
                TextField(String(localized: "Title", bundle: .appStrings), text: titleState.projectedValue)
                TextField(String(localized: "Artist", bundle: .appStrings), text: artistState.projectedValue)
                TextField(String(localized: "Album", bundle: .appStrings), text: albumState.projectedValue)
            }
            if !song.originalPath.isEmpty {
                Text(song.originalPath).font(.caption).foregroundStyle(.secondary)
                    .lineLimit(1).truncationMode(.middle).textSelection(.enabled)
            }
            HStack {
                Spacer()
                Button(String(localized: "Cancel", bundle: .appStrings), role: .cancel) { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button(String(localized: "Save", bundle: .appStrings)) {
                    model.updateInfo(of: song, title: titleState.wrappedValue, artist: artistState.wrappedValue,
                                     album: albumState.wrappedValue)
                    dismiss()
                }
                .keyboardShortcut(.defaultAction)
                .disabled(title.isEmpty)
            }
        }
        .padding(22)
        .frame(width: 440)
    }
}
