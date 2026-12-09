#include <CoreServices/CoreServices.h>
#include "AE_Effect.h"
#include "AE_EffectVers.h"
#include "EffectIdentity.h"
#include "../common/Keyer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace {
static_assert(CK_AE_VERSION == PF_VERSION(2, 0, 0, PF_Stage_RELEASE, 1));
static_assert(CK_AE_FLAGS == PF_OutFlag_DEEP_COLOR_AWARE);
static_assert(CK_AE_FLAGS2 == (PF_OutFlag2_SUPPORTS_SMART_RENDER | PF_OutFlag2_FLOAT_COLOR_AWARE));

enum { Input = 0, Despill = 1, WorkingRGB = 2, ParamCount };
enum { BoundsID = 1, PixelsID = 2 };
enum { Linear709 = 1, EncodedSRGB = 2 };

PF_Err fail(PF_OutData* out, const char* why, PF_Err code = PF_Err_BAD_CALLBACK_PARAM) {
    std::snprintf(out->return_msg, sizeof(out->return_msg), "%s: %s", CK_AE_NAME, why);
    out->out_flags |= PF_OutFlag_DISPLAY_ERROR_MESSAGE;
    return code;
}

PF_Err setup_params(PF_InData* in, PF_OutData* out) {
    PF_ParamDef strength{};
    strength.uu.id = Despill;
    strength.param_type = PF_Param_FLOAT_SLIDER;
    std::strcpy(strength.name, "Despill");
    auto& slider = strength.u.fs_d;
    slider.valid_max = slider.slider_max = 1;
    slider.value = slider.dephault = 0.5f;
    slider.precision = 2;
    if (auto err = PF_ADD_PARAM(in, -1, &strength)) return err;

    PF_ParamDef space{};
    space.uu.id = WorkingRGB;
    space.param_type = PF_Param_POPUP;
    space.flags = PF_ParamFlag_CANNOT_TIME_VARY;
    std::strcpy(space.name, "Working RGB");
    space.u.pd.num_choices = 2;
    space.u.pd.value = space.u.pd.dephault = Linear709;
    space.u.pd.u.namesptr = "Scene-linear sRGB / Rec.709|sRGB (encoded)";
    if (auto err = PF_ADD_PARAM(in, -1, &space)) return err;
    out->num_params = ParamCount;
    return PF_Err_NONE;
}

bool empty(PF_LRect r) { return r.left >= r.right || r.top >= r.bottom; }
PF_LRect intersect(PF_LRect a, PF_LRect b) {
    PF_LRect r{std::max(a.left,b.left), std::max(a.top,b.top),
               std::min(a.right,b.right), std::min(a.bottom,b.bottom)};
    return empty(r) ? PF_LRect{} : r;
}
PF_LRect unite(PF_LRect a, PF_LRect b) {
    if (empty(a)) return b;
    if (empty(b)) return a;
    return {std::min(a.left,b.left), std::min(a.top,b.top),
            std::max(a.right,b.right), std::max(a.bottom,b.bottom)};
}
A_long coordinate(int64_t n) {
    if (n < std::numeric_limits<A_long>::min() || n > std::numeric_limits<A_long>::max())
        throw std::runtime_error("Layer coordinates exceed the supported range.");
    return static_cast<A_long>(n);
}
A_long scaled(A_long size, PF_RationalScale s) {
    if (s.num <= 0 || !s.den || size < 0) throw std::runtime_error("Invalid layer dimensions or render scale.");
    return coordinate((int64_t(size) * s.num + s.den - 1) / s.den);
}
PF_LRect bounds(const PF_EffectWorld& w) {
    return {w.origin_x, w.origin_y, coordinate(int64_t(w.origin_x) + w.width),
            coordinate(int64_t(w.origin_y) + w.height)};
}
struct FramePlan {
    PF_LRect frame, content;
    float despill;
    bool srgb;
};

