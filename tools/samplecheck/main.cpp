// samplecheck: gives a real FL generator a sample the ways a user can, inside the actual Fruitcase plugin, and checks that
// the saved project still plays it after the file is gone. Usage: samplecheck [PluginId] [audio file ...]
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "state/Flbr.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <windows.h>
#include <ole2.h>
#include <shlobj.h>

#include <cstdio>

using namespace fruitcase;

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    std::fflush (stdout);
    failures += ok ? 0 : 1;
}

static void pump (int ms) // timers and messages run, as in a DAW
{
    const auto end = GetTickCount64() + (ULONGLONG) ms;
    while (GetTickCount64() < end)
    {
        MSG m;
        while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageW (&m); }
        Sleep (5);
    }
}

// Closes a message box of the FL plugin: Wave Traveller shows one for a file it can't read.
static void CALLBACK answerMessageBox (HWND, UINT, UINT_PTR, DWORD)
{
    for (HWND box = nullptr; (box = FindWindowExW (nullptr, box, L"#32770", nullptr)) != nullptr;)
    {
        DWORD process = 0;
        GetWindowThreadProcessId (box, &process);
        if (process == GetCurrentProcessId()) PostMessageW (box, WM_CLOSE, 0, 0);
    }
}

// Loudness of one second of a note.
static float play (FruitcaseProcessor& p)
{
    float peak = 0.0f;
    for (int b = 0; b < 86; ++b)
    {
        juce::AudioBuffer<float> audio (juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 512);
        audio.clear();
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        if (b == 70) midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        p.processBlock (audio, midi);
        peak = juce::jmax (peak, audio.getMagnitude (0, 512));
    }
    return peak;
}

static bool pick (FruitcaseProcessor& p, const juce::String& id)
{
    for (const auto& e : p.getAvailablePlugins())
        if (juce::String (e.id) == id) return p.loadPlugin (e);
    return false;
}

