#include "audio/FluidSynthSource.hpp"
#include "audio/OfflineMidiRenderer.hpp"
#include "audio/SoundBankManager.hpp"
#include "audio/SoundFontSource.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace prosound::audio;
using namespace prosound::core;

namespace {

void pushU32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 16) & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 24) & 0xFF));
}
void pushU16(std::vector<std::uint8_t>& v, std::uint16_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}
void pushTag(std::vector<std::uint8_t>& v, const char* tag) {
    v.insert(v.end(), tag, tag + 4);
}
void pushStr(std::vector<std::uint8_t>& v, const char* s, std::size_t fixedLen) {
    std::vector<std::uint8_t> tmp(fixedLen, 0);
    const std::size_t n = std::min(fixedLen - 1, std::strlen(s));
    std::memcpy(tmp.data(), s, n);
    v.insert(v.end(), tmp.begin(), tmp.end());
}
std::vector<std::uint8_t> makeChunk(const char* tag, const std::vector<std::uint8_t>& body) {
    std::vector<std::uint8_t> out;
    pushTag(out, tag);
    pushU32(out, static_cast<std::uint32_t>(body.size()));
    out.insert(out.end(), body.begin(), body.end());
    if (body.size() & 1) out.push_back(0);
    return out;
}
std::vector<std::uint8_t> makeList(const char* listType, const std::vector<std::vector<std::uint8_t>>& chunks) {
    std::vector<std::uint8_t> body;
    pushTag(body, listType);
    for (const auto& c : chunks) body.insert(body.end(), c.begin(), c.end());
    return makeChunk("LIST", body);
}

