import GuitarCompanionCore
import SwiftUI

struct SongDetailView: View {
    @Environment(AppModel.self) private var model
    let song: Song
    private let reseparateState = State<Bool>(initialValue: false)

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 22) {
                header
                if model.job?.songID == song.id {
                    SeparationProgressView()
                } else if song.hasStems && model.loadedSongID == song.id {
                    if reseparateState.wrappedValue {
                        SeparationSetupView(song: song, onCancel: { reseparateState.wrappedValue = false })
                    }
                    PracticeView(song: song)
                    MixerView(song: song)
                } else if !song.hasStems {
                    SeparationSetupView(song: song)
                }
            }
            .padding(24)
            .frame(maxWidth: 860, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
        .navigationTitle(song.title)
        .navigationSubtitle(song.artist)
    }

    private var header: some View {
        HStack(alignment: .bottom, spacing: 18) {
            ArtworkView(url: model.artworkURL(for: song), size: 120)
            VStack(alignment: .leading, spacing: 6) {
                Text(song.title).font(.largeTitle.weight(.semibold)).foregroundStyle(.primary)
                    .lineLimit(2).minimumScaleFactor(0.7)
                Text(song.artist.isEmpty ? String(localized: "Unknown Artist", bundle: .module) : song.artist)
                    .font(.title3).foregroundStyle(.secondary).lineLimit(1)
                HStack(spacing: 14) {
                    if !song.album.isEmpty { Label(song.album, systemImage: "opticaldisc").lineLimit(1) }
                    Label(TimeFormatting.clock(song.durationSeconds), systemImage: "clock").fixedSize()
                    Label(String(format: "%.1f kHz", song.sampleRate / 1000), systemImage: "waveform").fixedSize()
                }
                if let separation = song.separation {
                    Label(separation.modelName, systemImage: "cpu")
                        .lineLimit(1).truncationMode(.middle)
                        .help(String(localized: "Model used for separation", bundle: .module))
                }
            }
            .font(.callout).foregroundStyle(.secondary).labelStyle(.titleAndIcon)
            .layoutPriority(1)
            Spacer()
            VStack(alignment: .trailing, spacing: 8) {
                Button {
                    model.toggleFavorite(song)
                } label: {
                    Image(systemName: song.isFavorite ? "star.fill" : "star")
                }
                .buttonStyle(.borderless).font(.title2)
                .foregroundStyle(song.isFavorite ? .yellow : .secondary)
                .accessibilityLabel(Text(song.isFavorite ? "Remove from Favorites" : "Add to Favorites", bundle: .module))
                if song.hasStems && model.job == nil {
                    ExportMenu(song: song)
                    Button(String(localized: "Separate Again…", bundle: .module)) { reseparateState.wrappedValue.toggle() }
                        .buttonStyle(.link)
                        .help(String(localized: "Process this song again, for example with 6 stems. The current stems are kept until the new ones are ready.", bundle: .module))
                }
            }
        }
    }
}

struct ExportMenu: View {
    @Environment(AppModel.self) private var model
    let song: Song

    var body: some View {
        Menu {
            ForEach(ExportFormat.allCases, id: \.self) { format in
                Section(format.rawValue.uppercased()) {
                    Button(String(localized: "Vocals Only", bundle: .module)) { model.export(song, preset: .vocalsOnly, format: format) }
                        .disabled(song.stems[.vocals] == nil)
                    Button(String(localized: "Backing Track (No Vocals)", bundle: .module)) { model.export(song, preset: .withoutVocals, format: format) }
                    Button(String(localized: "Current Mix", bundle: .module)) { model.export(song, preset: .currentMix, format: format) }
                }
            }
        } label: {
            if model.exportInProgress {
                ProgressView().controlSize(.small)
            } else {
                Label(String(localized: "Export", bundle: .module), systemImage: "square.and.arrow.up")
            }
        }
        .fixedSize()
        .disabled(model.exportInProgress)
    }
}

/// Model and quality choice before separating. Only offers what the catalog supports.
struct SeparationSetupView: View {
    @Environment(AppModel.self) private var model
    let song: Song
    var onCancel: (() -> Void)?