PF_Err pre_render(PF_InData* in, PF_PreRenderExtra& extra) {
    PF_RenderRequest request{};
    request.field = PF_Field_FRAME;
    request.channel_mask = PF_ChannelMask_ARGB;
    const auto checkout = [&](int id, PF_CheckoutResult& result) {
        return extra.cb->checkout_layer(in->effect_ref, Input, id, &request,
                        in->current_time, in->time_step, in->time_scale, &result);
    };
    PF_CheckoutResult info{};
    if (auto err = checkout(BoundsID, info)) return err;
    auto& out = *extra.output;
    out.max_result_rect = info.max_result_rect;
    out.result_rect = {};
    out.solid = false;
    if (empty(intersect(info.max_result_rect, extra.input->output_request.rect))) return PF_Err_NONE;

    // Keep the nominal frame (including transparent borders) AND any upstream expansion.
    PF_LRect nominal{0, 0, scaled(info.ref_width, in->downsample_x), scaled(info.ref_height, in->downsample_y)};
    request.rect = unite(nominal, info.max_result_rect);
    PF_CheckoutResult full{};
    if (auto err = checkout(PixelsID, full)) return err;
    out.result_rect = intersect(full.result_rect, extra.input->output_request.rect);
    if (empty(out.result_rect)) return PF_Err_NONE;

    PF_ParamDef p{};
    if (auto err = PF_CHECKOUT_PARAM(in, Despill, in->current_time, in->time_step, in->time_scale, &p)) return err;
    const auto despill = static_cast<float>(p.u.fs_d.value);
    if (auto err = PF_CHECKIN_PARAM(in, &p)) return err;
    p = {};
    if (auto err = PF_CHECKOUT_PARAM(in, WorkingRGB, in->current_time, in->time_step, in->time_scale, &p)) return err;
    const auto encoding = p.u.pd.value;
    if (auto err = PF_CHECKIN_PARAM(in, &p)) return err;
    if (encoding != Linear709 && encoding != EncodedSRGB) throw std::runtime_error("Unsupported working RGB encoding.");
    out.pre_render_data = new FramePlan{request.rect, full.result_rect, despill, encoding == EncodedSRGB};
    out.delete_pre_render_data_func = [](void* p) { delete static_cast<FramePlan*>(p); };
    return PF_Err_NONE;
}

float decode_srgb(float v) {
    const float x = std::abs(v);
    return std::copysign(x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f), v);
}
float encode_srgb(float v) {
    const float x = std::abs(v);
    return std::copysign(x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1.f/2.4f) - 0.055f, v);
}
float unpack(float x) { return x; }
float unpack(A_u_char x) { return float(x) / PF_MAX_CHAN8; }
float unpack(A_u_short x) { return float(x) / PF_MAX_CHAN16; }
template<class T> T pack(float x) {
    if constexpr (std::is_same_v<T, float>) return x;
    constexpr int max = sizeof(T) == 1 ? PF_MAX_CHAN8 : PF_MAX_CHAN16;
    return static_cast<T>(std::round(std::clamp(x, 0.f, 1.f) * max));
}

template<class Pixel> void check_world(const PF_EffectWorld& w) {
    if (w.width < 0 || w.height < 0 || ((w.width && w.height) &&
        (!w.data || std::abs(int64_t(w.rowbytes)) < int64_t(w.width) * int(sizeof(Pixel)))))
        throw std::runtime_error("Invalid SmartFX image buffer or row stride.");
}
template<class Pixel> auto pixel_address(const PF_EffectWorld& w, A_long x, A_long y) {
    return reinterpret_cast<unsigned char*>(w.data) + (int64_t(y) - w.origin_y) * w.rowbytes
           + (int64_t(x) - w.origin_x) * int(sizeof(Pixel));
}
template<class Pixel> Pixel read_pixel(const PF_EffectWorld& w, A_long x, A_long y) {
    Pixel pixel;
    std::memcpy(&pixel, pixel_address<Pixel>(w, x, y), sizeof(pixel));
    return pixel;
}

struct PixelsCheckout {
    PF_ProgPtr ref;
    PF_SmartRenderCallbacks* cb;
    bool held = false;
    PF_Err release() { held = false; return cb->checkin_layer_pixels(ref, PixelsID); }
    ~PixelsCheckout() { if (held) release(); }
};

