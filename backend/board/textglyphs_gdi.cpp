// Windows side of textglyphs.h: GDI fast path for BMP glyphs in the preferred
// interface fonts, with DirectWrite UTF-32 + system font fallback for
// supplementary-plane (> U+FFFF) and remaining codepoints.

#include "backend/board/textglyphs.h"

#include "algorithm/core/containers.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <dwrite_2.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace AnimeCore {

namespace {

constexpr const wchar_t *kFontFamilies[] = {
    L"Segoe UI",
    L"Microsoft YaHei UI",
    L"Yu Gothic UI",
};
constexpr int kFontFamilyCount = static_cast<int>(sizeof(kFontFamilies) / sizeof(kFontFamilies[0]));

// Monochrome-capable system fonts checked if DirectWrite maps a non-whitespace
// character to a color font (e.g. COLRv1) whose monochrome glyf outline is empty.
constexpr const wchar_t *kMonochromeFallbackFamilies[] = {
    L"Segoe UI Symbol",
    L"Segoe UI Emoji",
    L"SimSun-ExtB",
    L"MingLiU-ExtB",
};

struct FontSet {
    HFONT fonts[kFontFamilyCount] = {};
    TextMetrics metrics;
};

bool isValidUnicodeScalar(std::uint32_t codepoint) noexcept
{
    return codepoint <= 0x10FFFFu && !(codepoint >= 0xD800u && codepoint <= 0xDFFFu);
}

bool isWhitespaceCodepoint(std::uint32_t codepoint) noexcept
{
    if (codepoint == 0x0020u || codepoint == 0x00A0u || codepoint == 0x1680u
        || codepoint == 0x202Fu || codepoint == 0x205Fu || codepoint == 0x3000u) {
        return true;
    }
    return codepoint >= 0x2000u && codepoint <= 0x200Au;
}

UINT32 encodeUtf16(std::uint32_t codepoint, WCHAR out[2]) noexcept
{
    if (codepoint <= 0xFFFFu) {
        out[0] = static_cast<WCHAR>(codepoint);
        return 1;
    }
    const std::uint32_t v = codepoint - 0x10000u;
    out[0] = static_cast<WCHAR>(0xD800u + (v >> 10));
    out[1] = static_cast<WCHAR>(0xDC00u + (v & 0x3FFu));
    return 2;
}

double fxToDouble(const FIXED &f) noexcept
{
    return static_cast<double>(f.value) + static_cast<double>(f.fract) / 65536.0;
}

PointF fxPoint(const POINTFX &p) noexcept
{
    return PointF(fxToDouble(p.x), -fxToDouble(p.y));
}

MAT2 identityMat2() noexcept
{
    MAT2 mat{};
    mat.eM11.value = 1;
    mat.eM22.value = 1;
    return mat;
}

Path parseGlyphOutline(const std::uint8_t *data, DWORD totalBytes)
{
    Path path;
    path.setFillRule(WindingFill);

    DWORD polyOffset = 0;
    while (polyOffset + sizeof(TTPOLYGONHEADER) <= totalBytes) {
        const auto *header = reinterpret_cast<const TTPOLYGONHEADER *>(data + polyOffset);
        if (header->cb < sizeof(TTPOLYGONHEADER) || polyOffset + header->cb > totalBytes) {
            break;
        }

        path.moveTo(fxPoint(header->pfxStart));

        DWORD curveOffset = sizeof(TTPOLYGONHEADER);
        while (curveOffset + offsetof(TTPOLYCURVE, apfx) <= header->cb) {
            const auto *curve = reinterpret_cast<const TTPOLYCURVE *>(
                data + polyOffset + curveOffset);
            const DWORD curveBytes = static_cast<DWORD>(
                offsetof(TTPOLYCURVE, apfx) + sizeof(POINTFX) * curve->cpfx);
            if (curve->cpfx == 0 || curveOffset + curveBytes > header->cb) {
                break;
            }

            if (curve->wType == TT_PRIM_LINE) {
                for (WORD i = 0; i < curve->cpfx; ++i) {
                    path.lineTo(fxPoint(curve->apfx[i]));
                }
            } else if (curve->wType == TT_PRIM_QSPLINE) {
                if (curve->cpfx == 1) {
                    path.lineTo(fxPoint(curve->apfx[0]));
                } else {
                    for (WORD i = 0; i + 1 < curve->cpfx; ++i) {
                        const PointF ctrl = fxPoint(curve->apfx[i]);
                        const PointF next = fxPoint(curve->apfx[i + 1]);
                        const PointF endPt = (i + 2 < curve->cpfx)
                                                 ? PointF(0.5 * (ctrl.x() + next.x()),
                                                          0.5 * (ctrl.y() + next.y()))
                                                 : next;
                        path.quadTo(ctrl, endPt);
                    }
                }
            } else if (curve->wType == TT_PRIM_CSPLINE) {
                for (WORD i = 0; i + 2 < curve->cpfx; i += 3) {
                    path.cubicTo(fxPoint(curve->apfx[i]),
                                 fxPoint(curve->apfx[i + 1]),
                                 fxPoint(curve->apfx[i + 2]));
                }
            }

            curveOffset += curveBytes;
        }

        path.closeSubpath();
        polyOffset += header->cb;
    }

    return path;
}

// One memory device context and the interface fonts at each size asked for.
class GdiFonts
{
public:
    static GdiFonts &instance()
    {
        static GdiFonts fonts;
        return fonts;
    }

