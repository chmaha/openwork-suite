#include <clap/clap.h>
#include <clap/ext/audio-ports-config.h>
#include <clap/ext/configurable-audio-ports.h>
#include <clap/ext/surround.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

// Host callbacks

static std::atomic<bool> wantsCallback { false };
static std::thread::id mainThread;
static thread_local bool inAudioCall = false;

static const clap_host_thread_check threadCheck {
    [] (const clap_host*) { return ! inAudioCall && std::this_thread::get_id() == mainThread; },
    [] (const clap_host*) { return inAudioCall; }
};
static const clap_host_log hostLog {
    [] (const clap_host*, clap_log_severity severity, const char* text) { std::fprintf (stderr, "log %d: %s\n", severity, text); }
};
static const clap_host_params hostParams {
    [] (const clap_host*, clap_param_rescan_flags) {},
    [] (const clap_host*, clap_id, clap_param_clear_flags) {},
    [] (const clap_host*) {}
};
static const clap_host_latency hostLatency { [] (const clap_host*) {} };
static const clap_host_state hostState { [] (const clap_host*) {} };

static const void* hostExtension (const clap_host*, const char* id)
{
    if (! std::strcmp (id, CLAP_EXT_THREAD_CHECK)) return &threadCheck;
    if (! std::strcmp (id, CLAP_EXT_LOG)) return &hostLog;
    if (! std::strcmp (id, CLAP_EXT_PARAMS)) return &hostParams;
    if (! std::strcmp (id, CLAP_EXT_LATENCY)) return &hostLatency;
    if (! std::strcmp (id, CLAP_EXT_STATE)) return &hostState;
    return nullptr;
}

static const clap_host host {
    CLAP_VERSION, nullptr, "Measure", "chmaha", "", "0.1.0", hostExtension,
    [] (const clap_host*) {}, [] (const clap_host*) {}, [] (const clap_host*) { wantsCallback = true; }
};

// Events

struct Events
{
    std::vector<clap_event_param_value> list;
    clap_input_events in {};
    clap_output_events out {};

    Events()
    {
        in.ctx = this;
        in.size = [] (const clap_input_events* e) { return (uint32_t) static_cast<Events*> (e->ctx)->list.size(); };
        in.get = [] (const clap_input_events* e, uint32_t i) { return (const clap_event_header*) &static_cast<Events*> (e->ctx)->list[i]; };
        out.try_push = [] (const clap_output_events*, const clap_event_header*) { return true; };
    }