template<class Pixel> PF_Err render(PF_InData* in, PF_SmartRenderExtra& extra, const FramePlan& plan) {
    const int64_t w64 = int64_t(plan.frame.right) - plan.frame.left;
    const int64_t h64 = int64_t(plan.frame.bottom) - plan.frame.top;
    if (w64 <= 0 || h64 <= 0 || w64 > 8192 || h64 > 8192 || w64 * h64 > 4096 * 2304)
        throw std::runtime_error("Full input exceeds worker limit (8192 per side, 9,437,184 pixels). Reduce layer or render resolution.");
    const int w = static_cast<int>(w64), h = static_cast<int>(h64);
    PF_EffectWorld *src = nullptr, *dst = nullptr;
    PixelsCheckout checkout{in->effect_ref, extra.cb};
    if (auto err = extra.cb->checkout_layer_pixels(in->effect_ref, PixelsID, &src)) return err;
    checkout.held = true;
    if (!src) throw std::runtime_error("After Effects did not supply the requested input world.");
    check_world<Pixel>(*src);
    const auto valid = intersect(plan.frame, plan.content);
    const auto covered = intersect(valid, bounds(*src));
    if (valid.left != covered.left || valid.top != covered.top || valid.right != covered.right || valid.bottom != covered.bottom)
        throw std::runtime_error("The full requested input pixels were not supplied by After Effects.");

    auto index = [&](A_long x, A_long y) {
        return size_t(y - plan.frame.top) * w + size_t(x - plan.frame.left);
    };
    PF_Err abort_err = PF_Err_NONE;
    const auto cancelled = [&] { if (!abort_err) abort_err = PF_ABORT(in); return abort_err != PF_Err_NONE; };
    std::vector<float> rgb(size_t(w) * h * 3, 0.f);
    for (A_long y = valid.top; y < valid.bottom; ++y) {
        if ((unsigned(y - valid.top) % 32 == 0) && cancelled()) return abort_err;
        for (A_long x = valid.left; x < valid.right; ++x) {
            const auto p = read_pixel<Pixel>(*src, x, y);
            const float a = unpack(p.alpha);
            if (!std::isfinite(a)) throw std::runtime_error("Non-finite input alpha.");
            if (a <= 0) continue;
            float* dest = rgb.data() + 3 * index(x, y);
            const auto straight = [&](auto component) {
                float v = unpack(component) / a;
                if (plan.srgb) v = decode_srgb(v);
                if (!std::isfinite(v)) throw std::runtime_error("Non-finite input RGB.");
                return v;
            };
            dest[0] = straight(p.red); dest[1] = straight(p.green); dest[2] = straight(p.blue);
        }
    }

    std::vector<float> rgba;
    try { rgba = ck::key_frame(w, h, rgb, plan.despill, cancelled); }
    catch (const ck::Cancelled&) { return abort_err ? abort_err : PF_Interrupt_CANCEL; }
    if (auto err = extra.cb->checkout_output(in->effect_ref, &dst)) return err;
    if (!dst) throw std::runtime_error("After Effects did not supply an output world.");
    check_world<Pixel>(*dst);
    const auto write_rect = intersect(bounds(*dst), extra.input->output_request.rect);
    for (A_long y = write_rect.top; y < write_rect.bottom; ++y) {
        if ((unsigned(y - write_rect.top) % 32 == 0) && cancelled()) return abort_err;
        for (A_long x = write_rect.left; x < write_rect.right; ++x) {
            Pixel pixel{};
            if (x >= valid.left && x < valid.right && y >= valid.top && y < valid.bottom) {
                const auto input = read_pixel<Pixel>(*src, x, y);
                const float* fg = rgba.data() + 4 * index(x, y);
                const float a = std::clamp(unpack(input.alpha), 0.f, 1.f) * fg[3];
                using T = decltype(pixel.alpha);
                pixel.alpha = pack<T>(a);
                if (pixel.alpha != 0) {
                    const auto color = [&](float c) { return pack<T>((plan.srgb ? encode_srgb(c) : c) * a); };
                    pixel.red = color(fg[0]); pixel.green = color(fg[1]); pixel.blue = color(fg[2]);
                }
            }
            std::memcpy(pixel_address<Pixel>(*dst, x, y), &pixel, sizeof(pixel));
        }
    }
    return checkout.release();
}

