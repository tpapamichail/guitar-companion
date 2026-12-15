// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "GuitarCompanion",
    defaultLocalization: "en",
    platforms: [.macOS(.v15)],
    products: [
        .executable(name: "GuitarCompanion", targets: ["GuitarCompanion"]),
        .library(name: "GuitarCompanionCore", targets: ["GuitarCompanionCore"]),
    ],
    targets: [
        // UI-independent domain, services, audio engine and persistence.
        .target(name: "GuitarCompanionCore"),
        // SwiftUI application shell.
        .executableTarget(
            name: "GuitarCompanion",
            dependencies: ["GuitarCompanionCore"],
            resources: [.process("Resources")]
        ),
        .testTarget(
            name: "GuitarCompanionCoreTests",
            dependencies: ["GuitarCompanionCore"],
            resources: [.copy("Fixtures")]
        ),
    ]
)