struct DroppedFiles final : IDataObject
{
    explicit DroppedFiles (const juce::String& p) : path (p.toWideCharPointer()) {}
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        *out = id == __uuidof (IUnknown) || id == __uuidof (IDataObject) ? this : nullptr;
        return *out != nullptr ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetData (FORMATETC* f, STGMEDIUM* m) override
    {
        if (QueryGetData (f) != S_OK) return DV_E_FORMATETC;
        const size_t bytes = sizeof (DROPFILES) + (path.size() + 2) * sizeof (wchar_t);
        m->tymed = TYMED_HGLOBAL;
        m->pUnkForRelease = nullptr;
        m->hGlobal = GlobalAlloc (GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
        auto* d = static_cast<DROPFILES*> (GlobalLock (m->hGlobal));
        d->pFiles = sizeof (DROPFILES);
        d->fWide = TRUE;
        std::memcpy (d + 1, path.c_str(), path.size() * sizeof (wchar_t));
        GlobalUnlock (m->hGlobal);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE QueryGetData (FORMATETC* f) override { return f->cfFormat == CF_HDROP && (f->tymed & TYMED_HGLOBAL) ? S_OK : DV_E_FORMATETC; }
    HRESULT STDMETHODCALLTYPE GetDataHere (FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc (FORMATETC*, FORMATETC*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetData (FORMATETC*, STGMEDIUM*, BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc (DWORD, IEnumFORMATETC** e) override
    {
        FORMATETC f { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        return SHCreateStdEnumFmtEtc (1, &f, e);
    }
    HRESULT STDMETHODCALLTYPE DAdvise (FORMATETC*, DWORD, IAdviseSink*, DWORD*) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE DUnadvise (DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise (IEnumSTATDATA**) override { return OLE_E_ADVISENOTSUPPORTED; }
    std::wstring path;
};

// Drops a file in the middle of the window, as Windows does: the target is the window there or its nearest parent that has one.
static bool dropInMiddle (juce::Component& editor, const juce::File& file)
{
    const HWND top = (HWND) editor.getWindowHandle();
    RECT r {};
    GetWindowRect (top, &r);
    const POINT at { (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
    HWND h = top;
    for (;;)
    {
        POINT p = at;
        ScreenToClient (h, &p);
        const HWND child = ChildWindowFromPointEx (h, p, CWP_SKIPINVISIBLE);
        if (child == nullptr || child == h) break;
        h = child;
    }
    wchar_t name[64] {};
    GetClassNameW (h, name, 64);
    IDropTarget* target = nullptr;
    HWND owner = h;
    for (; owner != nullptr && target == nullptr; owner = target == nullptr ? GetAncestor (owner, GA_PARENT) : owner)
        target = (IDropTarget*) GetPropW (owner, L"OleDropTargetInterface");
    std::printf ("      dropped on a %ls, taken by %s\n", name, target == nullptr ? "nobody" : owner == top || GetPropW (top, L"OleDropTargetInterface") == target ? "Fruitcase" : "the plugin");
    if (target == nullptr) return false;
    DroppedFiles data (file.getFullPathName());
    DWORD effect = DROPEFFECT_COPY;
    const POINTL p { at.x, at.y };
    target->DragEnter (&data, MK_LBUTTON, p, &effect);
    effect = DROPEFFECT_COPY;
    target->DragOver (MK_LBUTTON, p, &effect);
    effect = DROPEFFECT_COPY;
    target->Drop (&data, 0, p, &effect);
    pump (300);
    return true;
}

// Names the place of a fault.
static LONG WINAPI report (EXCEPTION_POINTERS* e)
{
    CONTEXT c = *e->ContextRecord;
    std::printf ("FAULT 0x%08lx\n", e->ExceptionRecord->ExceptionCode);
    for (int f = 0; f < 16 && c.Rip != 0; ++f)
    {
        HMODULE m = nullptr;
        char n[MAX_PATH] {};
        GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) c.Rip, &m);
        if (m != nullptr) GetModuleFileNameA (m, n, MAX_PATH);
        std::printf ("    #%d %s+0x%llx\n", f, n, (unsigned long long) (c.Rip - (DWORD64) m));
        DWORD64 base = 0, frame = 0;
        void* data = nullptr;
        if (auto* fe = RtlLookupFunctionEntry (c.Rip, &base, nullptr)) RtlVirtualUnwind (UNW_FLAG_NHANDLER, base, c.Rip, fe, &c, &data, &frame, nullptr);
        else { c.Rip = *(DWORD64*) c.Rsp; c.Rsp += 8; }
    }
    std::fflush (stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main (int argc, char** argv)
{
    SetUnhandledExceptionFilter (report);
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String id = "Fruity Granulizer";
    std::vector<juce::File> files;
    for (int i = 1; i < argc; ++i)
        if (i == 1) id = argv[i];
        else files.push_back (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i]));

    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile (juce::String (L"Fruitcase samples \u00fc \u97f3") + juce::String (GetCurrentProcessId()));
    folder.createDirectory();
    const auto tone = folder.getChildFile (juce::String (L"T\u00f6ne \u97f3.wav")); // a name the Windows code page can't hold
    {
        juce::AudioBuffer<float> sine (1, 44100);
        for (int i = 0; i < 44100; ++i) sine.setSample (0, i, 0.5f * std::sin ((float) i * 0.0626f));
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> out = tone.createOutputStream();
        if (auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (16)))
            w->writeFromAudioSampleBuffer (sine, 0, 44100);
    }
    if (files.empty()) files.push_back (tone);

    {
        FruitcaseProcessor p;
        p.prepareToPlay (44100.0, 512);
        if (! pick (p, id)) { std::printf ("could not load %s: %s\n", id.toRawUTF8(), p.getStatusText().toRawUTF8()); return 2; }
        std::printf ("      status: %s\n", p.getStatusText().toRawUTF8());
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        editor->setTopLeftPosition (-4000, -4000);
        editor->addToDesktop (0);
        editor->setVisible (true);
        pump (1000);
        std::printf ("      without a sample: peak %.4f\n", play (p));

        for (const auto& f : files)
        {
            check (dropInMiddle (*editor, f), "a file can be dropped on the window");
            check (play (p) > 0.01f, "it plays after dropping " + f.getFileName() + " (" + p.getStatusText() + ")");
        }
        if (p.takesSample() && p.getSampleName().isNotEmpty() && p.loadPreset (0))
            check (play (p) > 0.01f && p.getSampleName().isNotEmpty(), "the sample stays when a preset is loaded, as in FL");
        juce::MemoryBlock blob;
        p.getStateInformation (blob);
        const auto s = state::read (static_cast<const std::uint8_t*> (blob.getData()), blob.getSize());
        check (s && s->samples.size() == 1 && s->samples[0].file && (juce::int64) s->samples[0].file->size() == files.back().getSize(),
               "the project holds the audio file (" + juce::String ((int) blob.getSize()) + " bytes)");
        const float before = play (p);

        if (files.back() == tone) tone.deleteFile();
        for (double rate : { 44100.0, 48000.0 })
        {
            FruitcaseProcessor reopened;
            reopened.prepareToPlay (44100.0, 512);
            reopened.setStateInformation (blob.getData(), (int) blob.getSize());
            if (rate != 44100.0) reopened.prepareToPlay (rate, 512);
            const float after = play (reopened);
            check (std::abs (after - before) < 0.1f * before, "reopened at " + juce::String (rate) + " Hz it sounds as loud as before (" + juce::String (before, 3) + ", " + juce::String (after, 3) + ")");
            juce::MemoryBlock again;
            reopened.getStateInformation (again);
            const auto r = state::read (static_cast<const std::uint8_t*> (again.getData()), again.getSize());
            check (r && s && r->samples.size() == 1 && r->samples[0].file && *r->samples[0].file == *s->samples[0].file, "and saving again keeps the audio");
        }

        if (auto* h = p.getHosted(); h->numParams() > 1)
        {
            const auto wheel = [&] (int value) {
                juce::AudioBuffer<float> audio (juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 512);
                juce::MidiBuffer midi;
                midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, value), 0);
                p.processBlock (audio, midi);
                pump (150);
            };
            const auto slotsUsed = [&] {
                juce::MemoryBlock b;
                p.getStateInformation (b);
                const auto now = state::read (static_cast<const std::uint8_t*> (b.getData()), b.getSize());
                return std::pair { now ? now->paramMap : std::vector<std::int32_t> {}, now ? now->modWheelParam : -2 };
            };
            const float untouched = h->paramNormalized (1);
            wheel (100);
            check (h->paramNormalized (1) == untouched, "the mod wheel moves nothing until a knob is chosen");
            p.setModWheelParam (1);
            const auto before = slotsUsed();
            wheel (127);
            const float top = h->paramNormalized (1);
            wheel (0);
            check (top > 0.99f && h->paramNormalized (1) < 0.01f, "the mod wheel moves " + p.getKnobName (1));
            check (slotsUsed().first == before.first && before.second == 1, "without using up an automation slot, and the choice is saved");
            h->setParamNormalized (1, 0.7f); // a switch takes this as on
            const float moved = h->paramNormalized (1);
            wheel (0);
            check (moved > 0.5f && std::abs (h->paramNormalized (1) - moved) < 0.01f, "a repeated wheel position changes nothing");
        }

        const int wheelKnob = p.getModWheelParam();
        p.getHosted()->simulateCrash();
        pump (100);
        check (p.reloadCrashed() && play (p) > 0.01f, "it still plays after a crash and Reload");
        check (p.getModWheelParam() == wheelKnob, "and the mod wheel still moves the same knob");
        if (p.takesSample() && p.getSampleName().isNotEmpty())
        {
            p.removeSample();
            check (p.getSampleName().isEmpty() && ! p.hasCrashed(), "the sample can be removed");
        }
        const auto text = folder.getChildFile ("not audio.wav");
        text.replaceWithText ("hello");
        const auto answering = SetTimer (nullptr, 0, 200, answerMessageBox);
        p.dropFile (text);
        KillTimer (nullptr, answering);
        check (! p.hasCrashed(), "a file that isn't audio does no harm (" + p.getStatusText() + ")");
        editor.reset();
        pump (100);
    }
    folder.deleteRecursively();
    std::printf ("result: %s\n", failures == 0 ? "ok" : "FAILED");
    return failures == 0 ? 0 : 1;
}