PF_Err smart_render(PF_InData* in, PF_SmartRenderExtra& extra) {
    const auto* plan = static_cast<const FramePlan*>(extra.input->pre_render_data);
    if (!plan) return PF_Err_NONE; // Only empty pre-render results omit the plan.
    switch (extra.input->bitdepth) {
        case 8: return render<PF_Pixel8>(in, extra, *plan);
        case 16: return render<PF_Pixel16>(in, extra, *plan);
        case 32: return render<PF_PixelFloat>(in, extra, *plan);
        default: throw std::runtime_error("Requires an After Effects 8-, 16-, or 32-bpc ARGB world.");
    }
}
} // namespace

#define CK_EXPORT extern "C" __attribute__((visibility("default")))

// The CS6 SDK predates this discovery entry. Its ABI only uses an opaque handle,
// C strings and 32-bit integers; EffectMain and all render types use AE SDK headers.
struct CKPluginData;
using CKRegister = A_Err (*)(CKPluginData*, const A_u_char*, const A_u_char*, const A_u_char*,
                             const A_u_char*, A_long, A_long, A_long, A_long, const A_u_char*);
CK_EXPORT PF_Err PluginDataEntryFunction2(CKPluginData* data, CKRegister reg, const SPBasicSuite*,
                                           const char*, const char*) {
    if (!reg) return PF_Err_INVALID_CALLBACK;
    const auto text = [](const char* s) { return reinterpret_cast<const A_u_char*>(s); };
    return reg(data, text(CK_AE_NAME), text(CK_AE_MATCH), text(CK_AE_CATEGORY), text(CK_AE_ENTRY),
               0x65464b54 /* eFKT */, PF_PLUG_IN_VERSION, PF_PLUG_IN_SUBVERS, 8, text(""));
}

CK_EXPORT PF_Err EffectMain(PF_Cmd cmd, PF_InData* in, PF_OutData* out, PF_ParamDef*[], PF_LayerDef*, void* extra) {
    if (!in || !out) return PF_Err_BAD_CALLBACK_PARAM;
    try {
        switch (cmd) {
            case PF_Cmd_ABOUT:
                std::snprintf(out->return_msg, sizeof(out->return_msg),
                    "CorridorKey 2\rSelect the AE working RGB encoding (not the footage profile). Use scene-linear sRGB/Rec.709 or encoded sRGB. Other primaries and log/PQ/HLG are not supported. Start the local Apple GPU worker before rendering.");
                break;
            case PF_Cmd_GLOBAL_SETUP:
                out->my_version = CK_AE_VERSION;
                out->out_flags = CK_AE_FLAGS;
                out->out_flags2 = CK_AE_FLAGS2;
                break;
            case PF_Cmd_PARAMS_SETUP: return setup_params(in, out);
            case PF_Cmd_SMART_PRE_RENDER:
                if (!extra) return PF_Err_BAD_CALLBACK_PARAM;
                return pre_render(in, *static_cast<PF_PreRenderExtra*>(extra));
            case PF_Cmd_SMART_RENDER:
                if (!extra) return PF_Err_BAD_CALLBACK_PARAM;
                return smart_render(in, *static_cast<PF_SmartRenderExtra*>(extra));
            case PF_Cmd_RENDER: return fail(out, "This native effect requires After Effects SmartFX rendering.");
            default: break;
        }
    } catch (const std::bad_alloc&) { return fail(out, "Not enough memory for the full input frame.", PF_Err_OUT_OF_MEMORY); }
      catch (const std::exception& e) { return fail(out, e.what()); }
      catch (...) { return fail(out, "Unexpected render error.", PF_Err_INTERNAL_STRUCT_DAMAGED); }
    return PF_Err_NONE;
}