    void add (const clap_param_info& info, double value)
    {
        clap_event_param_value v {};
        v.header = { sizeof (v), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
        v.param_id = info.id;
        v.cookie = info.cookie;
        v.note_id = -1;
        v.port_index = v.channel = v.key = -1;
        v.value = value;
        list.push_back (v);
    }
};

// Files

static std::vector<float> readFloats (const char* path)
{
    std::vector<float> data;
    if (auto* f = std::fopen (path, "rb"))
    {
        std::fseek (f, 0, SEEK_END);
        data.resize ((size_t) std::ftell (f) / sizeof (float));
        std::fseek (f, 0, SEEK_SET);
        data.resize (std::fread (data.data(), sizeof (float), data.size(), f));
        std::fclose (f);
    }
    return data;
}

static const clap_plugin_entry* loadEntry (const char* path)
{
#ifdef _WIN32
    auto lib = LoadLibraryA (path);
    if (! lib) { std::fprintf (stderr, "load failed: %lu\n", GetLastError()); return nullptr; }
    return reinterpret_cast<const clap_plugin_entry*> (reinterpret_cast<void*> (GetProcAddress (lib, "clap_entry")));
#else
    auto* lib = dlopen (path, RTLD_NOW | RTLD_LOCAL);
    if (! lib) { std::fprintf (stderr, "load failed: %s\n", dlerror()); return nullptr; }
    return static_cast<const clap_plugin_entry*> (dlsym (lib, "clap_entry"));
#endif
}

static void pump (const clap_plugin* plugin)
{
#ifdef _WIN32
    MSG m;
    while (PeekMessageA (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageA (&m); }
#endif
    if (wantsCallback.exchange (false)) plugin->on_main_thread (plugin);
}

static int usage()
{
    std::puts ("claphost FILE list\n"
               "claphost FILE params [options]\n"
               "claphost FILE layouts\n"
               "claphost FILE text PARAM STEPS [options]\n"
               "claphost FILE render IN.f32 OUT.f32 [options]\n"
               "  --plugin ID        plugin inside the file, first by default\n"
               "  --set PARAM=VALUE  PARAM is an id or an exact name, VALUE is in the parameter's own range\n"
               "  --say PARAM=TEXT   set by displayed text\n"
               "  --late PARAM=VALUE like --set, sent halfway through the preroll\n"
               "  --at SECONDS:PARAM=VALUE  like --set, sent during the audio\n"
               "  --layout MAP       surround speakers as CLAP channel numbers, such as 0,1,2,3,9,10; sets --channels\n"
               "  --fixed ID         one of the plugin's own layouts, as listed by layouts; also pass --channels\n"
               "  --rate HZ --block N --channels N --preroll SAMPLES\n"
               "Audio files are raw interleaved 32-bit float.");
    return 2;
}

int main (int argc, char** argv)
{
    mainThread = std::this_thread::get_id();
    if (argc < 3) return usage();
    const std::string mode = argv[2];
    const int fixed = mode == "list" || mode == "params" || mode == "layouts" ? 3 : 5;
    if ((mode != "list" && mode != "layouts" && mode != "params" && mode != "text" && mode != "render") || argc < fixed) return usage();

    std::string pluginId;
    std::vector<std::pair<std::string, std::string>> sets, says, lates;
    std::vector<std::pair<double, std::pair<std::string, std::string>>> timed;
    std::vector<uint8_t> layout;
    long fixedLayout = -1;
    double rate = 48000;
    long block = 512, channels = 2, preroll = 48000;
    for (int i = fixed; i < argc; ++i)
    {
        const std::string key = argv[i];
        if (++i >= argc) return usage();
        const std::string value = argv[i];
        const auto pair = [&] { const auto at = value.find ('='); return std::make_pair (value.substr (0, at), at == std::string::npos ? std::string() : value.substr (at + 1)); };
        if (key == "--plugin") pluginId = value;
        else if (key == "--set") sets.push_back (pair());
        else if (key == "--late") lates.push_back (pair());
        else if (key == "--at")
        {
            const auto colon = value.find (':'), at = value.find ('=');
            if (colon == std::string::npos || at == std::string::npos || at < colon) return usage();
            timed.push_back ({ std::atof (value.c_str()), { value.substr (colon + 1, at - colon - 1), value.substr (at + 1) } });
        }
        else if (key == "--layout")
        {
            for (size_t start = 0; start <= value.size(); )
            {
                const auto comma = std::min (value.find (',', start), value.size());
                layout.push_back ((uint8_t) std::atoi (value.substr (start, comma - start).c_str()));
                start = comma + 1;
            }
            channels = (long) layout.size();
        }
        else if (key == "--fixed") fixedLayout = std::atol (value.c_str());
        else if (key == "--say") says.push_back (pair());
        else if (key == "--rate") rate = std::atof (value.c_str());
        else if (key == "--block") block = std::atol (value.c_str());
        else if (key == "--channels") channels = std::atol (value.c_str());
        else if (key == "--preroll") preroll = std::atol (value.c_str());
        else return usage();
    }
    if (block < 1 || channels < 1 || preroll < 0 || rate <= 0) return usage();

    const auto* entry = loadEntry (argv[1]);
    if (! entry || ! entry->init (argv[1])) { std::fprintf (stderr, "no usable clap_entry\n"); return 1; }
    const auto* factory = static_cast<const clap_plugin_factory*> (entry->get_factory (CLAP_PLUGIN_FACTORY_ID));
    if (! factory) return 1;
    for (uint32_t i = 0; i < factory->get_plugin_count (factory); ++i)
    {
        const auto* d = factory->get_plugin_descriptor (factory, i);
        if (mode == "list") std::printf ("%s\t%s\t%s\n", d->id, d->name, d->version);
        if (pluginId.empty()) pluginId = d->id;
    }
    if (mode == "list") { entry->deinit(); return 0; }

    const auto* plugin = factory->create_plugin (factory, &host, pluginId.c_str());
    if (! plugin || ! plugin->init (plugin)) { std::fprintf (stderr, "could not create %s\n", pluginId.c_str()); return 1; }
    pump (plugin);
    if (fixedLayout >= 0)
    {
        const auto* configs = static_cast<const clap_plugin_audio_ports_config*> (plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS_CONFIG));
        if (! configs || ! configs->select (plugin, (clap_id) fixedLayout)) { std::fprintf (stderr, "layout refused\n"); return 1; }
        const auto* surround = static_cast<const clap_plugin_surround*> (plugin->get_extension (plugin, CLAP_EXT_SURROUND));
        if (! surround) surround = static_cast<const clap_plugin_surround*> (plugin->get_extension (plugin, CLAP_EXT_SURROUND_COMPAT));
        std::vector<uint8_t> map ((size_t) channels);
        const auto count = surround ? surround->get_channel_map (plugin, false, 0, map.data(), (uint32_t) channels) : 0;
        std::fprintf (stderr, "speakers");
        for (uint32_t i = 0; i < count; ++i) std::fprintf (stderr, " %u", map[i]);
        std::fprintf (stderr, "\n");
    }
    if (! layout.empty())
    {
        const auto* configurable = static_cast<const clap_plugin_configurable_audio_ports*> (plugin->get_extension (plugin, CLAP_EXT_CONFIGURABLE_AUDIO_PORTS));
        if (! configurable) configurable = static_cast<const clap_plugin_configurable_audio_ports*> (plugin->get_extension (plugin, CLAP_EXT_CONFIGURABLE_AUDIO_PORTS_COMPAT));
        clap_audio_port_configuration_request requests[2] {
            { true, 0, (uint32_t) channels, CLAP_PORT_SURROUND, layout.data() }, { false, 0, (uint32_t) channels, CLAP_PORT_SURROUND, layout.data() } };
        if (! configurable || ! configurable->apply_configuration (plugin, requests, 2)) { std::fprintf (stderr, "layout refused%s\n", configurable ? "" : ", no configurable ports"); return 1; }
    }
    if (mode == "layouts")
    {
        const auto* configs = static_cast<const clap_plugin_audio_ports_config*> (plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS_CONFIG));
        for (uint32_t i = 0; configs && i < configs->count (plugin); ++i)
        {
            clap_audio_ports_config c {};
            configs->get (plugin, i, &c);
            std::printf ("%u\t%s\t%u in\t%u out\n", c.id, c.name, c.main_input_channel_count, c.main_output_channel_count);
        }
        if (! configs) std::puts ("no fixed layouts");
        plugin->destroy (plugin);
        entry->deinit();
        return 0;
    }
    const auto* params = static_cast<const clap_plugin_params*> (plugin->get_extension (plugin, CLAP_EXT_PARAMS));
    const auto* ports = static_cast<const clap_plugin_audio_ports*> (plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS));
    const auto* latency = static_cast<const clap_plugin_latency*> (plugin->get_extension (plugin, CLAP_EXT_LATENCY));
    if (! params) { std::fprintf (stderr, "no parameters\n"); return 1; }

    std::vector<clap_param_info> infos;
    for (uint32_t i = 0; i < params->count (plugin); ++i)
    {
        clap_param_info info {};
        if (params->get_info (plugin, i, &info)) infos.push_back (info);
    }
    const auto find = [&] (const std::string& name) -> const clap_param_info*
    {
        for (const auto& p : infos) if (name == p.name) return &p;
        for (const auto& p : infos) if (name == std::to_string (p.id)) return &p;
        std::fprintf (stderr, "unknown parameter: %s\n", name.c_str());
        return nullptr;
    };
    const auto display = [&] (clap_id id, double value)
    {
        char text[256] {};
        if (! params->value_to_text (plugin, id, value, text, sizeof (text))) text[0] = 0;
        return std::string (text);
    };

    Events events, late, none;
    for (const auto* group : { &sets, &lates })
        for (const auto& [name, value] : *group)
        {
            const auto* p = find (name);
            char* end = nullptr;
            const double v = std::strtod (value.c_str(), &end);
            if (! p || value.empty() || *end) return 1;
            (group == &sets ? events : late).add (*p, v);
        }
    struct Change { long sample; std::unique_ptr<Events> events; };
    std::vector<Change> changes;
    for (const auto& [seconds, change] : timed)
    {
        const auto* p = find (change.first);
        if (! p) return 1;
        changes.push_back ({ (long) (seconds * rate), std::make_unique<Events>() });
        changes.back().events->add (*p, std::atof (change.second.c_str()));
    }
    for (const auto& [name, text] : says)
    {
        const auto* p = find (name);
        double v = 0;
        if (! p) return 1;
        if (! params->text_to_value (plugin, p->id, text.c_str(), &v)) { std::fprintf (stderr, "cannot read %s for %s\n", text.c_str(), name.c_str()); return 1; }
        events.add (*p, v);
    }
    params->flush (plugin, &events.in, &events.out);
    pump (plugin);

    int result = 0;
    if (mode == "params")
    {
        std::puts ("id\tmodule\tname\tmin\tmax\tdefault\tvalue\ttext\tflags");
        for (const auto& p : infos)
        {
            double v = 0;
            params->get_value (plugin, p.id, &v);
            std::printf ("%u\t%s\t%s\t%.9g\t%.9g\t%.9g\t%.9g\t%s\t%u\n", p.id, p.module, p.name, p.min_value, p.max_value, p.default_value, v, display (p.id, v).c_str(), p.flags);
        }
    }
    else if (mode == "text")
    {
        const auto* p = find (argv[3]);
        const int steps = std::max (2, std::atoi (argv[4]));
        if (! p) return 1;
        for (int i = 0; i < steps; ++i)
        {
            const double v = p->min_value + (p->max_value - p->min_value) * i / (steps - 1);
            std::printf ("%.9g\t%s\n", v, display (p->id, v).c_str());
        }
    }
    else
    {
        const auto input = readFloats (argv[3]);
        if (input.empty()) { std::fprintf (stderr, "empty input\n"); return 1; }
        const long frames = (long) input.size() / channels;

        struct Bus { std::vector<std::vector<float>> data; std::vector<float*> pointers; };
        std::vector<std::unique_ptr<Bus>> buses;
        const auto makeBuses = [&] (bool isInput)
        {
            std::vector<clap_audio_buffer> buffers;
            for (uint32_t i = 0; ports && i < ports->count (plugin, isInput); ++i)
            {
                clap_audio_port_info info {};
                ports->get (plugin, i, isInput, &info);
                auto bus = std::make_unique<Bus>();
                bus->data.assign (info.channel_count, std::vector<float> ((size_t) block));
                for (auto& c : bus->data) bus->pointers.push_back (c.data());
                clap_audio_buffer b {};
                b.data32 = bus->pointers.data();
                b.channel_count = info.channel_count;
                buffers.push_back (b);
                buses.push_back (std::move (bus));
            }
            return buffers;
        };
        auto ins = makeBuses (true);
        auto outs = makeBuses (false);
        if (ins.empty() || outs.empty() || (long) ins[0].channel_count != channels || (long) outs[0].channel_count != channels)
        {
            std::fprintf (stderr, "main ports do not have %ld channels\n", channels);
            return 1;
        }
        if (! plugin->activate (plugin, rate, 1, (uint32_t) block)) { std::fprintf (stderr, "activate failed\n"); return 1; }
        std::fprintf (stderr, "latency %u\n", latency ? latency->get (plugin) : 0);
        inAudioCall = true;
        plugin->start_processing (plugin);
        inAudioCall = false;

        std::vector<float> output ((size_t) (frames * channels));
        long position = -preroll;
        bool first = true, waiting = true;
        while (position < frames && result == 0)
        {
            const long limit = position < 0 ? -position : frames - position;
            long n = std::min (block, limit);
            const Change* due = nullptr;
            for (const auto& c : changes)
            {
                if (c.sample == position) due = &c;
                else if (c.sample > position) n = std::min (n, c.sample - position);
            }
            for (long c = 0; c < channels; ++c)
                for (long i = 0; i < n; ++i)
                    ins[0].data32[c][i] = position < 0 ? 0.0f : input[(size_t) ((position + i) * channels + c)];
            clap_process process {};
            process.steady_time = position + preroll;
            process.frames_count = (uint32_t) n;
            process.audio_inputs = ins.data();
            process.audio_outputs = outs.data();
            process.audio_inputs_count = (uint32_t) ins.size();
            process.audio_outputs_count = (uint32_t) outs.size();
            const bool second = ! first && waiting && position >= -preroll / 2;
            if (second) waiting = false;
            process.in_events = first ? &events.in : second ? &late.in : due ? &due->events->in : &none.in;
            process.out_events = &none.out;
            inAudioCall = true;
            if (plugin->process (plugin, &process) == CLAP_PROCESS_ERROR) result = 1;
            inAudioCall = false;
            first = false;
            if (position >= 0)
                for (long c = 0; c < channels; ++c)
                    for (long i = 0; i < n; ++i)
                        output[(size_t) ((position + i) * channels + c)] = outs[0].data32[c][i];
            position += n;
            pump (plugin);
        }
        inAudioCall = true;
        plugin->stop_processing (plugin);
        inAudioCall = false;
        plugin->deactivate (plugin);
        if (result) std::fprintf (stderr, "process failed\n");
        auto* f = result ? nullptr : std::fopen (argv[4], "wb");
        if (! f || std::fwrite (output.data(), sizeof (float), output.size(), f) != output.size()) result = 1;
        if (f && std::fclose (f)) result = 1;
    }
    plugin->destroy (plugin);
    entry->deinit();
    return result;
}
