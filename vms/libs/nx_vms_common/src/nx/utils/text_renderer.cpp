// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "text_renderer.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtGui/QFontMetrics>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtGui/QPainter>

#include <nx/build_info.h>
#include <nx/utils/log/log.h>

#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)

    #include <ft2build.h>
    #include FT_FREETYPE_H

namespace nx::utils {

class FreetypeTextRenderer: public AbstractTextRenderer
{
public:
    FreetypeTextRenderer()
    {
        m_initialized = FT_Init_FreeType(&m_ft) == 0;
        if (!m_initialized)
            NX_WARNING(NX_SCOPE_TAG, "Could not initialize FreeType library.");
    }

    virtual ~FreetypeTextRenderer() override
    {
        if (m_initialized)
            FT_Done_FreeType(m_ft);
    }

    // The top of the tallest glyph is at rect.top(), all glyphs share one baseline.
    virtual void drawText(QImage& image, const QRect& rect, const QString& text) override
    {
        const FacePtr face = loadFace();
        if (!face)
            return;

        unsigned char* rgbaBuffer = image.bits();
        int penX = rect.left() * 64; //< Fixed point format, low 6 bits are subpixels.
        const int baseline = rect.top() + measure(face.get(), text).ascent / 64;

        for (const auto& ch: text)
        {
            if (FT_Load_Char(face.get(), ch.unicode(), FT_LOAD_RENDER))
            {
                NX_WARNING(NX_SCOPE_TAG, "Failed to load Glyph for character: %1", ch);
                continue;
            }

            const FT_GlyphSlot glyph = face->glyph;
            const int x = penX / 64 + glyph->bitmap_left;
            const int y = baseline - glyph->bitmap_top;
            blendGlyphToBuffer(rgbaBuffer,
                image.width(),
                image.height(),
                &glyph->bitmap,
                x,
                y,
                rect.left() + rect.width() - x,
                rect.top() + rect.height() - y,
                color.red(),
                color.green(),
                color.blue());
            penX += glyph->advance.x;
        }
    }

    virtual QSize textSize(const QString& text) override
    {
        const FacePtr face = loadFace();
        if (!face)
            return QSize();

        const Extents extents = measure(face.get(), text);
        return QSize(extents.width / 64, (extents.ascent + extents.descent) / 64);
    }

private:
    using FacePtr = std::unique_ptr<FT_FaceRec, decltype(&FT_Done_Face)>;

    // In 26.6 fixed point, hinted to whole pixels.
    struct Extents
    {
        int width = 0;
        int ascent = 0;
        int descent = 0;
    };

    FacePtr loadFace() const
    {
        FT_Face face = nullptr;
        if (!m_initialized || FT_New_Face(m_ft, fontPath().toUtf8().data(), 0, &face))
        {
            NX_WARNING(NX_SCOPE_TAG, "Could not load font face.");
            return FacePtr(nullptr, &FT_Done_Face);
        }
        FT_Set_Pixel_Sizes(face, 0, fontPixelSize);
        return FacePtr(face, &FT_Done_Face);
    }

    static Extents measure(FT_Face face, const QString& text)
    {
        Extents result;
        for (const auto& ch: text)
        {
            if (FT_Load_Char(face, ch.unicode(), FT_LOAD_DEFAULT))
                continue;

            const FT_Glyph_Metrics& metrics = face->glyph->metrics;
            result.width += face->glyph->advance.x;
            result.ascent = std::max(result.ascent, (int) metrics.horiBearingY);
            result.descent =
                std::max(result.descent, (int) (metrics.height - metrics.horiBearingY));
        }
        return result;
    }

    QString fontPath() const
    {
        const QDir appDir(QCoreApplication::applicationDirPath());

        const QString fontDir = nx::build_info::isMacOsX()
            ? appDir.absoluteFilePath("../Resources/fonts")
            : appDir.absoluteFilePath("fonts");

        return nx::format("%1/%2.ttf", fontDir, fontFamily);
    }

    void blendGlyphToBuffer(
        unsigned char* buffer,
        int bufferWidth, int bufferHeight,
        FT_Bitmap* bitmap,
        int xOffset, int yOffset,
        int maxX, int maxY,
        unsigned char r, unsigned char g, unsigned char b)
    {
        // Loop over each pixel of the glyph bitmap.
        for (int row = 0; row < std::min((int) bitmap->rows, maxY); ++row)
        {
            for (int col = 0; col < std::min((int) bitmap->width, maxX); ++col)
            {
                const int bufferX = xOffset + col;
                const int bufferY = yOffset + row;
                if (bufferX < 0 || bufferX >= bufferWidth || bufferY < 0 || bufferY >= bufferHeight)
                    continue;

                // Get the alpha value from the glyph's bitmap (0-255).
                const uint8_t glyphAlpha = bitmap->buffer[row * bitmap->pitch + col];
                if (glyphAlpha == 0)
                    continue;

                // Calculate buffer index (RGBA: 4 bytes per pixel).
                const int bufferIndex = (bufferY * bufferWidth + bufferX) * 4;

                // Blend the glyph pixel with the background using simple alpha blending.
                // Here, the background is assumed to be black and fully transparent.
                const float alpha = glyphAlpha / 255.0f;
                buffer[bufferIndex + 0] = uint8_t(r * alpha);
                buffer[bufferIndex + 1] = uint8_t(g * alpha);
                buffer[bufferIndex + 2] = uint8_t(b * alpha);
                // Set alpha channel to glyph's alpha.
                buffer[bufferIndex + 3] = glyphAlpha;
            }
        }
    }

private:
    FT_Library m_ft;
    bool m_initialized = false;
};

} // namespace nx::utils

#endif // !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)

namespace nx::utils {

class QtTextRenderer: public AbstractTextRenderer
{
public:
    virtual void drawText(QImage& image, const QRect& rect, const QString& text) override
    {
        QFont font(fontFamily);
        font.setPixelSize(fontPixelSize);

        QPainter painter(&image);
        painter.setFont(font);
        painter.setPen(color);

        painter.drawText(rect, /*flags*/ 0, text);
    }

    virtual QSize textSize(const QString& text) override
    {
        QFont font(fontFamily);
        font.setPixelSize(fontPixelSize);
        return QFontMetrics(font).boundingRect(text).size();
    }
};

std::unique_ptr<AbstractTextRenderer> TextRendererFactory::create()
{
    std::unique_ptr<AbstractTextRenderer> renderer;

    // Rendering via freeType could has issue with unicode characters due to
    // lack of symbols in the font. So, try Qt renderer first if accessible.
    if (qobject_cast<QGuiApplication*>(qApp))
        renderer = std::make_unique<QtTextRenderer>();

    #if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
        if (!renderer)
            renderer = std::make_unique<FreetypeTextRenderer>();
    #endif

    return renderer;
}

} // nx::utils
