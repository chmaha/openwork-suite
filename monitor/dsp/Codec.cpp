#include "Codec.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <faac.h>
#include <lame.h>
#include <neaacdec.h>
#include <numbers>
#include <numeric>
#include <opus.h>

extern "C" int hip_decode1_unclipped (hip_t, unsigned char*, size_t, float[], float[]);

namespace openwork::monitor
{
struct Opus : Coder
{
    explicit Opus (int kbits)
    {
        frame = 960;
        late = 312;
        int error = 0;
        encoder = opus_encoder_create (48000, 2, OPUS_APPLICATION_AUDIO, &error);
        decoder = opus_decoder_create (48000, 2, &error);
        opus_encoder_ctl (encoder, OPUS_SET_BITRATE (kbits * 1000));
        opus_encoder_ctl (encoder, OPUS_SET_COMPLEXITY (10));
    }
    ~Opus() override { opus_encoder_destroy (encoder); opus_decoder_destroy (decoder); }
    void pass (const float* x, std::vector<float>& out) override
    {
        const int size = opus_encode_float (encoder, x, frame, packet.data(), (int) packet.size());
        out.resize ((size_t) (2 * frame));
        const int got = opus_decode_float (decoder, size > 0 ? packet.data() : nullptr, std::max (0, size), out.data(), frame, 0);
        out.resize ((size_t) (2 * std::max (0, got)));
    }
    OpusEncoder* encoder;
    OpusDecoder* decoder;
    std::array<unsigned char, 4000> packet;
};

struct Mp3 : Coder
{
    Mp3 (int kbits, double hz)
    {
        frame = 1152;
        late = 1105;
        behind = 3 * 1152;
        rate = hz;
        encoder = lame_init();
        lame_set_in_samplerate (encoder, (int) hz);
        lame_set_out_samplerate (encoder, (int) hz);
        lame_set_num_channels (encoder, 2);
        lame_set_brate (encoder, kbits);
        lame_set_quality (encoder, 3);
        lame_set_bWriteVbrTag (encoder, 0);
        lame_init_params (encoder);
        decoder = hip_decode_init();
    }
    ~Mp3() override { lame_close (encoder); hip_decode_exit (decoder); }
    void pass (const float* x, std::vector<float>& out) override
    {
        const int size = lame_encode_buffer_interleaved_ieee_float (encoder, x, frame, packet.data(), (int) packet.size());
        out.clear();
        for (int left = std::max (0, size);;)
        {
            const int got = hip_decode1_unclipped (decoder, packet.data(), (size_t) left, sides[0].data(), sides[1].data());
            if (got <= 0) break;
            for (int i = 0; i < got; ++i) for (const auto& s : sides) out.push_back (s[(size_t) i] / 32768);
            left = 0;
        }
    }
    lame_t encoder;
    hip_t decoder;
    std::array<unsigned char, 9000> packet;
    std::array<std::array<float, 1152>, 2> sides;
};

struct Aac : Coder
{
    Aac (int kbits, double hz) : scaled (2048)
    {
        frame = 1024;
        behind = 3 * 1024;
        rate = hz;
        faac_params p;
        faac_params_init (&p, sizeof (p));
        p.sample_rate = (uint32_t) hz;
        p.num_channels = 2;
        p.object_type = FAAC_OBJ_LOW;
        p.bit_rate = (uint32_t) (kbits * 500);
        p.output_format = FAAC_STREAM_ADTS;
        p.input_format = FAAC_INPUT_FLOAT;
        p.rate_control = FAAC_RC_ABR;
        faac_encoder_open (&p, &encoder);
        decoder = NeAACDecOpen();
        auto* c = NeAACDecGetCurrentConfiguration (decoder);
        c->outputFormat = FAAD_FMT_FLOAT;
        c->dontUpSampleImplicitSBR = 1;
        NeAACDecSetConfiguration (decoder, c);
    }
    ~Aac() override { if (encoder != nullptr) faac_encoder_close (&encoder); NeAACDecClose (decoder); }
    void pass (const float* x, std::vector<float>& out) override
    {
        out.clear();
        if (encoder == nullptr) return;
        for (size_t i = 0; i < scaled.size(); ++i) scaled[i] = 32768 * x[i];
        uint32_t size = 0;
        faac_encoder_encode (encoder, scaled.data(), (uint32_t) scaled.size(), packet.data(), (uint32_t) packet.size(), &size);
        if (size == 0) return;
        if (! ready)
        {
            unsigned long hz;
            unsigned char channels;
            ready = NeAACDecInit (decoder, packet.data(), size, &hz, &channels) >= 0;
        }
        NeAACDecFrameInfo info;
        const auto* y = (const float*) NeAACDecDecode (decoder, &info, packet.data(), size);
        if (y != nullptr && info.error == 0) out.assign (y, y + info.samples);
        else if (info.error != 0) out.assign (scaled.size(), 0);
    }
    faac_encoder* encoder = nullptr;
    NeAACDecHandle decoder;
    std::vector<float> scaled;
    std::array<unsigned char, 16384> packet;
    bool ready = false;
};

std::unique_ptr<Coder> Coder::make (Choice c, double rate)
{
    switch (c.kind)
    {
        case Kind::opus: return std::make_unique<Opus> (c.rate);
        case Kind::mp3: return std::make_unique<Mp3> (c.rate, rate);
        case Kind::aac: return std::make_unique<Aac> (c.rate, rate);
        case Kind::none: break;
    }
    return nullptr;
}

// Change of rate

double Round::inner (double rate, Kind k)
{
    if (k == Kind::opus) return 48000;
    return std::fmod (rate, 11025) < 1 ? 44100 : 48000;
}

int Round::latency (double rate, Kind k)
{
    if (k == Kind::none) return 0;
    const double r = rate / inner (rate, k);
    const int own = k == Kind::opus ? 312 + 960 : k == Kind::mp3 ? 1105 + 4 * 1152 : 4 * 1024;
    return r == 1 ? own : (int) std::ceil (r * (own + 1)) + 2 * (int) std::ceil (34 * std::max (1.0, r)) + 4;
}

void Round::prepare (double rate, Choice c)
{
    const double hz = inner (rate, c.kind);
    coder = Coder::make (c, hz);
    delay = latency (rate, c.kind);
    const auto common = std::gcd ((long long) std::llround (rate), (long long) hz);
    up = std::llround (rate) / common;
    down = (long long) hz / common;
    if (up != down) { entering.make (up, down); leaving.make (down, up); }
    heard = made = 0;
    filled = 0;
    if (coder == nullptr) return;
    frame.assign ((size_t) (2 * coder->frame), 0);
    decoded.clear();
    decoded.reserve (8 * (size_t) coder->frame);
    in.clear (512);
    out.clear (4 * (coder->behind + coder->frame + coder->late));
}

void Round::Line::clear (int size)
{
    size_t n = 1;
    while (n < (size_t) size) n *= 2;
    held.assign (n, {});
    mask = n - 1;
    count = 0;
}

void Round::Line::add (float left, float right) { held[(size_t) count++ & mask] = { left, right }; }

// A sinc curve under a Blackman window, worked out once for every position between two samples

void Round::Phases::make (long long from, long long to)
{
    const double cut = 0.96 * std::min (1.0, (double) to / (double) from), pi = std::numbers::pi;
    wide = (int) std::ceil (Coder::reach / cut);
    all.assign ((size_t) to, std::vector<float> ((size_t) (2 * wide)));
    for (size_t p = 0; p < all.size(); ++p)
        for (int i = 0; i < 2 * wide; ++i)
        {
            const double x = pi * cut * (i - wide + 1 - (double) p / (double) to), w = x / Coder::reach;
            all[p][(size_t) i] = std::abs (w) >= pi ? 0 : (float) (cut * (0.42 + 0.5 * std::cos (w) + 0.08 * std::cos (2 * w)) * (std::abs (x) < 1e-9 ? 1 : std::sin (x) / x));
        }
}

std::array<double, 2> Round::Line::at (long long middle, const std::vector<float>& weights) const
{
    const auto n = (long long) weights.size(), first = middle - n / 2 + 1;
    float a = 0, b = 0;
    for (long long i = std::max (0ll, -first); i < std::min (n, count - first); ++i)
    {
        const auto& v = held[(size_t) (first + i) & mask];
        a += weights[(size_t) i] * v[0];
        b += weights[(size_t) i] * v[1];
    }
    return { a, b };
}

void Round::next (double& left, double& right)
{
    if (coder == nullptr) return;
    const auto push = [this] (float l, float r)
    {
        frame[(size_t) (2 * filled)] = l;
        frame[(size_t) (2 * filled + 1)] = r;
        if (++filled < coder->frame) return;
        filled = 0;
        coder->pass (frame.data(), decoded);
        for (size_t i = 0; i + 1 < decoded.size(); i += 2) out.add (decoded[i], decoded[i + 1]);
    };
    if (up == down)
    {
        push ((float) left, (float) right);
        const auto y = out.at (heard++ - delay + coder->late);
        left = y[0];
        right = y[1];
        return;
    }
    in.add ((float) left, (float) right);
    for (; made * up / down + entering.wide + 1 < in.count; ++made)
    {
        const auto v = in.at (made * up / down, entering.all[(size_t) (made * up % down)]);
        push ((float) v[0], (float) v[1]);
    }
    const long long at = heard++ - delay;
    std::array<double, 2> y {};
    if (at >= 0) y = out.at (at * down / up + coder->late, leaving.all[(size_t) (at * down % up)]);
    left = y[0];
    right = y[1];
}
}