    const FontSet &fontSetForSize(int px)
    {
        auto it = m_fonts.constFind(px);
        if (it != m_fonts.constEnd()) {
            return *it;
        }

        ensureDc();
        FontSet set;
        for (int i = 0; i < kFontFamilyCount; ++i) {
            set.fonts[i] = CreateFontW(-px,
                                       0,
                                       0,
                                       0,
                                       FW_NORMAL,
                                       FALSE,
                                       FALSE,
                                       FALSE,
                                       DEFAULT_CHARSET,
                                       OUT_TT_ONLY_PRECIS,
                                       CLIP_DEFAULT_PRECIS,
                                       DEFAULT_QUALITY,
                                       DEFAULT_PITCH | FF_DONTCARE,
                                       kFontFamilies[i]);
        }

        if (m_dc && set.fonts[0]) {
            SelectObject(m_dc, set.fonts[0]);
            TEXTMETRICW tm{};
            if (GetTextMetricsW(m_dc, &tm)) {
                set.metrics.ascent = static_cast<double>(tm.tmAscent);
                set.metrics.descent = static_cast<double>(tm.tmDescent);
                set.metrics.height = static_cast<double>(tm.tmHeight);
            }
        }

        m_fonts.insert(px, set);
        return *m_fonts.constFind(px);
    }

    HDC dc() const noexcept { return m_dc; }

private:
    GdiFonts() = default;

    ~GdiFonts()
    {
        if (m_dc && m_origFont) {
            SelectObject(m_dc, m_origFont);
        }
        for (auto it = m_fonts.cbegin(); it != m_fonts.cend(); ++it) {
            for (int i = 0; i < kFontFamilyCount; ++i) {
                if (it->fonts[i]) {
                    DeleteObject(it->fonts[i]);
                }
            }
        }
        if (m_dc) {
            DeleteDC(m_dc);
        }
    }

    void ensureDc()
    {
        if (!m_dc) {
            m_dc = CreateCompatibleDC(nullptr);
            if (m_dc) {
                m_origFont = GetCurrentObject(m_dc, OBJ_FONT);
            }
        }
    }

    HDC m_dc = nullptr;
    HGDIOBJ m_origFont = nullptr;
    Hash<int, FontSet> m_fonts;
};

// Stack-allocated geometry sink for IDWriteFontFace::GetGlyphRunOutline.
// DirectWrite already emits y-down coordinates with baseline pen at (0, 0).
class PathGeometrySink final : public IDWriteGeometrySink
{
public:
    Path path;

    PathGeometrySink()
    {
        path.setFillRule(WindingFill);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
    {
        if (!ppvObject) {
            return E_POINTER;
        }
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ID2D1SimplifiedGeometrySink)) {
            *ppvObject = static_cast<IDWriteGeometrySink *>(this);
            return S_OK;
        }
        *ppvObject = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }

    void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE fillMode) override
    {
        path.setFillRule(fillMode == D2D1_FILL_MODE_ALTERNATE ? OddEvenFill : WindingFill);
    }

    void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT) override {}

    void STDMETHODCALLTYPE BeginFigure(D2D1_POINT_2F startPoint, D2D1_FIGURE_BEGIN) override
    {
        path.moveTo(static_cast<double>(startPoint.x), static_cast<double>(startPoint.y));
    }

    void STDMETHODCALLTYPE AddLines(const D2D1_POINT_2F *points, UINT pointsCount) override
    {
        if (!points) {
            return;
        }
        for (UINT i = 0; i < pointsCount; ++i) {
            path.lineTo(static_cast<double>(points[i].x), static_cast<double>(points[i].y));
        }
    }

    void STDMETHODCALLTYPE AddBeziers(const D2D1_BEZIER_SEGMENT *beziers, UINT beziersCount) override
    {
        if (!beziers) {
            return;
        }
        for (UINT i = 0; i < beziersCount; ++i) {
            path.cubicTo(static_cast<double>(beziers[i].point1.x),
                         static_cast<double>(beziers[i].point1.y),
                         static_cast<double>(beziers[i].point2.x),
                         static_cast<double>(beziers[i].point2.y),
                         static_cast<double>(beziers[i].point3.x),
                         static_cast<double>(beziers[i].point3.y));
        }
    }

    void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END figureEnd) override
    {
        if (figureEnd == D2D1_FIGURE_END_CLOSED) {
            path.closeSubpath();
        }
    }

    HRESULT STDMETHODCALLTYPE Close() override { return S_OK; }
};