void writeSyntheticSf204(const std::string& path) {
    // INFO
    std::vector<std::uint8_t> ifilBody;
    pushU16(ifilBody, 2); pushU16(ifilBody, 4); // SF2.04
    std::vector<std::uint8_t> isngBody{'E','M','U','8','0','0','0',0};
    std::vector<std::uint8_t> inamBody{'S','y','n','t','h','2','4',0};
    auto infoList = makeList("INFO", {makeChunk("ifil", ifilBody), makeChunk("isng", isngBody), makeChunk("INAM", inamBody)});

    // sdta: 64-sample sine + 46 zero pad = 110 samples (16-bit smpl + 8-bit sm24)
    std::vector<std::uint8_t> smplBody, sm24Body;
    for (int i = 0; i < 110; ++i) {
        const double val = (i < 64) ? std::sin(2.0 * 3.14159265358979 * i / 64.0) * 20000.0 : 0.0;
        const std::int16_t s16 = static_cast<std::int16_t>(val);
        pushU16(smplBody, static_cast<std::uint16_t>(s16));
        sm24Body.push_back(static_cast<std::uint8_t>((i < 64) ? (i & 0xFF) : 0));
    }
    auto sdtaList = makeList("sdta", {makeChunk("smpl", smplBody), makeChunk("sm24", sm24Body)});

    // pdta
    std::vector<std::uint8_t> phdr;
    pushStr(phdr, "Excl24", 20); pushU16(phdr, 0); pushU16(phdr, 0); pushU16(phdr, 0); pushU32(phdr, 0); pushU32(phdr, 0); pushU32(phdr, 0);
    pushStr(phdr, "EOP", 20);    pushU16(phdr, 0); pushU16(phdr, 0); pushU16(phdr, 1); pushU32(phdr, 0); pushU32(phdr, 0); pushU32(phdr, 0);

    std::vector<std::uint8_t> pbag;
    pushU16(pbag, 0); pushU16(pbag, 0);
    pushU16(pbag, 1); pushU16(pbag, 0);

    std::vector<std::uint8_t> pmod(10, 0);

    std::vector<std::uint8_t> pgen;
    pushU16(pgen, 41); pushU16(pgen, 0); // instrument 0
    pushU16(pgen, 0);  pushU16(pgen, 0); // terminator

    std::vector<std::uint8_t> inst;
    pushStr(inst, "ExclInst", 20); pushU16(inst, 0);
    pushStr(inst, "EOI", 20);      pushU16(inst, 2);

    std::vector<std::uint8_t> ibag;
    pushU16(ibag, 0); pushU16(ibag, 0); // zone 0: gen 0..2, mod 0
    pushU16(ibag, 3); pushU16(ibag, 1); // zone 1: gen 3..5, mod 1
    pushU16(ibag, 6); pushU16(ibag, 1); // terminator

    // Custom modulator in zone 0: CC 1 (0x0081) -> initialAttenuation (48), amount=960 (96 dB), srcAmt=0, trans=0
    std::vector<std::uint8_t> imod;
    pushU16(imod, 0x0081); pushU16(imod, 48); pushU16(imod, 960); pushU16(imod, 0); pushU16(imod, 0);
    for (int z = 0; z < 10; ++z) imod.push_back(0); // terminator

    std::vector<std::uint8_t> igen;
    // Zone 0: key 60, exclusiveClass=1, sampleID=0 (looping)
    pushU16(igen, 43); igen.push_back(60); igen.push_back(60); // keyRange 60..60
    pushU16(igen, 54); pushU16(igen, 1);  // sampleModes = 1 (continuous loop)
    pushU16(igen, 57); pushU16(igen, 1);  // exclusiveClass = 1 (in zone 0? Wait: 3 gens!)
    // Wait: let's put sampleModes=1 in both and exclusiveClass=1 in both -> 4 gens each!
    igen.clear();
    ibag.clear();
    pushU16(ibag, 0); pushU16(ibag, 0); // zone 0: 4 gens, 1 mod
    pushU16(ibag, 4); pushU16(ibag, 1); // zone 1: 4 gens, 0 mods
    pushU16(ibag, 8); pushU16(ibag, 1); // terminator

    // Zone 0 (key 60)
    pushU16(igen, 43); igen.push_back(60); igen.push_back(60);
    pushU16(igen, 54); pushU16(igen, 1);
    pushU16(igen, 57); pushU16(igen, 1);
    pushU16(igen, 53); pushU16(igen, 0);
    // Zone 1 (key 62)
    pushU16(igen, 43); igen.push_back(62); igen.push_back(62);
    pushU16(igen, 54); pushU16(igen, 1);
    pushU16(igen, 57); pushU16(igen, 1);
    pushU16(igen, 53); pushU16(igen, 0);
    // Terminator
    pushU16(igen, 0); pushU16(igen, 0);

    std::vector<std::uint8_t> shdr;
    pushStr(shdr, "Sine24", 20);
    pushU32(shdr, 0); pushU32(shdr, 64); pushU32(shdr, 0); pushU32(shdr, 64);
    pushU32(shdr, 48000); shdr.push_back(60); shdr.push_back(0);
    pushU16(shdr, 0); pushU16(shdr, 1);
    pushStr(shdr, "EOS", 20);
    for (int z = 0; z < 26; ++z) shdr.push_back(0);

    auto pdtaList = makeList("pdta", {
        makeChunk("phdr", phdr), makeChunk("pbag", pbag), makeChunk("pmod", pmod), makeChunk("pgen", pgen),
        makeChunk("inst", inst), makeChunk("ibag", ibag), makeChunk("imod", imod), makeChunk("igen", igen),
        makeChunk("shdr", shdr)
    });

    auto sfbk = makeList("sfbk", {infoList, sdtaList, pdtaList});
    // Replace "LIST" with "RIFF"
    sfbk[0] = 'R'; sfbk[1] = 'I'; sfbk[2] = 'F'; sfbk[3] = 'F';

    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(sfbk.data()), static_cast<std::streamsize>(sfbk.size()));
}

} // namespace

