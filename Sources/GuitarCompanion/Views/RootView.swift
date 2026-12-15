import GuitarCompanionCore
import SwiftUI
import UniformTypeIdentifiers

struct RootView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        @Bindable var model = model
        Group {
            if model.focusMode {
                detail
            } else {
                NavigationSplitView {
                    SidebarView()
                        .navigationSplitViewColumnWidth(min: 180, ideal: 200, max: 260)
                } content: {
                    SongListView()
                        .navigationSplitViewColumnWidth(min: 260, ideal: 300, max: 420)
                } detail: {
                    detail
                }
            }
        }
        .fileImporter(isPresented: $model.isImporting, allowedContentTypes: Self.importTypes,
                      allowsMultipleSelection: true) { result in
            if case .success(let urls) = result { Task { await model.importFiles(urls) } }
        }
        .dropDestination(for: URL.self) { urls, _ in
            let audio = urls.filter { AudioImporter.supportedExtensions.contains($0.pathExtension.lowercased()) }
            guard !audio.isEmpty else { return false }
            Task { await model.importFiles(audio) }
            return true
        }
        .sheet(isPresented: $model.isURLImportPresented) { WebImportSheet() }
        .sheet(item: $model.editingInfo) { song in SongInfoSheet(song: song) }
        .alert(item: $model.alert) { content in
            if content.offerLog {
                Alert(title: Text(content.title), message: Text(content.message),
                      primaryButton: .default(Text("Show Log", bundle: .module)) { model.revealWorkerLog() },
                      secondaryButton: .cancel(Text("OK", bundle: .module)))
            } else {
                Alert(title: Text(content.title), message: Text(content.message))
            }
        }
        .onChange(of: model.showGuitarPanel) { _, show in
            guard show else { return }
            openWindow(id: GuitarPanel.windowID)
            model.showGuitarPanel = false
        }
        .onChange(of: model.selectedSongID) { _, new in
            if new != nil { model.showStatistics = false }
            model.focusMode = false
            if let song = model.selectedSong, song.hasStems, model.job?.songID != song.id {
                model.loadPlayer(for: song)
            }
        }
    }

    private var detail: some View {
        Group {
            if model.showStatistics {
                StatisticsView()
            } else if let song = model.selectedSong {
                SongDetailView(song: song).id(song.id)
            } else {
                EmptyLibraryView()
            }
        }
        .safeAreaInset(edge: .bottom, spacing: 0) {
            if model.loadedSongID != nil { TransportBar() }
        }
        .toolbar {
            ToolbarItem(placement: .primaryAction) {
                Button { model.showGuitarPanel.toggle() } label: {
                    Label(String(localized: "Guitar", bundle: .module), systemImage: "guitars")
                }
                .help(String(localized: "Guitar input, tuner and effects", bundle: .module))
            }
        }
    }

    static let importTypes: [UTType] = AudioImporter.supportedExtensions.compactMap { UTType(filenameExtension: $0) }
}

