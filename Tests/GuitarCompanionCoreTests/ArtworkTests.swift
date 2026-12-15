import CoreGraphics
import Foundation
import ImageIO
import Testing
import UniformTypeIdentifiers
@testable import GuitarCompanionCore

/// A PNG made of three vertical bands: red | green | blue, split at `cuts`.
func makeBandedImage(width: Int, height: Int, cuts: (Int, Int)) throws -> Data {
    let ctx = try #require(CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: 0,
                                     space: CGColorSpace(name: CGColorSpace.sRGB)!,
                                     bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
    let bands: [(Int, Int, CGColor)] = [(0, cuts.0, CGColor(red: 1, green: 0, blue: 0, alpha: 1)),
                                        (cuts.0, cuts.1, CGColor(red: 0, green: 1, blue: 0, alpha: 1)),
                                        (cuts.1, width, CGColor(red: 0, green: 0, blue: 1, alpha: 1))]
    for (from, to, color) in bands {
        ctx.setFillColor(color)
        ctx.fill(CGRect(x: from, y: 0, width: to - from, height: height))
    }
    let data = NSMutableData()
    let dest = try #require(CGImageDestinationCreateWithData(data, UTType.png.identifier as CFString, 1, nil))
    CGImageDestinationAddImage(dest, try #require(ctx.makeImage()), nil)
    #expect(CGImageDestinationFinalize(dest))
    return data as Data
}

/// RGB of the pixel at (x, y), top-left origin.
func pixel(_ image: CGImage, _ x: Int, _ y: Int) throws -> (Int, Int, Int) {
    var bytes = [UInt8](repeating: 0, count: 4)
    let ctx = try #require(CGContext(data: &bytes, width: 1, height: 1, bitsPerComponent: 8, bytesPerRow: 4,
                                     space: CGColorSpace(name: CGColorSpace.sRGB)!,
                                     bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
    ctx.draw(image, in: CGRect(x: -x, y: -(image.height - 1 - y), width: image.width, height: image.height))
    return (Int(bytes[0]), Int(bytes[1]), Int(bytes[2]))
}

func decode(_ data: Data) throws -> (CGImage, String?) {
    let source = try #require(CGImageSourceCreateWithData(data as CFData, nil))
    return (try #require(CGImageSourceCreateImageAtIndex(source, 0, nil)), CGImageSourceGetType(source) as String?)
}

@Suite struct ArtworkTests {
    @Test func wideImageIsCroppedToItsCentreSquare() throws {
        // 1600×900: the centre square spans x 350…1250, exactly the green band.
        let wide = try makeBandedImage(width: 1600, height: 900, cuts: (350, 1250))
        let (image, type) = try decode(try Artwork.squareCrop(wide))
        #expect(type == UTType.jpeg.identifier)
        #expect(image.width == 900 && image.height == 900)
        for (x, y) in [(3, 3), (896, 3), (3, 896), (896, 896), (450, 450)] {
            let (r, g, b) = try pixel(image, x, y)
            #expect(g > 200 && r < 60 && b < 60, "pixel \(x),\(y) = \(r),\(g),\(b)")
        }
    }

    @Test func tallImageIsCroppedToo() throws {
        let tall = try makeBandedImage(width: 400, height: 800, cuts: (100, 300))
        let (image, _) = try decode(try Artwork.squareCrop(tall))
        #expect(image.width == 400 && image.height == 400)
    }

    @Test func largeImagesAreScaledDown() throws {
        let big = try makeBandedImage(width: 3000, height: 2000, cuts: (500, 2500))
        let (image, _) = try decode(try Artwork.squareCrop(big, maxSide: 1000))
        #expect(image.width == 1000 && image.height == 1000)
    }

    @Test func rejectsDataThatIsNotAnImage() {
        #expect(throws: ArtworkError.unreadableImage) { try Artwork.squareCrop(Data("not an image".utf8)) }
    }
}
