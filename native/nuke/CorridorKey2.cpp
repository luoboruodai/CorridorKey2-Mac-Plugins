#include "FramePixels.hpp"

#include "DDImage/Knobs.h"
#include "DDImage/PlanarIop.h"

#include <stdexcept>

#if kDDImageVersionMajorNum != 17 || kDDImageVersionMinorNum != 1
#error Build CorridorKey2 against the Nuke 17.1 NDK.
#endif

namespace {
using namespace DD::Image;
constexpr char kCorridorKeyClass[] = "CorridorKey2";

ck_nuke::Layout layout(const ImagePlane& plane) {
    const Channel channels[] = {Chan_Red, Chan_Green, Chan_Blue, Chan_Alpha};
    ck_nuke::Layout l{plane.colStride(), plane.rowStride(), {}};
    for (int k = 0; k < 4; ++k) {
        const int index = plane.chanNo(channels[k]);
        l.c[k] = index < 0 ? -1 : index * plane.chanStride();
    }
    return l;
}

class CorridorKey2 final : public PlanarIop {
public:
    explicit CorridorKey2(Node* node) : PlanarIop(node) { inputs(1); }
    const char* Class() const override { return kCorridorKeyClass; }
    const char* node_help() const override {
        return "Key a premultiplied, scene-linear green-screen plate using the local "
               "CorridorKey 2 worker. Outputs premultiplied RGBA; other channels pass through.";
    }

    void knobs(Knob_Callback f) override {
        Float_knob(f, &despill_, "despill", "despill");
        SetRange(f, 0.0, 1.0);
        SetFlags(f, Knob::FORCE_RANGE);
        Tooltip(f, "Despill strength sent to the CorridorKey 2 worker.");
    }

    void _validate(bool) override {
        copy_info();
        info_.turn_on(Mask_RGBA);
        if (!input0().channels().contains(Chan_Alpha))
            info_.black_outside(false);
        set_out_channels(Mask_RGBA, 0);
    }

    // Give even an alpha-only ROI the same cached full-frame RGBA plane.
    bool renderFullPlanes() const override { return true; }
    Box getStripeBox(int) const override { return info(); }

    void getRequests(const Box& box, const ChannelSet& channels, int count,
                     RequestOutput& requests) const override {
        auto& src = input0();
        const auto raw = (channels - Mask_RGBA).intersection(src.channels());
        if (!raw.empty()) requests.request(&src, box, raw, count);
        if (channels & Mask_RGBA) {
            const auto needed = src.channels().intersection(Mask_RGBA);
            if (!needed.empty()) requests.request(&src, src.info(), needed, count);
        }
    }

    void renderStripe(ImagePlane& out) override {
        try {
            renderFrame(out);
        } catch (const ck::Cancelled&) {
            if (!aborted()) error("CorridorKey2: frame request cancelled");
        } catch (const std::exception& e) {
            if (!aborted()) error("CorridorKey2: %s", e.what());
        }
    }

private:
    float despill_ = 0.5f;

    void renderFrame(ImagePlane& out) {
        if (aborted()) return;
        auto& src = input0();
        const Box box = src.info();
        const int w = box.w(), h = box.h();
        if (!(box == out.bounds())) throw std::runtime_error("expected a full-frame output plane");
        // Apply the worker's wire limits before allocating the host-side full-frame buffers.
        if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || static_cast<size_t>(w) * h > 4096u * 2304u)
            throw std::runtime_error("unsupported plate size (max 8192 per side and 4096x2304 pixels total)");
        const size_t pixels = static_cast<size_t>(w) * h;
        const std::function<bool()> stopped = [this] { return aborted(); };
        std::vector<float> sourceAlpha;
        std::vector<float> rgba;
        {
            std::vector<float> rgb(3 * pixels, 0.0f);
            const auto needed = src.channels().intersection(Mask_RGBA);
            if (!needed.empty()) {
                ImagePlane in(box, true, needed);
                src.fetchPlane(in);
                if (aborted()) return;
                if (!in.readable() || !in.bounds().contains(box) || !in.channels().contains(needed))
                    throw std::runtime_error("could not read the requested input plane");
                ck_nuke::unpack(box, &in.at(box.x(), box.y(), 0), layout(in), rgb, sourceAlpha, stopped);
            }
            rgba = ck::key_frame(w, h, rgb, despill_, stopped);
        }
        if (aborted()) return;
        if (rgba.size() != 4 * pixels) throw std::runtime_error("worker returned an incomplete frame");
        ck_nuke::pack(box, out.writable(), layout(out), rgba, sourceAlpha, stopped);
    }
};

const Op::Description description(kCorridorKeyClass, [](Node* n) -> Op* { return new CorridorKey2(n); });
}  // namespace
