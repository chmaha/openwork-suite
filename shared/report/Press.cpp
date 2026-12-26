#include "Press.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

// Files

Desk::~Desk()
{
    quit = true;
    pool.removeAllJobs (true, 10000);
}

bool Desk::start (const juce::StringArray& files)
{
    if (working()) return false;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    for (const auto& f : files)
    {
        auto job = std::make_unique<Job>();
        job->name = juce::File (f).getFileNameWithoutExtension();
        job->in.reset (formats.createReaderFor (juce::File (f)));
        if (job->in != nullptr && job->in->sampleRate >= 8000 && job->in->numChannels > 0)
        {
            const int channels = (int) job->in->numChannels;
            auto set = job->in->getChannelLayout();
            if (channels <= 2 || set.isDiscreteLayout()) set = juce::AudioChannelSet::canonicalChannelSet (channels);
            job->meter.reset (dynamic_cast<Studio*> (createPluginFilter()));
            job->meter->onlyMeasure();
            auto layout = job->meter->getBusesLayout();
            layout.inputBuses.getReference (0) = layout.outputBuses.getReference (0) = set;
            job->meter->setNonRealtime (true);
            if (job->meter->setBusesLayout (layout)) job->meter->prepareToPlay (job->in->sampleRate, 4096);
            else job->meter.reset();
        }
        jobs.push_back (std::move (job));
    }
    for (auto& job : jobs)
    {
        if (job->meter == nullptr) { job->done = true; continue; }
        pool.addJob ([this, j = job.get()] { measure (*j); j->done = true; });
    }
    return ! jobs.empty();
}

void Desk::measure (Job& job)
{
    constexpr int block = 4096;
    const int channels = (int) job.in->numChannels;
    juce::AudioBuffer<float> b (channels, block);
    juce::MidiBuffer none;
    for (juce::int64 from = 0; from < job.in->lengthInSamples; from += block)
    {
        if (quit) return;
        const int n = (int) std::min<juce::int64> (block, job.in->lengthInSamples - from);
        b.setSize (channels, n, false, false, true);
        if (! job.in->read (b.getArrayOfWritePointers(), channels, from, n)) return;
        job.meter->processBlock (b, none);
    }
    job.meter->close();
    job.piece = job.meter->piece (job.name);
    job.piece.seconds = (double) job.in->lengthInSamples / job.in->sampleRate;
    job.good = job.in->lengthInSamples > 0;
}

bool Desk::ready() const { return done() == all() && pool.getNumJobs() == 0; }
int Desk::done() const { return (int) std::count_if (jobs.begin(), jobs.end(), [] (const auto& j) { return j->done.load(); }); }

std::vector<Piece> Desk::collect (juce::StringArray& failed)
{
    std::vector<Piece> all;
    for (auto& j : std::exchange (jobs, {}))
        if (j->good) all.push_back (std::move (j->piece));
        else failed.add (j->name);
    return all;
}

// Report

void Press::offer (juce::PopupMenu& m)
{
    const char* names[] { "Save as PDF...", "Open as web page", "Save as plain text...", "Save all three..." };
    const bool heard = studio.dynamics.loud.whole > -70;
    m.addSectionHeader (heard ? "What was played, " + clockTime (studio.dynamics.loud.seconds) : juce::String ("What was played: nothing yet"));
    for (int i = 0; i < 4; ++i) m.addItem (names[i], heard, false, [this, i] { save (i, false); });
    m.addSectionHeader ("Files you choose");
    for (int i = 0; i < 4; ++i) m.addItem (i == Paperwork::page ? "Open as web page..." : names[i], [this, i] { save (i, true); });
}

void Press::follow (juce::TextButton& button)
{
    if (desk.working() && desk.ready())
    {
        juce::StringArray failed;
        auto pieces = desk.collect (failed);
        finish (std::move (pieces), failed);
    }
    button.setButtonText (desk.working() ? juce::String (desk.done()) + " of " + juce::String (desk.all()) : juce::String ("Report"));
    button.setEnabled (! desk.working());
}

void Press::save (int kind, bool files)
{
    format = kind;
    const auto ask = [this] (const juce::String& start, std::function<void()> then)
    {
        heading = start;
        if (format == Paperwork::page) return then();
        const juce::String ending = Paperwork::endings[format < Paperwork::kinds ? format : 0];
        chooser = std::make_unique<juce::FileChooser> ("Save the report. Its name becomes the title", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::File::createLegalFileName (start) + ending), "*" + ending);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this, ending, then] (const juce::FileChooser& c)
        {
            if (c.getResult() == juce::File()) return;
            goesTo = c.getResult().hasFileExtension (ending) ? c.getResult() : c.getResult().getSiblingFile (c.getResult().getFileName() + ending);
            heading = goesTo.getFileNameWithoutExtension();
            then();
        });
    };
    if (! files) return ask ("Loudness report " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d"), [this] { finish ({ studio.piece ("What was played") }, {}); });
    chooser = std::make_unique<juce::FileChooser> ("Files to measure", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [this, ask] (const juce::FileChooser& c)
    {
        juce::StringArray all;
        for (const auto& f : c.getResults()) all.add (f.getFullPathName());
        if (all.isEmpty()) return;
        all.sortNatural();
        const auto name = all.size() == 1 ? juce::File (all[0]).getFileNameWithoutExtension() : juce::File (all[0]).getParentDirectory().getFileName();
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<juce::Component> (&owner), this, ask, all, name] { if (safe != nullptr) ask (name, [safe, this, all] { if (safe != nullptr) desk.start (all); }); });
    });
}

void Press::finish (std::vector<Piece> pieces, const juce::StringArray& failed)
{
    const juce::String missing = failed.isEmpty() ? juce::String() : " Could not read " + failed.joinIntoString (", ") + ".";
    if (pieces.empty()) return tell ("No report." + missing);
    const auto r = report (std::move (pieces), heading);
    if (format == Paperwork::page)
    {
        const auto file = r.pass (juce::File::getSpecialLocation (juce::File::tempDirectory));
        tell ((file == juce::File() ? juce::String ("Could not write the report.") : browse (file) ? juce::String ("The report opens in your browser. Save it there to keep it.") : "Could not open a browser. The report is in " + file.getFullPathName() + ".") + missing);
        return;
    }
    bool good = true;
    for (int k = 0; k < Paperwork::kinds; ++k)
    {
        if (format != k && format != Paperwork::kinds) continue;
        auto file = goesTo.withFileExtension (Paperwork::endings[k]);
        if (format == Paperwork::kinds && k > 0) file = file.getNonexistentSibling();
        good = r.write ((Paperwork::Kind) k, file) && good;
    }
    tell ((good ? "Report saved in " + goesTo.getParentDirectory().getFileName() + "." : juce::String ("Could not save the report there.")) + missing);
}
