import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

public enum ArtworkError: Error, Equatable {
    case unreadableImage
    case encodingFailed
}

/// Turns a picture (e.g. a 16:9 video thumbnail) into square cover art.
public enum Artwork {
    /// Crops the centre square, scales it down to at most `maxSide` pixels and
    /// returns it as JPEG.
    public static func squareCrop(_ data: Data, maxSide: Int = 1000) throws -> Data {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil),
              let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else { throw ArtworkError.unreadableImage }
        let side = min(image.width, image.height)
        let crop = CGRect(x: (image.width - side) / 2, y: (image.height - side) / 2, width: side, height: side)
        guard side > 0, let square = image.cropping(to: crop) else { throw ArtworkError.unreadableImage }

        let output = min(side, maxSide)
        guard let ctx = CGContext(data: nil, width: output, height: output, bitsPerComponent: 8, bytesPerRow: 0,
                                  space: CGColorSpace(name: CGColorSpace.sRGB)!,
                                  bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else { throw ArtworkError.encodingFailed }
        ctx.interpolationQuality = .high
        ctx.draw(square, in: CGRect(x: 0, y: 0, width: output, height: output))
        guard let scaled = ctx.makeImage() else { throw ArtworkError.encodingFailed }

        let result = NSMutableData()
        guard let dest = CGImageDestinationCreateWithData(result, UTType.jpeg.identifier as CFString, 1, nil)
        else { throw ArtworkError.encodingFailed }
        CGImageDestinationAddImage(dest, scaled, [kCGImageDestinationLossyCompressionQuality: 0.9] as CFDictionary)
        guard CGImageDestinationFinalize(dest) else { throw ArtworkError.encodingFailed }
        return result as Data
    }
}
