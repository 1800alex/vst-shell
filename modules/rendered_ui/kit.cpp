namespace rui
{

namespace
{
    float toLinear (float s) noexcept { return s <= 0.04045f ? s / 12.92f : std::pow ((s + 0.055f) / 1.055f, 2.4f); }
    float toSrgb (float l) noexcept   { return l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow (l, 1.0f / 2.4f) - 0.055f; }

    struct Tables
    {
        static constexpr int steps = 4096;
        std::array<float, 256> linear {};
        std::array<juce::uint8, steps + 1> srgb {};      // indexed by the square root: enough steps in the shadows
        Tables()
        {
            for (int i = 0; i < 256; ++i) linear[(size_t) i] = toLinear ((float) i / 255.0f);
            for (int i = 0; i <= steps; ++i)
            {
                const float r = (float) i / steps;
                srgb[(size_t) i] = (juce::uint8) juce::roundToInt (255.0f * juce::jlimit (0.0f, 1.0f, toSrgb (r * r)));
            }
        }
        juce::uint8 encode (float l) const noexcept
        {
            return srgb[(size_t) (std::sqrt (juce::jlimit (0.0f, 1.0f, l)) * steps + 0.5f)];
        }
    };
    const Tables& tables() { static const Tables t; return t; }

    bool readLayer (const Kit::Source& source, const juce::var& info, Layer& out)
    {
        out.width = info["width"]; out.height = info["height"]; out.frames = info["frames"]; out.cols = info["cols"];
        if (out.width <= 0 || out.height <= 0 || out.frames <= 0 || out.cols <= 0) return false;

        const auto bytes = source (info["file"].toString());
        auto image = bytes.isEmpty() ? juce::Image() : juce::ImageFileFormat::loadFrom (bytes.getData(), bytes.getSize());
        const int rows = (out.frames + out.cols - 1) / out.cols;
        if (! image.isValid() || image.getWidth() < out.cols * out.width || image.getHeight() < rows * out.height) return false;
        image = juce::SoftwareImageType().convert (image);

        if (info["kind"].toString() != "light")
        {
            out.sheet = image.convertedToFormat (juce::Image::ARGB);
            return true;
        }

        out.peak = (float) info["peak"];
        const int stride = out.cols * out.width;
        out.light.resize ((size_t) stride * (size_t) (rows * out.height));
        const juce::Image::BitmapData data (image, juce::Image::BitmapData::readOnly);
        const int offset = image.isSingleChannel() ? 0 : 1;             // grey arrives as RGB: any channel will do
        for (int y = 0; y < rows * out.height; ++y)
            for (int x = 0; x < stride; ++x)
                out.light[(size_t) (y * stride + x)] = data.getPixelPointer (x, y)[offset];

        for (int f = 0; f < out.frames; ++f)
        {
            const auto o = out.origin (f);
            int x0 = out.width, y0 = out.height, x1 = 0, y1 = 0;
            for (int y = 0; y < out.height; ++y)
                for (int x = 0; x < out.width; ++x)
                    if (out.light[(size_t) ((o.y + y) * stride + o.x + x)] != 0)
                    {
                        x0 = juce::jmin (x0, x); x1 = juce::jmax (x1, x + 1);
                        y0 = juce::jmin (y0, y); y1 = juce::jmax (y1, y + 1);
                    }
            out.lit.push_back (x1 > x0 ? juce::Rectangle<int>::leftTopRightBottom (x0, y0, x1, y1) : juce::Rectangle<int>());
        }
        return true;
    }
}

//==============================================================================
juce::File Kit::findFolder()
{
    if (const auto asked = juce::SystemStats::getEnvironmentVariable ("RENDERED_KIT_DIR", {}); juce::File::isAbsolutePath (asked))
        return juce::File (asked);
    return findFolder (juce::File::getSpecialLocation (juce::File::currentExecutableFile));
}

juce::File Kit::findFolder (const juce::File& executable)
{
    // bundles are Contents/<MacOS, x86_64-linux, x86_64-win>/<binary> everywhere
    for (const auto& dir : { executable.getParentDirectory().getSiblingFile ("Resources").getChildFile ("kit"), executable.getSiblingFile ("kit") })
        if (dir.isDirectory())
            return dir;
    return {};
}

Kit::Source Kit::folder (const juce::File& dir)
{
    return [dir] (const juce::String& name)
    {
        juce::MemoryBlock block;
        dir.getChildFile (name).loadFileAsData (block);
        return block;
    };
}

std::shared_ptr<const Item> Kit::get (const juce::String& name)
{
    if (const auto it = items.find (name); it != items.end()) return it->second;

    auto item = std::make_shared<Item>();
    item->name = name;
    item->meta = juce::JSON::parse (source (name + ".json").toString());
    item->type = item->meta["type"].toString();
    item->scale = juce::jmax (0.01f, item->number ("scale", 2.0f));
    bool ok = false;
    if (auto* layers = item->meta["layers"].getDynamicObject())
    {
        ok = layers->hasProperty ("base");
        for (const auto& l : layers->getProperties())
            ok = ok && readLayer (source, l.value, item->layers[l.name.toString()]);
    }
    return items[name] = ok ? item : nullptr;
}

//==============================================================================
Canvas::Canvas (int width, int height)
    : w (width), h (height), base (juce::Image::ARGB, width, height, true, juce::SoftwareImageType()),
      glow ((size_t) (w * h * 3)), amount ((size_t) (w * h))
{
}

void Canvas::drawBase (const Layer& layer, int frame, juce::Point<int> at)
{
    if (! layer.sheet.isValid()) return;
    const auto o = layer.origin (juce::jlimit (0, layer.frames - 1, frame));
    juce::Graphics g (base);
    g.drawImageAt (layer.sheet.getClippedImage ({ o.x, o.y, layer.width, layer.height }), at.x, at.y);
}

void Canvas::addLight (const Layer& layer, int frame, juce::Colour tint, float gain, juce::Point<int> at)
{
    if (gain <= 0.0f || ! layer.isLight()) return;
    frame = juce::jlimit (0, layer.frames - 1, frame);
    const auto part = layer.lit[(size_t) frame].getIntersection (juce::Rectangle<int> (w, h) - at);
    if (part.isEmpty()) return;
    touched = touched.isEmpty() ? part + at : touched.getUnion (part + at);

    const auto o = layer.origin (frame);
    const int stride = layer.cols * layer.width;
    const float unit = gain * layer.peak / (255.0f * 255.0f);
    const auto& lin = tables().linear;
    const float r = lin[tint.getRed()], g = lin[tint.getGreen()], b = lin[tint.getBlue()];
    for (int y = part.getY(); y < part.getBottom(); ++y)
    {
        const auto* src = layer.light.data() + (o.y + y) * stride + o.x + part.getX();
        const size_t start = (size_t) ((y + at.y) * w + part.getX() + at.x);
        float* sum = glow.data() + start * 3;
        float* a = amount.data() + start;
        for (int x = 0; x < part.getWidth(); ++x, ++src, sum += 3, ++a)
        {
            const float v = (float) *src * (float) *src * unit;
            sum[0] += v * r; sum[1] += v * g; sum[2] += v * b; *a += v;
        }
    }
}

juce::Image Canvas::resolve (float adaptation) const
{
    auto out = base.createCopy();
    const auto& t = tables();
    juce::Image::BitmapData data (out, juce::Image::BitmapData::readWrite);
    for (int y = touched.getY(); y < touched.getBottom(); ++y)
        for (int x = touched.getX(); x < touched.getRight(); ++x)
        {
            const size_t i = (size_t) (y * w + x);
            if (amount[i] <= 0.0f) continue;
            auto* p = reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, y));
            const float keep = 1.0f / (1.0f + adaptation * amount[i]);
            float c[] = { t.linear[p->getRed()] * keep + glow[i * 3], t.linear[p->getGreen()] * keep + glow[i * 3 + 1],
                          t.linear[p->getBlue()] * keep + glow[i * 3 + 2] };
            // what one channel can't show spills into the others: a hot core burns towards white
            float over = 0.0f;
            for (float v : c) over += juce::jmax (0.0f, v - 1.0f);
            over *= 0.25f;
            const auto r = t.encode (c[0] + over), g = t.encode (c[1] + over), b = t.encode (c[2] + over);
            p->setARGB (juce::jmax (p->getAlpha(), r, g, b), r, g, b);
        }
    return out;
}

