// swift-tools-version: 6.0
// Out-of-tree compatibility checker for the JUCE port (macOS only, never part of
// the CMake build). It links the real Swift GuitarCompanionCore through a path
// dependency on the repository root, writes the golden JSON fixtures with the
// Swift encoder and decodes the fixtures the C++ codec wrote.
// Run it through run.sh, which keeps the build products out of the source tree.
import PackageDescription

let package = Package(
    name: "swift-compat",
    platforms: [.macOS(.v15)],
    dependencies: [.package(name: "GuitarCompanion", path: "../../..")],
    targets: [
        .executableTarget(
            name: "swift-compat",
            dependencies: [.product(name: "GuitarCompanionCore", package: "GuitarCompanion")]
        ),
    ]
)