// Stack-allocated single-codepoint text analysis source for IDWriteFontFallback.
class SingleCodepointTextSource final : public IDWriteTextAnalysisSource
{
public:
    SingleCodepointTextSource(const WCHAR *text, UINT32 length, const WCHAR *locale) noexcept
        : m_text(text)
        , m_length(length)
        , m_locale(locale)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
    {
        if (!ppvObject) {
            return E_POINTER;
        }
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteTextAnalysisSource)) {
            *ppvObject = static_cast<IDWriteTextAnalysisSource *>(this);
            return S_OK;
        }
        *ppvObject = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }

    HRESULT STDMETHODCALLTYPE GetTextAtPosition(UINT32 position,
                                                const WCHAR **text,
                                                UINT32 *textLength) override
    {
        if (!text || !textLength) {
            return E_INVALIDARG;
        }
        if (position >= m_length) {
            *text = nullptr;
            *textLength = 0;
        } else {
            *text = m_text + position;
            *textLength = m_length - position;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetTextBeforePosition(UINT32 position,
                                                    const WCHAR **text,
                                                    UINT32 *textLength) override
    {
        if (!text || !textLength) {
            return E_INVALIDARG;
        }
        if (position == 0 || position > m_length) {
            *text = nullptr;
            *textLength = 0;
        } else {
            *text = m_text;
            *textLength = position;
        }
        return S_OK;
    }

    DWRITE_READING_DIRECTION STDMETHODCALLTYPE GetParagraphReadingDirection() override
    {
        return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT;
    }

    HRESULT STDMETHODCALLTYPE GetLocaleName(UINT32 position,
                                            UINT32 *textLength,
                                            const WCHAR **localeName) override
    {
        if (!textLength || !localeName) {
            return E_INVALIDARG;
        }
        *textLength = (position < m_length) ? (m_length - position) : 0;
        *localeName = m_locale;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetNumberSubstitution(UINT32 position,
                                                    UINT32 *textLength,
                                                    IDWriteNumberSubstitution **numberSubstitution) override
    {
        if (!textLength || !numberSubstitution) {
            return E_INVALIDARG;
        }
        *textLength = (position < m_length) ? (m_length - position) : 0;
        *numberSubstitution = nullptr;
        return S_OK;
    }

private:
    const WCHAR *m_text = nullptr;
    UINT32 m_length = 0;
    const WCHAR *m_locale = L"";
};

class DirectWriteFonts
{
public:
    static DirectWriteFonts &instance()
    {
        static DirectWriteFonts dwrite;
        return dwrite;
    }

    bool glyph(int pixelSize, std::uint32_t codepoint, TextGlyphs::Glyph *out)
    {
        ensureInitialized();
        if (!m_factory || !out) {
            return false;
        }

        const UINT32 cp = static_cast<UINT32>(codepoint);
        const FLOAT baseEmSize = static_cast<FLOAT>(pixelSize);

        // 1. Check the preferred interface fonts first with full 32-bit UTF-32 codepoints.
        for (int i = 0; i < kFontFamilyCount; ++i) {
            IDWriteFontFace *face = m_interfaceFaces[i];
            if (!face) {
                continue;
            }
            UINT16 glyphIndex = 0;
            if (SUCCEEDED(face->GetGlyphIndices(&cp, 1, &glyphIndex)) && glyphIndex != 0) {
                TextGlyphs::Glyph candidate;
                if (extractFromFace(face, glyphIndex, baseEmSize, &candidate)) {
                    if (!candidate.outline.isEmpty() || isWhitespaceCodepoint(codepoint)) {
                        *out = std::move(candidate);
                        return true;
                    }
                    if (tryMonochromeFallback(baseEmSize, codepoint, out)) {
                        return true;
                    }
                    *out = std::move(candidate);
                    return true;
                }
            }
        }

        // 2. Ask DirectWrite's system font fallback (handles Emoji, CJK Ext B, etc.).
        if (m_fallback) {
            WCHAR utf16[2] = {};
            const UINT32 utf16Len = encodeUtf16(codepoint, utf16);
            SingleCodepointTextSource source(utf16, utf16Len, L"zh-CN");

            UINT32 mappedLength = 0;
            IDWriteFont *mappedFont = nullptr;
            FLOAT scale = 1.0f;
            const HRESULT mapHr = m_fallback->MapCharacters(
                &source,
                0,
                utf16Len,
                m_collection,
                L"Segoe UI",
                DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,
                &mappedLength,
                &mappedFont,
                &scale);

            if (SUCCEEDED(mapHr) && mappedFont) {
                IDWriteFontFace *mappedFace = nullptr;
                const HRESULT faceHr = mappedFont->CreateFontFace(&mappedFace);
                mappedFont->Release();

                if (SUCCEEDED(faceHr) && mappedFace) {
                    UINT16 glyphIndex = 0;
                    const HRESULT giHr = mappedFace->GetGlyphIndices(&cp, 1, &glyphIndex);
                    const FLOAT effectiveScale = (scale > 0.0f && std::isfinite(scale)) ? scale : 1.0f;
                    const FLOAT effectiveEmSize = baseEmSize * effectiveScale;

                    TextGlyphs::Glyph candidate;
                    const bool extracted = SUCCEEDED(giHr) && glyphIndex != 0
                                           && extractFromFace(mappedFace, glyphIndex, effectiveEmSize, &candidate);
                    mappedFace->Release();

                    if (extracted) {
                        if (!candidate.outline.isEmpty() || isWhitespaceCodepoint(codepoint)) {
                            *out = std::move(candidate);
                            return true;
                        }
                        if (tryMonochromeFallback(effectiveEmSize, codepoint, out)) {
                            return true;
                        }
                        *out = std::move(candidate);
                        return true;
                    }
                }
            }
        }

        // 3. Direct fallback check across explicit monochrome-capable system families.
        return tryMonochromeFallback(baseEmSize, codepoint, out);
    }

private:
    DirectWriteFonts() = default;

    ~DirectWriteFonts()
    {
        for (auto &entry : m_namedFaces) {
            if (entry.second) {
                entry.second->Release();
            }
        }
        m_namedFaces.clear();

        for (int i = 0; i < kFontFamilyCount; ++i) {
            if (m_interfaceFaces[i]) {
                m_interfaceFaces[i]->Release();
                m_interfaceFaces[i] = nullptr;
            }
        }
        if (m_fallback) {
            m_fallback->Release();
            m_fallback = nullptr;
        }
        if (m_collection) {
            m_collection->Release();
            m_collection = nullptr;
        }
        if (m_factory2) {
            m_factory2->Release();
            m_factory2 = nullptr;
        }
        if (m_factory) {
            m_factory->Release();
            m_factory = nullptr;
        }
    }

    void ensureInitialized()
    {
        if (m_initialized) {
            return;
        }
        m_initialized = true;

        IUnknown *unknownFactory = nullptr;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                       __uuidof(IDWriteFactory),
                                       &unknownFactory))
            || !unknownFactory) {
            return;
        }
        m_factory = static_cast<IDWriteFactory *>(unknownFactory);

        if (FAILED(m_factory->GetSystemFontCollection(&m_collection, FALSE))) {
            m_collection = nullptr;
        }

        if (SUCCEEDED(m_factory->QueryInterface(__uuidof(IDWriteFactory2),
                                                reinterpret_cast<void **>(&m_factory2)))
            && m_factory2) {
            if (FAILED(m_factory2->GetSystemFontFallback(&m_fallback))) {
                m_fallback = nullptr;
            }
        }

        if (m_collection) {
            for (int i = 0; i < kFontFamilyCount; ++i) {
                m_interfaceFaces[i] = createFaceByFamily(kFontFamilies[i]);
            }
        }
    }

    IDWriteFontFace *createFaceByFamily(const wchar_t *familyName)
    {
        if (!m_collection || !familyName) {
            return nullptr;
        }
        UINT32 familyIndex = 0;
        BOOL exists = FALSE;
        if (FAILED(m_collection->FindFamilyName(familyName, &familyIndex, &exists)) || !exists) {
            return nullptr;
        }
        IDWriteFontFamily *family = nullptr;
        if (FAILED(m_collection->GetFontFamily(familyIndex, &family)) || !family) {
            return nullptr;
        }
        IDWriteFont *font = nullptr;
        const HRESULT fontHr = family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL,
                                                            DWRITE_FONT_STRETCH_NORMAL,
                                                            DWRITE_FONT_STYLE_NORMAL,
                                                            &font);
        family->Release();
        if (FAILED(fontHr) || !font) {
            return nullptr;
        }
        IDWriteFontFace *face = nullptr;
        const HRESULT faceHr = font->CreateFontFace(&face);
        font->Release();
        return SUCCEEDED(faceHr) ? face : nullptr;
    }

    IDWriteFontFace *cachedFaceByFamily(const wchar_t *familyName)
    {
        const std::wstring key(familyName);
        auto it = m_namedFaces.find(key);
        if (it != m_namedFaces.end()) {
            return it->second;
        }
        IDWriteFontFace *face = createFaceByFamily(familyName);
        m_namedFaces.emplace(key, face);
        return face;
    }

    static bool extractFromFace(IDWriteFontFace *face,
                                UINT16 glyphIndex,
                                FLOAT effectiveEmSize,
                                TextGlyphs::Glyph *out)
    {
        DWRITE_FONT_METRICS fontMetrics{};
        face->GetMetrics(&fontMetrics);
        if (fontMetrics.designUnitsPerEm == 0) {
            return false;
        }

        DWRITE_GLYPH_METRICS gm{};
        if (FAILED(face->GetDesignGlyphMetrics(&glyphIndex, 1, &gm, FALSE))) {
            return false;
        }

        PathGeometrySink sink;
        if (FAILED(face->GetGlyphRunOutline(effectiveEmSize,
                                            &glyphIndex,
                                            nullptr,
                                            nullptr,
                                            1,
                                            FALSE,
                                            FALSE,
                                            &sink))) {
            return false;
        }

        out->advance = std::round(static_cast<double>(gm.advanceWidth) * static_cast<double>(effectiveEmSize)
                                  / static_cast<double>(fontMetrics.designUnitsPerEm));
        out->outline = std::move(sink.path);
        return true;
    }

    bool tryMonochromeFallback(FLOAT emSize, std::uint32_t codepoint, TextGlyphs::Glyph *out)
    {
        if (!m_collection) {
            return false;
        }
        const UINT32 cp = static_cast<UINT32>(codepoint);
        for (const wchar_t *family : kMonochromeFallbackFamilies) {
            IDWriteFontFace *face = cachedFaceByFamily(family);
            if (!face) {
                continue;
            }
            UINT16 glyphIndex = 0;
            if (FAILED(face->GetGlyphIndices(&cp, 1, &glyphIndex)) || glyphIndex == 0) {
                continue;
            }
            TextGlyphs::Glyph candidate;
            if (extractFromFace(face, glyphIndex, emSize, &candidate)
                && (!candidate.outline.isEmpty() || isWhitespaceCodepoint(codepoint))) {
                *out = std::move(candidate);
                return true;
            }
        }
        return false;
    }

    bool m_initialized = false;
    IDWriteFactory *m_factory = nullptr;
    IDWriteFactory2 *m_factory2 = nullptr;
    IDWriteFontCollection *m_collection = nullptr;
    IDWriteFontFallback *m_fallback = nullptr;
    IDWriteFontFace *m_interfaceFaces[kFontFamilyCount] = {};
    std::unordered_map<std::wstring, IDWriteFontFace *> m_namedFaces;
};