//==============================================================================
juce::Image shrink (const juce::Image& source, int width, int height)
{
    width = juce::jmax (1, width); height = juce::jmax (1, height);
    if (source.getWidth() == width && source.getHeight() == height) return source;
    const auto src = source.convertedToFormat (juce::Image::ARGB);
    juce::Image out (juce::Image::ARGB, width, height, true, juce::SoftwareImageType());
    const juce::Image::BitmapData in (src, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData to (out, juce::Image::BitmapData::writeOnly);

    // weights of the source pixels under each target pixel, one axis at a time; growing falls back to linear
    struct Span { int first = 0; std::vector<float> weights; };
    const auto spans = [] (int from, int into)
    {
        std::vector<Span> all ((size_t) into);
        const double step = (double) from / into, reach = juce::jmax (1.0, step);
        for (int i = 0; i < into; ++i)
        {
            const double centre = (i + 0.5) * step, lo = centre - reach * (step > 1.0 ? 0.5 : 1.0), hi = 2 * centre - lo;
            auto& s = all[(size_t) i];
            s.first = juce::jlimit (0, from - 1, (int) std::floor (step > 1.0 ? lo : lo + 0.5));
            const int last = juce::jlimit (s.first, from - 1, (int) std::ceil (step > 1.0 ? hi : hi - 0.5) - 1);
            float total = 0.0f;
            for (int k = s.first; k <= last; ++k)
            {
                const double weight = step > 1.0 ? juce::jmin (hi, k + 1.0) - juce::jmax (lo, (double) k) : juce::jmax (0.0, 1.0 - std::abs (k + 0.5 - centre));
                s.weights.push_back ((float) juce::jmax (1e-6, weight));
                total += s.weights.back();
            }
            for (auto& v : s.weights) v /= total;
        }
        return all;
    };
    const auto across = spans (src.getWidth(), width), down = spans (src.getHeight(), height);

    std::vector<float> half ((size_t) (width * src.getHeight() * 4));
    for (int y = 0; y < src.getHeight(); ++y)
    {
        const auto* line = in.getLinePointer (y);
        for (int x = 0; x < width; ++x)
        {
            const auto& s = across[(size_t) x];
            float* d = half.data() + (y * width + x) * 4;
            for (size_t k = 0; k < s.weights.size(); ++k)
                for (int c = 0; c < 4; ++c) d[c] += s.weights[k] * (float) line[(s.first + (int) k) * in.pixelStride + c];
        }
    }
    for (int y = 0; y < height; ++y)
    {
        const auto& s = down[(size_t) y];
        for (int x = 0; x < width; ++x)
        {
            float sum[4] {};
            for (size_t k = 0; k < s.weights.size(); ++k)
            {
                const float* d = half.data() + ((s.first + (int) k) * width + x) * 4;
                for (int c = 0; c < 4; ++c) sum[c] += s.weights[k] * d[c];
            }
            auto* p = to.getPixelPointer (x, y);
            for (int c = 0; c < 4; ++c) p[c] = (juce::uint8) juce::jlimit (0, 255, juce::roundToInt (sum[c]));
        }
    }
    return out;
}

juce::Image nineSlice (const juce::Image& src, int width, int height, juce::BorderSize<int> b, float cornerScale)
{
    juce::Image out (juce::Image::ARGB, juce::jmax (1, width), juce::jmax (1, height), true, juce::SoftwareImageType());
    const auto cuts = [cornerScale] (int size, int target, int a, int z)
    {
        const float s = juce::jmin (cornerScale, (float) target / (float) juce::jmax (1, a + z));
        const int ta = juce::roundToInt ((float) a * s), tz = juce::roundToInt ((float) z * s);
        return std::array<std::array<int, 4>, 2> {{ { 0, a, size - z, size }, { 0, ta, target - tz, target } }};
    };
    const auto cx = cuts (src.getWidth(), out.getWidth(), b.getLeft(), b.getRight());
    const auto cy = cuts (src.getHeight(), out.getHeight(), b.getTop(), b.getBottom());
    juce::Image::BitmapData to (out, juce::Image::BitmapData::writeOnly);
    for (size_t j = 0; j < 3; ++j)
        for (size_t i = 0; i < 3; ++i)
        {
            const juce::Rectangle<int> from (cx[0][i], cy[0][j], cx[0][i + 1] - cx[0][i], cy[0][j + 1] - cy[0][j]);
            const juce::Rectangle<int> into (cx[1][i], cy[1][j], cx[1][i + 1] - cx[1][i], cy[1][j + 1] - cy[1][j]);
            if (from.isEmpty() || into.isEmpty()) continue;
            // copied, not blended
            const auto piece = shrink (src.getClippedImage (from).createCopy(), into.getWidth(), into.getHeight());
            const juce::Image::BitmapData in (piece, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < into.getHeight(); ++y)
                std::copy_n (in.getLinePointer (y), (size_t) (into.getWidth() * in.pixelStride), to.getPixelPointer (into.getX(), into.getY() + y));
        }
    return out;
}

//==============================================================================
void CachedPicture::draw (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& k, const std::function<juce::Image()>& make)
{
    drawSized (g, area, k, [&make] (int tw, int th) { return shrink (make(), tw, th); });
}

void CachedPicture::drawSized (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& k, const std::function<juce::Image (int, int)>& make)
{
    const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int tw = juce::roundToInt (area.getWidth() * s), th = juce::roundToInt (area.getHeight() * s);
    if (tw <= 0 || th <= 0) return;
    if (! image.isValid() || tw != w || th != h || k != key)
    {
        image = make (tw, th);
        key = k; w = tw; h = th;
    }
    g.setOpacity (1.0f);
    g.drawImageTransformed (image, juce::AffineTransform::scale (1.0f / s).translated (std::round (area.getX() * s) / s, std::round (area.getY() * s) / s));
}

juce::Rectangle<float> fit (const Item& item, juce::Rectangle<float> area)
{
    const auto size = item.naturalSize();
    const float s = juce::jmin (area.getWidth() / size.x, area.getHeight() / size.y);
    return area.withSizeKeepingCentre (size.x * s, size.y * s);
}

} // namespace rui