int main() {
    // 1. Backend selection via SoundBankManager
    assert(SoundBankManager::isFluidSynthAvailable());
    {
        SoundBankManager mgr(48000);
        assert(mgr.preferredBackend() == Sf2Backend::TinySoundFont);
        mgr.setPreferredBackend(Sf2Backend::FluidSynth);
        assert(mgr.preferredBackend() == Sf2Backend::FluidSynth);
    }

    // 2. Reject truncated/invalid SF2 safely
    {
        const std::string badSf2 = "test_fs_truncated.sf2";
        {
            std::ofstream out(badSf2, std::ios::binary);
            out << "RIFF\x10\x00\x00\x00sfbkLIST";
        }
        FluidSynthSource badFs(48000);
        assert(!badFs.loadLibrary(badSf2));
        assert(!badFs.isLoaded());
        std::filesystem::remove(badSf2);
    }

    const std::string sf2Path = "sf2/OmegaGMGS2.sf2";
    if (std::filesystem::exists(sf2Path)) {
        FluidSynthSource fs(48000);
        assert(fs.loadLibrary(sf2Path));
        assert(fs.isLoaded());
        assert(!fs.listPatches().empty());

        // 3. Program/Bank & Channel 10 Drum Kit
        assert(fs.selectPatchOnChannel(0, MidiAddress{0, 0, 0}));
        assert(fs.selectPatchOnChannel(9, MidiAddress{1, 0, 0}));
        assert(!fs.presetNameForAddress(MidiAddress{0, 0, 0}).empty());
        assert(fs.presetNameForAddress(MidiAddress{127, 127, 127}).empty());

        // 4. NoteOn -> NoteOff, velocity 0, Sustain CC 64, CC 121 preserving Mute
        std::vector<float> buf(1024 * 2, 0.0f);
        fs.noteOn(0, 60, 0.9f);
        fs.renderAudio(buf.data(), 1024, 2);
        double peakOn = 0.0;
        for (float s : buf) {
            assert(std::isfinite(s));
            peakOn = std::max(peakOn, static_cast<double>(std::abs(s)));
        }
        assert(peakOn > 1e-4);

        fs.noteOff(0, 60);
        for (int b = 0; b < 250; ++b) fs.renderAudio(buf.data(), 1024, 2);
        double peakOff = 0.0;
        for (float s : buf) peakOff = std::max(peakOff, static_cast<double>(std::abs(s)));
        assert(peakOff < 1e-3);

        // Velocity 0 = NoteOff
        fs.noteOn(0, 60, 0.9f);
        fs.renderAudio(buf.data(), 1024, 2);
        fs.noteOn(0, 60, 0.0f);
        for (int b = 0; b < 250; ++b) fs.renderAudio(buf.data(), 1024, 2);
        double peakVel0 = 0.0;
        for (float s : buf) peakVel0 = std::max(peakVel0, static_cast<double>(std::abs(s)));
        assert(peakVel0 < 1e-3);

        // Sustain CC 64
        fs.controlChange(0, 64, 127);
        fs.noteOn(0, 60, 0.9f);
        fs.renderAudio(buf.data(), 1024, 2);
        fs.noteOff(0, 60);
        for (int b = 0; b < 30; ++b) fs.renderAudio(buf.data(), 1024, 2);
        double peakSus = 0.0;
        for (float s : buf) peakSus = std::max(peakSus, static_cast<double>(std::abs(s)));
        assert(peakSus > 1e-4);
        fs.controlChange(0, 64, 0);
        for (int b = 0; b < 250; ++b) fs.renderAudio(buf.data(), 1024, 2);
        double peakRel = 0.0;
        for (float s : buf) peakRel = std::max(peakRel, static_cast<double>(std::abs(s)));
        assert(peakRel < 1e-3);

        // CC 121 preserves Mute
        fs.setChannelMute(0, true);
        fs.controlChange(0, 121, 0);
        assert(fs.effectiveChannelVolume(0) == 0);
        fs.setChannelMute(0, false);

        // 5. Queue saturation test: 10,000 continuous CC 7/11/PitchBend floods do NOT drop NoteOff
        for (int i = 0; i < 10000; ++i) {
            fs.controlChange(0, 7, (i % 100) + 20);
            fs.controlChange(0, 11, (i % 100) + 20);
            fs.pitchBend(0, 8192 + (i % 500));
            if (i % 100 == 0) {
                fs.noteOn(0, 60, 0.7f);
                fs.noteOff(0, 60);
            }
        }
        assert(fs.droppedCommands() == 0);
        fs.renderAudio(buf.data(), 1024, 2);

        // 6. Offline WAV rendering comparison: TinySoundFont vs FluidSynth on Mexebom.mid
        const std::string midPath = "midi/Mexebom.mid";
        if (std::filesystem::exists(midPath)) {
            MidiFilePlayer pTsf;
            assert(pTsf.loadFile(midPath));
            SoundFontSource tsfSrc(48000);
            assert(tsfSrc.loadLibrary(sf2Path));
            const std::string wavTsf = "test_mexebom_tsf.wav";
            const auto stTsf = OfflineMidiRenderer::renderToWav(pTsf, tsfSrc, wavTsf, 48000, 3.0);
            assert(stTsf.success && stTsf.allFinite);
            assert(stTsf.droppedCommands == 0);
            assert(stTsf.peak > 0.01 && stTsf.rms > 0.001);

            MidiFilePlayer pFs;
            assert(pFs.loadFile(midPath));
            FluidSynthSource fsSrc(48000);
            assert(fsSrc.loadLibrary(sf2Path));
            const std::string wavFs = "test_mexebom_fs.wav";
            const auto stFs = OfflineMidiRenderer::renderToWav(pFs, fsSrc, wavFs, 48000, 3.0);
            assert(stFs.success && stFs.allFinite);
            assert(stFs.droppedCommands == 0);
            assert(stFs.peak > 0.01 && stFs.rms > 0.001);

            std::cout << "Offline WAV comparison (3.0s Mexebom.mid): "
                      << "TSF peak=" << stTsf.peak << " rms=" << stTsf.rms
                      << " | FluidSynth peak=" << stFs.peak << " rms=" << stFs.rms << "\n";

            std::filesystem::remove(wavTsf);
            std::filesystem::remove(wavFs);
        }
    }

    // 7. Synthetic SF2.04 tests: sm24 (24-bit), Custom Modulator (CC 1 -> Attenuation), Exclusive Class
    {
        const std::string synPath = "test_synth24.sf2";
        writeSyntheticSf204(synPath);
        FluidSynthSource syn(48000);
        assert(syn.loadLibrary(synPath));
        assert(syn.selectPatchOnChannel(0, MidiAddress{0, 0, 0}));

        // 7a. sm24 renders finite non-zero audio
        std::vector<float> buf(1024 * 2, 0.0f);
        syn.noteOn(0, 60, 1.0f);
        syn.renderAudio(buf.data(), 1024, 2);
        double peakUnmod = 0.0;
        for (float s : buf) {
            assert(std::isfinite(s));
            peakUnmod = std::max(peakUnmod, static_cast<double>(std::abs(s)));
        }
        assert(peakUnmod > 1e-3);

        // 7b. Custom Modulator: CC 1 = 127 attenuates key 60 heavily
        syn.controlChange(0, 1, 127);
        for (int b = 0; b < 10; ++b) syn.renderAudio(buf.data(), 1024, 2);
        double peakMod = 0.0;
        for (float s : buf) peakMod = std::max(peakMod, static_cast<double>(std::abs(s)));
        assert(peakMod < peakUnmod * 0.2);

        // 7c. Exclusive Class: key 62 cuts off looping key 60; noteOff(62) leaves silence
        syn.controlChange(0, 1, 0);
        syn.noteOff(0, 60);
        for (int b = 0; b < 20; ++b) syn.renderAudio(buf.data(), 1024, 2);
        syn.noteOn(0, 60, 1.0f);
        syn.renderAudio(buf.data(), 1024, 2);
        syn.noteOn(0, 62, 1.0f); // cuts off key 60 via exclusiveClass=1
        syn.renderAudio(buf.data(), 1024, 2);
        syn.noteOff(0, 62);
        for (int b = 0; b < 50; ++b) syn.renderAudio(buf.data(), 1024, 2);
        double peakAfterExcl = 0.0;
        for (float s : buf) peakAfterExcl = std::max(peakAfterExcl, static_cast<double>(std::abs(s)));
        assert(peakAfterExcl < 1e-3);

        std::filesystem::remove(synPath);
    }

    std::cout << "FluidSynthTests passed!\n";
    return 0;
}