// Locate a BMP character in the preferred GDI interface fonts.
bool findGdiBmpGlyph(HDC dc,
                     const FontSet &set,
                     std::uint32_t codepoint,
                     HFONT *outFont,
                     WORD *outGlyphIndex)
{
    if (codepoint > 0xFFFFu) {
        return false;
    }
    const wchar_t wch = static_cast<wchar_t>(codepoint);
    for (int i = 0; i < kFontFamilyCount; ++i) {
        if (!set.fonts[i]) {
            continue;
        }
        SelectObject(dc, set.fonts[i]);
        WORD glyphIndex = 0xFFFF;
        const DWORD res = GetGlyphIndicesW(dc, &wch, 1, &glyphIndex, GGI_MARK_NONEXISTING_GLYPHS);
        if (res != GDI_ERROR && glyphIndex != 0xFFFF && glyphIndex != 0) {
            *outFont = set.fonts[i];
            *outGlyphIndex = glyphIndex;
            return true;
        }
    }
    return false;
}

bool extractGdiGlyphByIndex(HDC dc, HFONT font, WORD glyphIndex, TextGlyphs::Glyph *out)
{
    if (!dc || !font || !out) {
        return false;
    }
    SelectObject(dc, font);
    GLYPHMETRICS gm{};
    const MAT2 mat = identityMat2();
    const UINT format = GGO_NATIVE | GGO_UNHINTED | GGO_GLYPH_INDEX;
    const DWORD bytes = GetGlyphOutlineW(dc, static_cast<UINT>(glyphIndex), format, &gm, 0, nullptr, &mat);
    if (bytes == GDI_ERROR) {
        return false;
    }

    out->advance = static_cast<double>(gm.gmCellIncX);
    if (bytes > 0) {
        std::vector<std::uint8_t> buffer(bytes);
        if (GetGlyphOutlineW(dc, static_cast<UINT>(glyphIndex), format, &gm, bytes, buffer.data(), &mat)
            != GDI_ERROR) {
            out->outline = parseGlyphOutline(buffer.data(), bytes);
        }
    }
    return true;
}

} // namespace