struct SidebarView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        @Bindable var model = model
        List(selection: $model.sidebarSelection) {
            Section(String(localized: "Library", bundle: .module)) {
                Label(String(localized: "All Songs", bundle: .module), systemImage: "music.note.house")
                    .tag(SidebarItem.section(.all))
                Label(String(localized: "Favorites", bundle: .module), systemImage: "star")
                    .tag(SidebarItem.section(.favorites))
                Label(String(localized: "Recently Practiced", bundle: .module), systemImage: "clock")
                    .tag(SidebarItem.section(.recent))
            }
            Section(String(localized: "Studio", bundle: .module)) {
                Label(String(localized: "Practice Statistics", bundle: .module), systemImage: "chart.bar")
                    .tag(SidebarItem.statistics)
            }
            let artists = LibraryQuery.artists(in: model.songs)
            if !artists.isEmpty {
                Section(String(localized: "Artists", bundle: .module)) {
                    ForEach(artists, id: \.self) { name in
                        Label(name, systemImage: "person").lineLimit(1).tag(SidebarItem.artist(name))
                    }
                }
            }
        }
        .listStyle(.sidebar)
        .safeAreaInset(edge: .bottom) {
            VStack(alignment: .leading, spacing: 10) {
                Button {
                    model.isImporting = true
                } label: {
                    Label(String(localized: "Import Audio…", bundle: .module), systemImage: "square.and.arrow.down")
                        .frame(maxWidth: .infinity)
                }
                .controlSize(.large)
                .buttonStyle(.borderedProminent)
                Button {
                    model.isURLImportPresented = true
                } label: {
                    Label(String(localized: "From the Web…", bundle: .module), systemImage: "link")
                        .frame(maxWidth: .infinity)
                }
                .controlSize(.large)
                .help(String(localized: "Download media you may use (needs yt-dlp and FFmpeg)", bundle: .module))
                WorkerStatusView()
            }
            .padding(12)
        }
    }
}

struct WorkerStatusView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        HStack(spacing: 6) {
            switch model.workerStatus {
            case .connecting:
                ProgressView().controlSize(.mini)
                Text("AI engine starting…", bundle: .module)
            case .ready(let info):
                Circle().fill(Theme.accent).frame(width: 7, height: 7)
                Text("AI engine ready · \(info.device.uppercased())", bundle: .module)
            case .unavailable(let reason):
                Circle().fill(.orange).frame(width: 7, height: 7)
                Text("AI engine unavailable", bundle: .module).help(reason)
                Button { Task { await model.connectWorker() } } label: { Image(systemName: "arrow.clockwise") }
                    .buttonStyle(.borderless)
                    .help(String(localized: "Retry", bundle: .module))
            }
        }
        .font(.caption)
        .foregroundStyle(.secondary)
    }
}

struct SongListView: View {
    @Environment(AppModel.self) private var model
    private let pendingDeletionState = State<Song?>(initialValue: nil)
    private var pendingDeletion: Song? {
        get { pendingDeletionState.wrappedValue }
        nonmutating set { pendingDeletionState.wrappedValue = newValue }
    }

    var body: some View {
        @Bindable var model = model
        List(model.visibleSongs, selection: $model.selectedSongID) { song in
            SongRow(song: song)
                .tag(song.id)
                .contextMenu {
                    Button(String(localized: "Edit Info…", bundle: .module)) { model.editingInfo = song }
                    Button(song.isFavorite ? String(localized: "Remove from Favorites", bundle: .module)
                                           : String(localized: "Add to Favorites", bundle: .module)) {
                        model.toggleFavorite(song)
                    }
                    if song.hasStems {
                        Button(String(localized: "Delete Generated Stems", bundle: .module)) { model.deleteStems(of: song) }
                            .disabled(!model.canChangeSongFiles(song))
                    }
                    Divider()
                    Button(String(localized: "Remove from Library…", bundle: .module), role: .destructive) {
                        pendingDeletion = song
                    }
                    .disabled(!model.canChangeSongFiles(song))
                }
        }
        .searchable(text: $model.query.search, placement: .sidebar,
                    prompt: Text("Title, artist or album", bundle: .module))
        .toolbar {
            ToolbarItem {
                Picker(selection: $model.query.sort) {
                    Text("Date Imported", bundle: .module).tag(LibrarySort.dateImported)
                    Text("Title", bundle: .module).tag(LibrarySort.title)
                    Text("Artist", bundle: .module).tag(LibrarySort.artist)
                } label: {
                    Label(String(localized: "Sort", bundle: .module), systemImage: "arrow.up.arrow.down")
                }
                .pickerStyle(.menu)
            }
        }
        .overlay {
            if model.visibleSongs.isEmpty && model.query.isFiltered {
                ContentUnavailableView {
                    Label(String(localized: "No matches", bundle: .module), systemImage: "magnifyingglass")
                } actions: {
                    Button(String(localized: "Clear filters", bundle: .module)) { model.query.clearFilters() }
                }
            } else if model.visibleSongs.isEmpty {
                ContentUnavailableView {
                    Label(String(localized: "No Songs", bundle: .module), systemImage: "music.note")
                } description: {
                    Text("Drop audio files here or use Import.", bundle: .module)
                }
            }
        }
        .confirmationDialog(Text("Remove this song from the library?", bundle: .module),
                            isPresented: Binding(get: { pendingDeletion != nil }, set: { if !$0 { pendingDeletion = nil } }),
                            presenting: pendingDeletion) { song in
            if !song.takes.isEmpty {
                Button(String(localized: "Save Takes and Remove…", bundle: .module)) { model.backupAndDelete(song) }
                Button(String(localized: "Delete Song and Takes", bundle: .module), role: .destructive) { model.delete(song) }
            } else {
                Button(String(localized: "Remove", bundle: .module), role: .destructive) { model.delete(song) }
            }
            Button(String(localized: "Cancel", bundle: .module), role: .cancel) {}
        } message: { song in
            if !song.takes.isEmpty {
                Text(String(format: String(localized: "Removing “%@” permanently deletes the library copy, stems and recordings (%d). Save the recordings as WAV files first to keep them. Your original audio is untouched.", bundle: .module), song.title, song.takes.count))
            } else {
                Text("The library copy and generated stems are deleted. Your original audio file is not touched.", bundle: .module)
            }
        }
    }
}

