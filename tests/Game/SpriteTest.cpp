// ============================================================
//  nova::Game sprite self-check — Image, Sprite, Canvas, atlas, animation
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <string>
#include <vector>

using namespace nova;

namespace {

constexpr float kEps = 1e-4f;

// 2x2 image:
//   (0,0) = laal      (1,0) = hara
//   (0,1) = neela     (1,1) = safed
Image makeQuad()
{
    Image img(2, 2);
    img.setPixel(0, 0, Rgba(255, 0, 0, 255));
    img.setPixel(1, 0, Rgba(0, 255, 0, 255));
    img.setPixel(0, 1, Rgba(0, 0, 255, 255));
    img.setPixel(1, 1, Rgba(255, 255, 255, 255));
    return img;
}

int countOpaque(const Image& img)
{
    int count = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (img.pixel(x, y).a != 0) { ++count; }
        }
    }
    return count;
}

int countColor(const Image& img, Rgba color)
{
    int count = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (img.pixel(x, y) == color) { ++count; }
        }
    }
    return count;
}

std::vector<std::uint8_t> makePpm(int width, int height, const std::string& header)
{
    std::vector<std::uint8_t> bytes(header.begin(), header.end());
    for (int i = 0; i < width * height; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(10 + i));
        bytes.push_back(static_cast<std::uint8_t>(20 + i));
        bytes.push_back(static_cast<std::uint8_t>(30 + i));
    }
    return bytes;
}

} // namespace