    var body: some View {
        @Bindable var model = model
        let selection = model.selection
        let chosen = selection.model(for: model.mode, tier: model.quality)
        VStack(alignment: .leading, spacing: 16) {
            Label(String(localized: "Separate Stems", bundle: .module), systemImage: "wand.and.rays")
                .font(.title2.weight(.semibold))
            Text("Extract the original recorded parts locally on your Mac. Nothing is uploaded.", bundle: .module)
                .foregroundStyle(.secondary)

            if case .ready = model.workerStatus, !selection.availableModes.isEmpty {
                Grid(alignment: .leading, horizontalSpacing: 16, verticalSpacing: 12) {
                    GridRow {
                        Text("Stems", bundle: .module).foregroundStyle(.secondary)
                        Picker(selection: $model.mode) {
                            ForEach(selection.availableModes, id: \.self) { Text($0.localizedName).tag($0) }
                        } label: { EmptyView() }
                        .labelsHidden().fixedSize()
                    }
                    GridRow {
                        Text("Quality", bundle: .module).foregroundStyle(.secondary)
                        Picker(selection: $model.quality) {
                            ForEach(selection.availableTiers(for: model.mode), id: \.self) { Text($0.localizedName).tag($0) }
                        } label: { EmptyView() }
                        .pickerStyle(.segmented).labelsHidden().fixedSize()
                    }
                    if let chosen {
                        GridRow {
                            Text("Model", bundle: .module).foregroundStyle(.secondary)
                            VStack(alignment: .leading, spacing: 2) {
                                Text(chosen.displayName)
                                Text(modelNote(chosen))
                                    .font(.caption).foregroundStyle(.secondary)
                                Text(chosen.stems.map(\.localizedName).joined(separator: " · "))
                                    .font(.caption).foregroundStyle(.tertiary)
                            }
                        }
                    }
                }
                ForEach(selection.unavailableModels) { unavailable in
                    Label(String(format: String(localized: "%@ needs the model converter. Run scripts/setup-worker.sh to install it.", bundle: .module), unavailable.displayName),
                          systemImage: "info.circle")
                        .font(.caption).foregroundStyle(.secondary)
                }
                Button {
                    model.startSeparation(for: song)
                } label: {
                    Label(String(localized: "Separate", bundle: .module), systemImage: "play.circle.fill")
                        .padding(.horizontal, 8)
                }
                .buttonStyle(.borderedProminent).controlSize(.large)
                .disabled(chosen == nil || model.job != nil)
                if let onCancel {
                    Button(String(localized: "Cancel", bundle: .module), action: onCancel)
                }
                if model.job != nil {
                    Text("Another song is being separated.", bundle: .module).font(.caption).foregroundStyle(.secondary)
                }
            } else {
                WorkerStatusView()
            }
        }
        .padding(20)
        .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
    }
}

private func modelNote(_ model: SeparationModel) -> String {
    if model.isInstalled { return String(localized: "Installed", bundle: .module) }
    if model.requiresConversion {
        return String(format: String(localized: "First use downloads about %d MB and converts it for the GPU once, then works offline", bundle: .module), model.approxDownloadMB)
    }
    return String(format: String(localized: "Downloads about %d MB on first use, then works offline", bundle: .module), model.approxDownloadMB)
}

/// Dedicated processing view: stage, measurable progress, elapsed, ETA when reliable.
struct SeparationProgressView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        if let job = model.job {
            VStack(alignment: .leading, spacing: 14) {
                Label(String(localized: "Separating", bundle: .module), systemImage: "cpu")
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
                            Text(fraction >= 0.999 ? String(localized: "· preparing for the GPU (first use only)…", bundle: .module)
                                                   : String(format: "%d%%", Int(fraction * 100)))
                                .monospacedDigit()
                        }
                        Spacer()
                        Text("Elapsed \(TimeFormatting.clock(elapsed))", bundle: .module).monospacedDigit()
                        if let fraction = job.fraction, fraction >= 0.15, fraction < 1, job.stage == .separating {
                            let remaining = elapsed * (1 - fraction) / fraction
                            Text("· about \(TimeFormatting.clock(remaining)) left", bundle: .module).monospacedDigit()
                        }
                    }
                    .font(.callout).foregroundStyle(.secondary)
                }
                Button(role: .cancel) {
                    model.cancelSeparation()
                } label: {
                    Text("Cancel", bundle: .module)
                }
            }
            .padding(20)
            .background(Theme.panel, in: RoundedRectangle(cornerRadius: Theme.corner))
        }
    }
}