struct SongRow: View {
    @Environment(AppModel.self) private var model
    let song: Song

    var body: some View {
        HStack(spacing: 10) {
            ArtworkView(url: model.artworkURL(for: song), size: 38)
            VStack(alignment: .leading, spacing: 2) {
                Text(song.title).font(.body.weight(.medium)).lineLimit(1)
                Text(song.artist.isEmpty ? String(localized: "Unknown Artist", bundle: .module) : song.artist)
                    .font(.caption).foregroundStyle(.secondary).lineLimit(1)
            }
            Spacer(minLength: 4)
            if model.backingUpSongID == song.id {
                ProgressView().controlSize(.small).accessibilityLabel(Text("Saving takes…", bundle: .module))
            }
            if song.isFavorite {
                Image(systemName: "star.fill").font(.caption2).foregroundStyle(.yellow)
                    .accessibilityLabel(Text("Favorite", bundle: .module))
            }
            VStack(alignment: .trailing, spacing: 3) {
                Text(TimeFormatting.clock(song.durationSeconds)).font(.caption.monospacedDigit())
                if let job = model.job, job.songID == song.id {
                    if let fraction = job.fraction {
                        ProgressView(value: fraction).frame(width: 40)
                    } else {
                        ProgressView().controlSize(.mini)
                    }
                } else if song.hasStems {
                    Label(String(song.stems.count), systemImage: "square.stack.3d.up.fill")
                        .font(.caption.weight(.medium)).foregroundStyle(.primary)
                        .help(song.stemSummary.map(\.localizedName).joined(separator: " · "))
                        .accessibilityLabel(Text(song.stemSummary.map(\.localizedName).joined(separator: ", ")))
                }
            }.fixedSize()
        }
        .padding(.vertical, 3)
    }
}

struct EmptyLibraryView: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        ContentUnavailableView {
            Label(String(localized: "Guitar Companion", bundle: .module), systemImage: "guitars")
        } description: {
            Text("Import a song, remove the instruments you want to play, and practice along with the original recording.", bundle: .module)
        } actions: {
            HStack {
                Button(String(localized: "Import Audio…", bundle: .module)) { model.isImporting = true }
                    .buttonStyle(.borderedProminent)
                Button(String(localized: "Import from Web Address…", bundle: .module)) { model.isURLImportPresented = true }
            }
        }
    }
}