NOVA_TEST_MAIN("sprite")

    // ============================================================
    //  Rgba
    // ============================================================
    {
        const Rgba red(255, 0, 0);
        NOVA_CHECK_EQ(red.r, 255);
        NOVA_CHECK_EQ(red.g, 0);
        NOVA_CHECK_EQ(red.b, 0);
        NOVA_CHECK_EQ(red.a, 255);              // default alpha = 255

        const Rgba hex = Rgba::fromHex(0x112233u, 128);
        NOVA_CHECK_EQ(hex.r, 0x11);
        NOVA_CHECK_EQ(hex.g, 0x22);
        NOVA_CHECK_EQ(hex.b, 0x33);
        NOVA_CHECK_EQ(hex.a, 128);
        NOVA_CHECK_EQ(hex.packed(), 0x11223380u);

        NOVA_CHECK_TRUE(red == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(red != Rgba(255, 0, 0, 254));
        NOVA_CHECK_EQ(kWhite.packed(), 0xFFFFFFFFu);
        NOVA_CHECK_EQ(kTransparent.packed(), 0x00000000u);
    }

    // ============================================================
    //  SpriteRect
    // ============================================================
    {
        const SpriteRect empty;
        NOVA_CHECK_TRUE(empty.empty());
        NOVA_CHECK_EQ(empty.area(), 0);

        const SpriteRect rect(4, 6, 10, 8);
        NOVA_CHECK_FALSE(rect.empty());
        NOVA_CHECK_EQ(rect.right(), 14);
        NOVA_CHECK_EQ(rect.bottom(), 14);
        NOVA_CHECK_EQ(rect.area(), 80);
        NOVA_CHECK_TRUE(rect.contains(4, 6));
        NOVA_CHECK_TRUE(rect.contains(13, 13));
        NOVA_CHECK_FALSE(rect.contains(14, 13));
        NOVA_CHECK_FALSE(rect.contains(3, 6));
        NOVA_CHECK_TRUE(rect == SpriteRect(4, 6, 10, 8));
        NOVA_CHECK_TRUE(rect != SpriteRect(4, 6, 10, 9));

        const SpriteRect zeroWide(0, 0, 0, 5);
        NOVA_CHECK_TRUE(zeroWide.empty());
        NOVA_CHECK_FALSE(zeroWide.contains(0, 0));
    }

    // ============================================================
    //  Image — size, pixel, fill, subImage
    // ============================================================
    {
        Image img(4, 3);
        NOVA_CHECK_EQ(img.width(), 4);
        NOVA_CHECK_EQ(img.height(), 3);
        NOVA_CHECK_FALSE(img.empty());
        NOVA_CHECK_EQ(static_cast<long long>(img.data().size()), 4LL * 3 * 4);
        NOVA_CHECK_TRUE(img.pixel(0, 0) == kTransparent);
        NOVA_CHECK_TRUE(img.inBounds(3, 2));
        NOVA_CHECK_FALSE(img.inBounds(4, 2));
        NOVA_CHECK_FALSE(img.inBounds(-1, 0));

        img.setPixel(1, 1, Rgba(1, 2, 3, 4));
        NOVA_CHECK_TRUE(img.pixel(1, 1) == Rgba(1, 2, 3, 4));

        // out of bounds — kuch nahi hota, crash bhi nahi
        NOVA_CHECK_TRUE(img.pixel(-1, 0) == kTransparent);
        NOVA_CHECK_TRUE(img.pixel(99, 99) == kTransparent);
        img.setPixel(-1, -1, Rgba(9, 9, 9, 9));
        img.setPixel(4, 0, Rgba(9, 9, 9, 9));
        img.setPixel(0, 3, Rgba(9, 9, 9, 9));
        NOVA_CHECK_EQ(countOpaque(img), 1);

        img.fill(Rgba(7, 8, 9, 255));
        NOVA_CHECK_EQ(countOpaque(img), 12);
        NOVA_CHECK_TRUE(img.pixel(3, 2) == Rgba(7, 8, 9, 255));

        // khaali image
        Image none;
        NOVA_CHECK_TRUE(none.empty());
        NOVA_CHECK_EQ(none.width(), 0);
        NOVA_CHECK_TRUE(none.pixel(0, 0) == kTransparent);

        Image negative(-5, 4);
        NOVA_CHECK_TRUE(negative.empty());
        NOVA_CHECK_EQ(negative.width(), 0);

        Image zero(0, 0);
        NOVA_CHECK_TRUE(zero.empty());
    }

    // ============================================================
    //  Image — subImage (clipping ke saath)
    // ============================================================
    {
        Image img(4, 4, Rgba(10, 20, 30, 255));
        img.setPixel(2, 2, Rgba(200, 0, 0, 255));

        const Image full = img.subImage(0, 0, 4, 4);
        NOVA_CHECK_EQ(full.width(), 4);
        NOVA_CHECK_EQ(full.height(), 4);
        NOVA_CHECK_TRUE(full.pixel(2, 2) == Rgba(200, 0, 0, 255));

        const Image part = img.subImage(1, 1, 2, 2);
        NOVA_CHECK_EQ(part.width(), 2);
        NOVA_CHECK_EQ(part.height(), 2);
        NOVA_CHECK_TRUE(part.pixel(1, 1) == Rgba(200, 0, 0, 255));   // (2,2) original
        NOVA_CHECK_TRUE(part.pixel(0, 0) == Rgba(10, 20, 30, 255));

        // right/bottom se bahar -> clip
        const Image clipped = img.subImage(3, 3, 10, 10);
        NOVA_CHECK_EQ(clipped.width(), 1);
        NOVA_CHECK_EQ(clipped.height(), 1);
        NOVA_CHECK_TRUE(clipped.pixel(0, 0) == Rgba(10, 20, 30, 255));

        // poori tarah bahar -> khaali
        const Image outside = img.subImage(10, 10, 4, 4);
        NOVA_CHECK_TRUE(outside.empty());

        // negative x/y bhi clip hota hai
        const Image negative = img.subImage(-2, -2, 4, 4);
        NOVA_CHECK_EQ(negative.width(), 2);
        NOVA_CHECK_EQ(negative.height(), 2);

        // zero / negative size -> khaali
        NOVA_CHECK_TRUE(img.subImage(0, 0, 0, 4).empty());
        NOVA_CHECK_TRUE(img.subImage(0, 0, 4, -1).empty());
    }

    // ============================================================
    //  Image — fromRGBA / fromSize
    // ============================================================
    {
        std::vector<std::uint8_t> rgba = {
            1, 2, 3, 255,  4, 5, 6, 255,
            7, 8, 9, 128,  10, 11, 12, 0,
        };
        const Image img = Image::fromRGBA(2, 2, rgba);
        NOVA_CHECK_EQ(img.width(), 2);
        NOVA_CHECK_EQ(img.height(), 2);
        NOVA_CHECK_TRUE(img.pixel(0, 0) == Rgba(1, 2, 3, 255));
        NOVA_CHECK_TRUE(img.pixel(1, 1) == Rgba(10, 11, 12, 0));

        // chhota buffer -> khaali image
        std::vector<std::uint8_t> shortBuffer = {1, 2, 3, 4};
        NOVA_CHECK_TRUE(Image::fromRGBA(2, 2, shortBuffer).empty());
        NOVA_CHECK_TRUE(Image::fromRGBA(0, 0, rgba).empty());
        NOVA_CHECK_TRUE(Image::fromRGBA(-2, 2, rgba).empty());

        const Image sized = Image::fromSize(3, 1, Rgba(50, 60, 70, 255));
        NOVA_CHECK_EQ(sized.width(), 3);
        NOVA_CHECK_TRUE(sized.pixel(2, 0) == Rgba(50, 60, 70, 255));
    }

    // ============================================================
    //  Image — PPM (P6)
    // ============================================================
    {
        std::vector<std::uint8_t> good = makePpm(2, 2, "P6\n2 2\n255\n");
        Image ppm;
        NOVA_CHECK_TRUE(ppm.loadPPM(good));
        NOVA_CHECK_EQ(ppm.width(), 2);
        NOVA_CHECK_EQ(ppm.height(), 2);
        NOVA_CHECK_TRUE(ppm.pixel(0, 0) == Rgba(10, 20, 30, 255));
        NOVA_CHECK_TRUE(ppm.pixel(1, 1) == Rgba(13, 23, 33, 255));   // index 3
        NOVA_CHECK_EQ(ppm.pixel(0, 0).a, 255);                       // PPM me alpha nahi
        NOVA_CHECK_STR_EQ(ppm.lastError(), "");

        // comment ke saath bhi header padhna chahiye
        std::vector<std::uint8_t> commented = makePpm(1, 1, "P6\n# mera comment\n1 1\n255\n");
        std::string error;
        const Image fromPpm = Image::fromPPM(commented, &error);
        NOVA_CHECK_FALSE(fromPpm.empty());
        NOVA_CHECK_STR_EQ(error, "");

        // galat magic
        std::vector<std::uint8_t> badMagic = makePpm(2, 2, "P3\n2 2\n255\n");
        NOVA_CHECK_FALSE(ppm.loadPPM(badMagic));
        NOVA_CHECK_TRUE(ppm.empty());
        NOVA_CHECK_FALSE(ppm.lastError().empty());

        // data chhota
        std::vector<std::uint8_t> truncated = makePpm(2, 2, "P6\n2 2\n255\n");
        truncated.resize(truncated.size() - 3);
        NOVA_CHECK_FALSE(ppm.loadPPM(truncated));
        NOVA_CHECK_FALSE(ppm.lastError().empty());

        // maxval 255 nahi
        std::vector<std::uint8_t> badMax = makePpm(2, 2, "P6\n2 2\n100\n");
        NOVA_CHECK_FALSE(ppm.loadPPM(badMax));

        // header adhoora
        std::vector<std::uint8_t> shortHeader = {'P', '6', '\n', '2'};
        NOVA_CHECK_FALSE(ppm.loadPPM(shortHeader));

        // khaali / zero size
        std::vector<std::uint8_t> zeroSize = makePpm(0, 0, "P6\n0 0\n255\n");
        NOVA_CHECK_FALSE(ppm.loadPPM(zeroSize));
    }

    // ============================================================
    //  Sprite — source rect, flip, tint, origin, scale
    // ============================================================
    {
        const Image quad = makeQuad();

        const Sprite full = Sprite::fromImage(quad);
        NOVA_CHECK_TRUE(full.hasImage());
        NOVA_CHECK_TRUE(full.valid());
        NOVA_CHECK_TRUE(full.source() == SpriteRect(0, 0, 2, 2));
        NOVA_CHECK_EQ(full.drawnWidth(), 2);
        NOVA_CHECK_EQ(full.drawnHeight(), 2);
        NOVA_CHECK_FALSE(full.flipX());
        NOVA_CHECK_FALSE(full.flipY());
        NOVA_CHECK_TRUE(full.tint() == kWhite);
        NOVA_CHECK_EQ(full.originX(), 0);
        NOVA_CHECK_EQ(full.originY(), 0);
        NOVA_CHECK_NEAR(full.scale(), 1.0f, kEps);

        // khaali sprite
        const Sprite nothing;
        NOVA_CHECK_FALSE(nothing.hasImage());
        NOVA_CHECK_FALSE(nothing.valid());
        NOVA_CHECK_EQ(nothing.drawnWidth(), 0);
        NOVA_CHECK_TRUE(nothing.clippedSource().empty());

        // region image ke bahar -> invalid
        const Sprite outside = Sprite::fromRegion(quad, SpriteRect(10, 10, 2, 2));
        NOVA_CHECK_FALSE(outside.valid());
        NOVA_CHECK_TRUE(outside.clippedSource().empty());
        NOVA_CHECK_EQ(outside.drawnWidth(), 0);

        // aadha bahar -> clip ho jaata hai
        const Sprite half = Sprite::fromRegion(quad, SpriteRect(1, 1, 4, 4));
        NOVA_CHECK_TRUE(half.valid());
        NOVA_CHECK_TRUE(half.clippedSource() == SpriteRect(1, 1, 1, 1));
        NOVA_CHECK_EQ(half.drawnWidth(), 1);

        // flip
        Sprite flipped = full;
        flipped.setFlip(true, false);
        NOVA_CHECK_TRUE(flipped.flipX());
        NOVA_CHECK_FALSE(flipped.flipY());
        flipped.setFlipY(true);
        NOVA_CHECK_TRUE(flipped.flipY());
        flipped.setFlipX(false);
        NOVA_CHECK_FALSE(flipped.flipX());

        // tint
        Sprite tinted = full;
        tinted.setTint(Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(tinted.tint() == Rgba(255, 0, 0, 255));

        // origin
        Sprite anchored = full;
        anchored.setOrigin(1, 1);
        NOVA_CHECK_EQ(anchored.originX(), 1);
        NOVA_CHECK_EQ(anchored.originY(), 1);

        // scale
        Sprite scaled = full;
        scaled.setScale(3.0f);
        NOVA_CHECK_NEAR(scaled.scale(), 3.0f, kEps);
        NOVA_CHECK_EQ(scaled.drawnWidth(), 6);
        NOVA_CHECK_EQ(scaled.drawnHeight(), 6);
        scaled.setScale(0.5f);
        NOVA_CHECK_EQ(scaled.drawnWidth(), 1);
        scaled.setScale(0.0f);
        NOVA_CHECK_EQ(scaled.drawnWidth(), 0);
        NOVA_CHECK_EQ(scaled.drawnHeight(), 0);
        scaled.setScale(-2.0f);                      // negative -> 0
        NOVA_CHECK_NEAR(scaled.scale(), 0.0f, kEps);

        // ek hi image share hoti hai
        NOVA_CHECK_TRUE(full.image() == tinted.image());
    }

    // ============================================================
    //  Canvas — fillRect, clear, clipping
    // ============================================================
    {
        Canvas canvas(4, 4);
        NOVA_CHECK_EQ(canvas.width(), 4);
        NOVA_CHECK_EQ(canvas.height(), 4);
        NOVA_CHECK_EQ(countOpaque(canvas.image()), 0);

        canvas.fillRect(1, 1, 2, 2, Rgba(255, 0, 0, 255));
        NOVA_CHECK_EQ(countOpaque(canvas.image()), 4);
        NOVA_CHECK_TRUE(canvas.pixel(1, 1) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(2, 2) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kTransparent);
        NOVA_CHECK_TRUE(canvas.pixel(3, 3) == kTransparent);

        // canvas ke bahar clip
        Canvas edge(4, 4);
        edge.fillRect(-2, -2, 4, 4, Rgba(0, 255, 0, 255));
        NOVA_CHECK_EQ(countOpaque(edge.image()), 4);
        NOVA_CHECK_TRUE(edge.pixel(0, 0) == Rgba(0, 255, 0, 255));
        NOVA_CHECK_TRUE(edge.pixel(1, 1) == Rgba(0, 255, 0, 255));
        NOVA_CHECK_TRUE(edge.pixel(2, 2) == kTransparent);

        edge.fillRect(10, 10, 3, 3, Rgba(0, 0, 255, 255));          // poora bahar
        NOVA_CHECK_EQ(countOpaque(edge.image()), 4);
        edge.fillRect(0, 0, 0, 4, Rgba(0, 0, 255, 255));            // zero size
        edge.fillRect(0, 0, 4, -3, Rgba(0, 0, 255, 255));
        NOVA_CHECK_EQ(countOpaque(edge.image()), 4);

        // clear
        edge.clear(Rgba(9, 9, 9, 255));
        NOVA_CHECK_EQ(countColor(edge.image(), Rgba(9, 9, 9, 255)), 16);
        edge.clear();
        NOVA_CHECK_EQ(countOpaque(edge.image()), 0);

        // khaali canvas par draw -> kuch nahi
        Canvas empty;
        empty.fillRect(0, 0, 4, 4, Rgba(255, 255, 255, 255));
        NOVA_CHECK_TRUE(empty.empty());
    }

    // ============================================================
    //  Canvas — blit (position, clip, flip, tint, origin, scale)
    // ============================================================
    {
        const Image quad = makeQuad();
        const Sprite sprite = Sprite::fromImage(quad);

        // seedha draw
        Canvas canvas(4, 4);
        NOVA_CHECK_TRUE(canvas.blit(sprite, 1, 1));
        NOVA_CHECK_TRUE(canvas.pixel(1, 1) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(2, 1) == Rgba(0, 255, 0, 255));
        NOVA_CHECK_TRUE(canvas.pixel(1, 2) == Rgba(0, 0, 255, 255));
        NOVA_CHECK_TRUE(canvas.pixel(2, 2) == Rgba(255, 255, 255, 255));
        NOVA_CHECK_EQ(countOpaque(canvas.image()), 4);
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == kTransparent);

        // (0,0) par — poora canvas bhar gaya
        Canvas origin(4, 4);
        origin.blit(sprite, 0, 0);
        NOVA_CHECK_EQ(countOpaque(origin.image()), 4);

        // left/top se bahar -> clip
        Canvas clip(4, 4);
        NOVA_CHECK_TRUE(clip.blit(sprite, -1, -1));
        NOVA_CHECK_EQ(countOpaque(clip.image()), 1);
        NOVA_CHECK_TRUE(clip.pixel(0, 0) == Rgba(255, 255, 255, 255));   // (1,1) wala

        // poora canvas ke bahar -> false, kuch nahi
        Canvas far(4, 4);
        NOVA_CHECK_FALSE(far.blit(sprite, 10, 10));
        NOVA_CHECK_FALSE(far.blit(sprite, -10, -10));
        NOVA_CHECK_EQ(countOpaque(far.image()), 0);

        // flipX — column ulta
        Canvas fx(4, 4);
        Sprite mirror = sprite;
        mirror.setFlip(true, false);
        fx.blit(mirror, 0, 0);
        NOVA_CHECK_TRUE(fx.pixel(0, 0) == Rgba(0, 255, 0, 255));        // hara left me
        NOVA_CHECK_TRUE(fx.pixel(1, 0) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(fx.pixel(0, 1) == Rgba(255, 255, 255, 255));
        NOVA_CHECK_TRUE(fx.pixel(1, 1) == Rgba(0, 0, 255, 255));

        // flipY — row ulta
        Canvas fy(4, 4);
        mirror = sprite;
        mirror.setFlip(false, true);
        fy.blit(mirror, 0, 0);
        NOVA_CHECK_TRUE(fy.pixel(0, 0) == Rgba(0, 0, 255, 255));        // neela upar
        NOVA_CHECK_TRUE(fy.pixel(0, 1) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(fy.pixel(1, 1) == Rgba(0, 255, 0, 255));

        // dono flip
        Canvas fxy(4, 4);
        mirror = sprite;
        mirror.setFlip(true, true);
        fxy.blit(mirror, 0, 0);
        NOVA_CHECK_TRUE(fxy.pixel(0, 0) == Rgba(255, 255, 255, 255));
        NOVA_CHECK_TRUE(fxy.pixel(1, 1) == Rgba(255, 0, 0, 255));

        // tint — safed sprite ko laal banao
        Image white(1, 1, Rgba(255, 255, 255, 255));
        Sprite tinted(white);
        tinted.setTint(Rgba(255, 0, 0, 255));
        Canvas tintCanvas(2, 2);
        tintCanvas.blit(tinted, 0, 0);
        NOVA_CHECK_TRUE(tintCanvas.pixel(0, 0) == Rgba(255, 0, 0, 255));

        // tint ka alpha — transparent canvas par aadha transparent
        Sprite halfAlpha(white);
        halfAlpha.setTint(Rgba(255, 255, 255, 128));
        Canvas alphaCanvas(2, 2);
        alphaCanvas.blit(halfAlpha, 0, 0);
        NOVA_CHECK_EQ(alphaCanvas.pixel(0, 0).a, 128);
        NOVA_CHECK_EQ(alphaCanvas.pixel(0, 0).r, 255);

        // tint alpha 0 -> kuch draw nahi
        Sprite invisible(white);
        invisible.setTint(Rgba(255, 255, 255, 0));
        Canvas invisibleCanvas(2, 2);
        NOVA_CHECK_FALSE(invisibleCanvas.blit(invisible, 0, 0));
        NOVA_CHECK_EQ(countOpaque(invisibleCanvas.image()), 0);

        // opaque neeche wale ke upar alpha blend
        Canvas blend(2, 2, Rgba(0, 0, 0, 255));
        Sprite redHalf(white);
        redHalf.setTint(Rgba(255, 0, 0, 128));
        blend.blit(redHalf, 0, 0);
        NOVA_CHECK_EQ(blend.pixel(0, 0).r, 128);
        NOVA_CHECK_EQ(blend.pixel(0, 0).g, 0);
        NOVA_CHECK_EQ(blend.pixel(0, 0).a, 255);

        // transparent source pixel -> neeche wala waisa hi rehta hai
        Canvas over(2, 2, Rgba(1, 2, 3, 255));
        Image hole(1, 1, kTransparent);
        Sprite holeSprite(hole);
        NOVA_CHECK_FALSE(over.blit(holeSprite, 0, 0));
        NOVA_CHECK_TRUE(over.pixel(0, 0) == Rgba(1, 2, 3, 255));

        // origin — (x, y) origin par jaata hai
        Canvas anchored(6, 6);
        Sprite withOrigin = sprite;
        withOrigin.setOrigin(1, 1);
        anchored.blit(withOrigin, 3, 3);
        NOVA_CHECK_TRUE(anchored.pixel(2, 2) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(anchored.pixel(3, 3) == Rgba(255, 255, 255, 255));
        NOVA_CHECK_EQ(countOpaque(anchored.image()), 4);

        // scale 2 — nearest neighbour, har pixel 2x2
        Canvas big(6, 6);
        Sprite doubled = sprite;
        doubled.setScale(2.0f);
        NOVA_CHECK_EQ(doubled.drawnWidth(), 4);
        big.blit(doubled, 0, 0);
        NOVA_CHECK_EQ(countOpaque(big.image()), 16);
        NOVA_CHECK_TRUE(big.pixel(0, 0) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(big.pixel(1, 1) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_TRUE(big.pixel(2, 0) == Rgba(0, 255, 0, 255));
        NOVA_CHECK_TRUE(big.pixel(0, 2) == Rgba(0, 0, 255, 255));
        NOVA_CHECK_TRUE(big.pixel(3, 3) == Rgba(255, 255, 255, 255));
        NOVA_CHECK_TRUE(big.pixel(4, 0) == kTransparent);

        // scale 0 -> kuch draw nahi
        Canvas none(4, 4);
        Sprite zero = sprite;
        zero.setScale(0.0f);
        NOVA_CHECK_FALSE(none.blit(zero, 0, 0));
        NOVA_CHECK_EQ(countOpaque(none.image()), 0);

        // invalid sprite -> false
        NOVA_CHECK_FALSE(none.blit(Sprite(), 0, 0));
        NOVA_CHECK_FALSE(none.blit(Sprite::fromRegion(quad, SpriteRect(9, 9, 2, 2)), 0, 0));

        // blitImage shortcut
        Canvas shortcut(4, 4);
        NOVA_CHECK_TRUE(shortcut.blitImage(quad, 1, 1));
        NOVA_CHECK_TRUE(shortcut.pixel(1, 1) == Rgba(255, 0, 0, 255));
        NOVA_CHECK_FALSE(shortcut.blitImage(Image(), 0, 0));
    }

    // ============================================================
    //  blendOver
    // ============================================================
    {
        const Rgba dst(100, 100, 100, 255);
        NOVA_CHECK_TRUE(blendOver(dst, Rgba(0, 0, 0, 0)) == dst);          // transparent src
        NOVA_CHECK_TRUE(blendOver(dst, Rgba(10, 20, 30, 255)) == Rgba(10, 20, 30, 255));
        NOVA_CHECK_TRUE(blendOver(kTransparent, Rgba(10, 20, 30, 128)) == Rgba(10, 20, 30, 128));
        const Rgba mixed = blendOver(dst, Rgba(200, 0, 0, 128));
        NOVA_CHECK_GE(mixed.r, 149);
        NOVA_CHECK_LE(mixed.r, 151);
        NOVA_CHECK_LE(mixed.g, 51);
        NOVA_CHECK_EQ(mixed.a, 255);
    }

    // ============================================================
    //  SpriteAtlas — grid, regions
    // ============================================================
    {
        Image sheet(16, 8, Rgba(1, 2, 3, 255));
        const SpriteAtlas atlas = SpriteAtlas::fromGrid(sheet, 8, 8);
        NOVA_CHECK_TRUE(atlas.hasImage());
        NOVA_CHECK_EQ(static_cast<long long>(atlas.regionCount()), 2);
        NOVA_CHECK_TRUE(atlas.hasRegion("0"));
        NOVA_CHECK_TRUE(atlas.hasRegion("1"));
        NOVA_CHECK_FALSE(atlas.hasRegion("2"));
        NOVA_CHECK_TRUE(atlas.region("0") == SpriteRect(0, 0, 8, 8));
        NOVA_CHECK_TRUE(atlas.region("1") == SpriteRect(8, 0, 8, 8));
        NOVA_CHECK_TRUE(atlas.region("nope").empty());
        NOVA_CHECK_EQ(atlas.regionIndex("0"), 0);
        NOVA_CHECK_EQ(atlas.regionIndex("1"), 1);
        NOVA_CHECK_EQ(atlas.regionIndex("nope"), -1);
        NOVA_CHECK_STR_EQ(atlas.regionName(1), "1");
        NOVA_CHECK_STR_EQ(atlas.regionName(-1), "");
        NOVA_CHECK_STR_EQ(atlas.regionName(99), "");

        // prefix ke saath
        const SpriteAtlas prefixed = SpriteAtlas::fromGrid(sheet, 8, 8, "tile_");
        NOVA_CHECK_TRUE(prefixed.hasRegion("tile_0"));
        NOVA_CHECK_TRUE(prefixed.hasRegion("tile_1"));
        NOVA_CHECK_EQ(static_cast<long long>(prefixed.regionCount()), 2);

        // 2D grid (2 columns x 2 rows)
        Image big(16, 16, Rgba(4, 5, 6, 255));
        const SpriteAtlas grid = SpriteAtlas::fromGrid(big, 8, 8);
        NOVA_CHECK_EQ(static_cast<long long>(grid.regionCount()), 4);
        NOVA_CHECK_TRUE(grid.region("2") == SpriteRect(0, 8, 8, 8));
        NOVA_CHECK_TRUE(grid.region("3") == SpriteRect(8, 8, 8, 8));

        // adhoori column chhod di jaati hai
        Image odd(20, 8, Rgba(1, 1, 1, 255));
        const SpriteAtlas oddAtlas = SpriteAtlas::fromGrid(odd, 8, 8);
        NOVA_CHECK_EQ(static_cast<long long>(oddAtlas.regionCount()), 2);

        // galat cell size -> koi region nahi
        NOVA_CHECK_EQ(static_cast<long long>(SpriteAtlas::fromGrid(sheet, 0, 8).regionCount()), 0);
        NOVA_CHECK_EQ(static_cast<long long>(SpriteAtlas::fromGrid(sheet, 8, -1).regionCount()), 0);
        NOVA_CHECK_EQ(static_cast<long long>(SpriteAtlas::fromGrid(Image(), 8, 8).regionCount()), 0);

        // addRegion / removeRegion
        SpriteAtlas manual(sheet);
        NOVA_CHECK_TRUE(manual.addRegion("hero", 0, 0, 8, 8));
        NOVA_CHECK_TRUE(manual.addRegion("enemy", SpriteRect(8, 0, 8, 8)));
        NOVA_CHECK_EQ(static_cast<long long>(manual.regionCount()), 2);
        NOVA_CHECK_FALSE(manual.addRegion("", 0, 0, 4, 4));              // khaali naam
        NOVA_CHECK_FALSE(manual.addRegion("empty", 0, 0, 0, 4));          // khaali rect
        NOVA_CHECK_EQ(static_cast<long long>(manual.regionCount()), 2);

        // wahi naam -> rect update ho jaata hai
        NOVA_CHECK_TRUE(manual.addRegion("hero", 0, 0, 4, 4));
        NOVA_CHECK_EQ(static_cast<long long>(manual.regionCount()), 2);
        NOVA_CHECK_TRUE(manual.region("hero") == SpriteRect(0, 0, 4, 4));

        // insertion order
        const std::vector<std::string> names = manual.regionNames();
        NOVA_CHECK_EQ(static_cast<long long>(names.size()), 2);
        NOVA_CHECK_STR_EQ(names[0], "hero");
        NOVA_CHECK_STR_EQ(names[1], "enemy");

        NOVA_CHECK_TRUE(manual.removeRegion("hero"));
        NOVA_CHECK_FALSE(manual.removeRegion("hero"));
        NOVA_CHECK_FALSE(manual.hasRegion("hero"));
        NOVA_CHECK_EQ(static_cast<long long>(manual.regionCount()), 1);

        // sprite()
        const Sprite heroSprite = atlas.sprite("0");
        NOVA_CHECK_TRUE(heroSprite.valid());
        NOVA_CHECK_TRUE(heroSprite.source() == SpriteRect(0, 0, 8, 8));
        NOVA_CHECK_EQ(heroSprite.image()->width(), 16);
    }

    // ============================================================
    //  SpriteAtlas — sprite(), JSON
    // ============================================================
    {
        Image sheet(16, 8, Rgba(1, 2, 3, 255));
        sheet.setPixel(0, 0, Rgba(255, 0, 0, 255));
        SpriteAtlas atlas = SpriteAtlas::fromGrid(sheet, 8, 8);

        const Sprite first = atlas.sprite("0");
        NOVA_CHECK_TRUE(first.valid());
        NOVA_CHECK_TRUE(first.hasImage());
        NOVA_CHECK_TRUE(first.source() == SpriteRect(0, 0, 8, 8));
        NOVA_CHECK_EQ(first.image()->width(), 16);

        const Sprite tinted = atlas.sprite("1", Rgba(0, 255, 0, 255));
        NOVA_CHECK_TRUE(tinted.tint() == Rgba(0, 255, 0, 255));
        NOVA_CHECK_TRUE(tinted.source() == SpriteRect(8, 0, 8, 8));

        // missing region -> invalid sprite
        NOVA_CHECK_FALSE(atlas.sprite("ghost").valid());
        NOVA_CHECK_FALSE(atlas.sprite("ghost").hasImage());

        // ---- JSON: object form ----
        SpriteAtlas fromJson(sheet);
        const std::string jsonObject =
            R"({"regions": {"hero": {"x": 0, "y": 0, "w": 8, "h": 8},)"
            R"( "enemy": {"x": 8, "y": 0, "w": 8, "h": 8}}})";
        NOVA_CHECK_TRUE(fromJson.loadJson(jsonObject));
        NOVA_CHECK_EQ(static_cast<long long>(fromJson.regionCount()), 2);
        NOVA_CHECK_TRUE(fromJson.hasRegion("hero"));
        NOVA_CHECK_TRUE(fromJson.region("enemy") == SpriteRect(8, 0, 8, 8));
        NOVA_CHECK_STR_EQ(fromJson.lastError(), "");

        // ---- JSON: array form ----
        SpriteAtlas fromArray(sheet);
        const std::string jsonArray =
            R"({"frames": [{"name": "a", "x": 0, "y": 0, "w": 4, "h": 4},)"
            R"( {"name": "b", "x": 4, "y": 0, "w": 4, "h": 4}]})";
        NOVA_CHECK_TRUE(fromArray.loadJson(jsonArray));
        NOVA_CHECK_EQ(static_cast<long long>(fromArray.regionCount()), 2);
        NOVA_CHECK_TRUE(fromArray.region("a") == SpriteRect(0, 0, 4, 4));
        NOVA_CHECK_TRUE(fromArray.region("b") == SpriteRect(4, 0, 4, 4));

        // ---- JSON: galat inputs ----
        SpriteAtlas bad(sheet);
        NOVA_CHECK_FALSE(bad.loadJson("ye json nahi hai"));
        NOVA_CHECK_FALSE(bad.lastError().empty());
        NOVA_CHECK_FALSE(bad.loadJson("[1, 2, 3]"));                     // root object nahi
        NOVA_CHECK_FALSE(bad.loadJson(R"({"foo": 1})"));                 // regions nahi
        NOVA_CHECK_FALSE(bad.loadJson(R"({"regions": {}})"));
        NOVA_CHECK_FALSE(bad.loadJson(R"({"regions": {"a": 5}})"));
        NOVA_CHECK_FALSE(bad.loadJson(R"({"regions": {"a": {"x": 0, "y": 0, "w": 0, "h": 4}}})"));
        NOVA_CHECK_FALSE(bad.loadJson(R"({"regions": {"a": {"x": 0, "y": 0, "w": 4}}})"));
        NOVA_CHECK_FALSE(bad.loadJson(R"({"frames": [{"x": 0, "y": 0, "w": 4, "h": 4}]})"));
        NOVA_CHECK_FALSE(bad.loadJson(R"({"frames": [7]})"));
        NOVA_CHECK_EQ(static_cast<long long>(bad.regionCount()), 0);

        // clearRegions
        fromJson.clearRegions();
        NOVA_CHECK_EQ(static_cast<long long>(fromJson.regionCount()), 0);
        NOVA_CHECK_FALSE(fromJson.hasRegion("hero"));
    }

    // ============================================================
    //  SpriteAnimation — loop, finish, restart
    // ============================================================
    {
        Image sheet(24, 8, Rgba(1, 2, 3, 255));
        const SpriteAtlas atlas = SpriteAtlas::fromGrid(sheet, 8, 8);      // "0", "1", "2"

        SpriteAnimation anim(4.0f, true);                                   // 4 fps, loop
        NOVA_CHECK_EQ(static_cast<long long>(anim.frameCount()), 0);
        NOVA_CHECK_EQ(anim.currentFrame(), -1);
        NOVA_CHECK_TRUE(anim.currentRegion().empty());
        NOVA_CHECK_FALSE(anim.currentSprite().valid());
        NOVA_CHECK_FALSE(anim.isPlaying());
        NOVA_CHECK_FALSE(anim.finished());
        NOVA_CHECK_NEAR(anim.duration(), 0.0f, kEps);
        NOVA_CHECK_FALSE(anim.frame(0).valid());
        NOVA_CHECK_FALSE(anim.frame(99).valid());

        // khaali animation par update -> kuch nahi
        anim.update(0.25f);
        NOVA_CHECK_EQ(anim.currentFrame(), -1);

        NOVA_CHECK_TRUE(anim.addFrame(atlas, "0"));
        NOVA_CHECK_TRUE(anim.addFrame(atlas, "1"));
        NOVA_CHECK_TRUE(anim.addFrame(atlas, "2"));
        NOVA_CHECK_FALSE(anim.addFrame(atlas, "nahi_hai"));                 // invalid region
        NOVA_CHECK_FALSE(anim.addFrame(Sprite()));                          // khaali sprite
        NOVA_CHECK_EQ(static_cast<long long>(anim.frameCount()), 3);
        NOVA_CHECK_NEAR(anim.fps(), 4.0f, kEps);
        NOVA_CHECK_TRUE(anim.loop());
        NOVA_CHECK_NEAR(anim.duration(), 0.75f, kEps);                      // 3 frames / 4 fps

        // play se pehle update kuch nahi karta
        anim.update(0.25f);
        NOVA_CHECK_EQ(anim.currentFrame(), 0);
        NOVA_CHECK_NEAR(anim.elapsed(), 0.0f, kEps);

        anim.play();
        NOVA_CHECK_TRUE(anim.isPlaying());
        NOVA_CHECK_EQ(anim.currentFrame(), 0);
        NOVA_CHECK_TRUE(anim.currentRegion() == SpriteRect(0, 0, 8, 8));
        NOVA_CHECK_TRUE(anim.currentSprite().source() == SpriteRect(0, 0, 8, 8));

        anim.update(0.25f);
        NOVA_CHECK_EQ(anim.currentFrame(), 1);
        NOVA_CHECK_TRUE(anim.currentRegion() == SpriteRect(8, 0, 8, 8));

        anim.update(0.25f);
        NOVA_CHECK_EQ(anim.currentFrame(), 2);
        NOVA_CHECK_TRUE(anim.currentRegion() == SpriteRect(16, 0, 8, 8));

        // loop: teesre frame ke baad phir pehla
        anim.update(0.25f);
        NOVA_CHECK_EQ(anim.currentFrame(), 0);
        NOVA_CHECK_FALSE(anim.finished());
        NOVA_CHECK_TRUE(anim.isPlaying());
        NOVA_CHECK_NEAR(anim.elapsed(), 0.0f, kEps);

        // dt <= 0 / NaN -> kuch nahi
        anim.update(0.0f);
        anim.update(-1.0f);
        NOVA_CHECK_EQ(anim.currentFrame(), 0);
        NOVA_CHECK_NEAR(anim.elapsed(), 0.0f, kEps);

        // stop() ke baad update nahi chalta
        anim.update(0.25f);
        NOVA_CHECK_EQ(anim.currentFrame(), 1);
        anim.stop();
        NOVA_CHECK_FALSE(anim.isPlaying());
        anim.update(0.25f);
        NOVA_CHECK_EQ(anim.currentFrame(), 1);

        // restart() -> shuru se
        anim.restart();
        NOVA_CHECK_TRUE(anim.isPlaying());
        NOVA_CHECK_EQ(anim.currentFrame(), 0);
        NOVA_CHECK_NEAR(anim.elapsed(), 0.0f, kEps);

        // ---- loop = false ----
        SpriteAnimation once(4.0f, false);
        once.addFrame(atlas, "0");
        once.addFrame(atlas, "1");
        once.addFrame(atlas, "2");
        NOVA_CHECK_FALSE(once.loop());
        once.play();
        once.update(0.25f);
        NOVA_CHECK_EQ(once.currentFrame(), 1);
        NOVA_CHECK_FALSE(once.finished());
        once.update(0.25f);
        NOVA_CHECK_EQ(once.currentFrame(), 2);
        NOVA_CHECK_FALSE(once.finished());
        once.update(0.25f);
        NOVA_CHECK_TRUE(once.finished());
        NOVA_CHECK_FALSE(once.isPlaying());
        NOVA_CHECK_EQ(once.currentFrame(), 2);                             // aakhri frame par ruka
        NOVA_CHECK_NEAR(once.elapsed(), 0.75f, kEps);

        // khatam hone ke baad update kuch nahi badalta
        once.update(0.5f);
        NOVA_CHECK_EQ(once.currentFrame(), 2);
        NOVA_CHECK_NEAR(once.elapsed(), 0.75f, kEps);

        // play() phir se -> shuru se
        once.play();
        NOVA_CHECK_TRUE(once.isPlaying());
        NOVA_CHECK_FALSE(once.finished());
        NOVA_CHECK_EQ(once.currentFrame(), 0);
        NOVA_CHECK_NEAR(once.elapsed(), 0.0f, kEps);

        // ek hi update me kai frames (bada dt) -> aakhri frame
        once.update(10.0f);
        NOVA_CHECK_EQ(once.currentFrame(), 2);
        NOVA_CHECK_TRUE(once.finished());

        // fps = 0 -> static, pehla frame
        SpriteAnimation still(0.0f, true);
        still.addFrame(atlas, "2");
        still.play();
        still.update(1.0f);
        NOVA_CHECK_EQ(still.currentFrame(), 0);
        NOVA_CHECK_NEAR(still.duration(), 0.0f, kEps);
        NOVA_CHECK_NEAR(still.fps(), 0.0f, kEps);

        // fps setter
        SpriteAnimation setter;
        setter.addFrame(atlas, "0");
        setter.addFrame(atlas, "1");
        setter.setFps(2.0f);
        NOVA_CHECK_NEAR(setter.fps(), 2.0f, kEps);
        NOVA_CHECK_NEAR(setter.duration(), 1.0f, kEps);
        setter.setFps(-3.0f);
        NOVA_CHECK_NEAR(setter.fps(), 0.0f, kEps);

        // addFrame(Sprite) seedha
        SpriteAnimation direct(8.0f, true);
        NOVA_CHECK_TRUE(direct.addFrame(atlas.sprite("1")));
        NOVA_CHECK_EQ(static_cast<long long>(direct.frameCount()), 1);
        NOVA_CHECK_TRUE(direct.frame(0).source() == SpriteRect(8, 0, 8, 8));

        // clearFrames
        direct.clearFrames();
        NOVA_CHECK_EQ(static_cast<long long>(direct.frameCount()), 0);
        NOVA_CHECK_EQ(direct.currentFrame(), -1);
        NOVA_CHECK_FALSE(direct.isPlaying());

        // draw: animation ka current sprite canvas par
        Canvas canvas(24, 8);
        SpriteAnimation drawn(4.0f, true);
        drawn.addFrame(atlas, "0");
        drawn.addFrame(atlas, "1");
        drawn.restart();
        drawn.update(0.25f);
        NOVA_CHECK_EQ(drawn.currentFrame(), 1);
        NOVA_CHECK_TRUE(canvas.blit(drawn.currentSprite(), 0, 0));
        NOVA_CHECK_TRUE(canvas.pixel(0, 0) == Rgba(1, 2, 3, 255));
        NOVA_CHECK_EQ(countOpaque(canvas.image()), 64);
    }

NOVA_TEST_END()