namespace TextGlyphs {

TextMetrics metrics(int pixelSize)
{
    return GdiFonts::instance().fontSetForSize(pixelSize).metrics;
}

Glyph glyph(int pixelSize, std::uint32_t codepoint)
{
    Glyph built;
    GdiFonts &gdi = GdiFonts::instance();
    const FontSet &set = gdi.fontSetForSize(pixelSize);
    const HDC dc = gdi.dc();
    if (!dc) {
        return built;
    }

    // Invalid Unicode scalars (e.g. unpaired UTF-16 surrogates) must not be
    // passed to GDI character lookup or DirectWrite; draw .notdef directly.
    if (!isValidUnicodeScalar(codepoint)) {
        extractGdiGlyphByIndex(dc, set.fonts[0], 0, &built);
        return built;
    }

    // Fast path: keep GDI extraction intact for BMP characters present in the
    // preferred interface fonts to preserve exact parity with existing metrics
    // and golden baselines.
    HFONT gdiFont = nullptr;
    WORD gdiGlyphIndex = 0;
    if (findGdiBmpGlyph(dc, set, codepoint, &gdiFont, &gdiGlyphIndex)) {
        if (extractGdiGlyphByIndex(dc, gdiFont, gdiGlyphIndex, &built)) {
            return built;
        }
    }

    // Supplementary-plane (> U+FFFF) and BMP characters absent from the three
    // base GDI fonts go through DirectWrite UTF-32 + system font fallback.
    if (DirectWriteFonts::instance().glyph(pixelSize, codepoint, &built)) {
        return built;
    }

    // Final fallback: primary font's .notdef box via glyph index 0.
    extractGdiGlyphByIndex(dc, set.fonts[0], 0, &built);
    return built;
}

} // namespace TextGlyphs

} // namespace AnimeCore
