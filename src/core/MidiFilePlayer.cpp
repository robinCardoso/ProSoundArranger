#include "core/MidiFilePlayer.hpp"

#include <algorithm>
#include <fstream>

namespace prosound::core {

namespace {

std::uint32_t readBE32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::uint16_t readBE16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

std::uint32_t readVLQ(const std::uint8_t* data, std::size_t size, std::size_t& pos) {
    std::uint32_t val = 0;
    for (int i = 0; i < 4 && pos < size; ++i) {
        const std::uint8_t b = data[pos++];
        val = (val << 7) | (b & 0x7F);
        if ((b & 0x80) == 0) break;
    }
    return val;
}

struct RawTickEvent {
    std::uint64_t tick{0};
    std::size_t order{0};
    bool isTempo{false};
    std::uint32_t usPerQuarter{500000};
    MidiFileEvent ev{};
};

} // namespace

bool MidiFilePlayer::loadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;

    const auto fileSize = static_cast<std::size_t>(in.tellg());
    if (fileSize < 14) return false;
    in.seekg(0, std::ios::beg);

    std::vector<std::uint8_t> buf(fileSize);
    if (!in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(fileSize))) {
        return false;
    }

    if (buf[0] != 'M' || buf[1] != 'T' || buf[2] != 'h' || buf[3] != 'd') return false;
    const std::uint32_t hdrLen = readBE32(&buf[4]);
    if (hdrLen < 6 || 8 + hdrLen > fileSize) return false;

    const std::uint16_t numTracks = readBE16(&buf[10]);
    const std::uint16_t division = readBE16(&buf[12]);
    if ((division & 0x8000) != 0 || division == 0) return false; // PPQN only
    const double ppqn = static_cast<double>(division);

    std::size_t pos = 8 + hdrLen;
    std::vector<RawTickEvent> raw;
    std::string collectedLyrics;
    std::size_t seqOrder = 0;

    for (std::uint16_t t = 0; t < numTracks && pos + 8 <= fileSize; ++t) {
        if (buf[pos] != 'M' || buf[pos + 1] != 'T' || buf[pos + 2] != 'r' || buf[pos + 3] != 'k') {
            break;
        }
        const std::uint32_t trkLen = readBE32(&buf[pos + 4]);
        pos += 8;
        const std::size_t trkEnd = std::min(pos + trkLen, fileSize);

        std::uint64_t tick = 0;
        std::uint8_t runningStatus = 0;

        while (pos < trkEnd) {
            tick += readVLQ(buf.data(), trkEnd, pos);
            if (pos >= trkEnd) break;

            std::uint8_t status = buf[pos];
            if ((status & 0x80) == 0) {
                if (runningStatus == 0) break;
                status = runningStatus;
            } else {
                ++pos;
                if (status < 0xF0) {
                    runningStatus = status;
                }
            }

            if (status == 0xFF) {
                if (pos >= trkEnd) break;
                const std::uint8_t metaType = buf[pos++];
                const std::uint32_t len = readVLQ(buf.data(), trkEnd, pos);
                const std::size_t dataEnd = std::min(pos + len, trkEnd);
                if (metaType == 0x51 && dataEnd - pos >= 3) {
                    const std::uint32_t us = (static_cast<std::uint32_t>(buf[pos]) << 16) |
                                             (static_cast<std::uint32_t>(buf[pos + 1]) << 8) |
                                             static_cast<std::uint32_t>(buf[pos + 2]);
                    RawTickEvent te;
                    te.tick = tick;
                    te.order = seqOrder++;
                    te.isTempo = true;
                    te.usPerQuarter = us > 0 ? us : 500000;
                    raw.push_back(te);
                } else if ((metaType == 0x05 || metaType == 0x01) && dataEnd > pos) {
                    collectedLyrics.append(reinterpret_cast<const char*>(&buf[pos]), dataEnd - pos);
                }
                pos = dataEnd;
                if (metaType == 0x2F) break;
            } else if (status == 0xF0 || status == 0xF7) {
                const std::uint32_t len = readVLQ(buf.data(), trkEnd, pos);
                pos = std::min(pos + len, trkEnd);
            } else {
                const std::uint8_t type = status & 0xF0;
                const std::uint8_t ch = status & 0x0F;
                if (pos >= trkEnd) break;
                const std::uint8_t d1 = buf[pos++];
                std::uint8_t d2 = 0;
                if (type != 0xC0 && type != 0xD0) {
                    if (pos >= trkEnd) break;
                    d2 = buf[pos++];
                }

                RawTickEvent re;
                re.tick = tick;
                re.order = seqOrder++;
                re.ev.channel = ch;
                re.ev.data1 = d1;
                re.ev.data2 = d2;

                if (type == 0x80 || (type == 0x90 && d2 == 0)) {
                    re.ev.type = MidiFileEventType::NoteOff;
                    raw.push_back(re);
                } else if (type == 0x90) {
                    re.ev.type = MidiFileEventType::NoteOn;
                    raw.push_back(re);
                } else if (type == 0xB0) {
                    re.ev.type = MidiFileEventType::ControlChange;
                    raw.push_back(re);
                } else if (type == 0xC0) {
                    re.ev.type = MidiFileEventType::ProgramChange;
                    raw.push_back(re);
                } else if (type == 0xE0) {
                    re.ev.type = MidiFileEventType::PitchBend;
                    re.ev.pitch14 = static_cast<std::uint16_t>(d1 | (static_cast<std::uint16_t>(d2) << 7));
                    raw.push_back(re);
                }
            }
        }
        pos = trkEnd;
    }

    std::stable_sort(raw.begin(), raw.end(), [](const RawTickEvent& a, const RawTickEvent& b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        return a.order < b.order;
    });

    {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.clear();
        double curSec = 0.0;
        std::uint64_t lastTick = 0;
        std::uint32_t curUsPerQuarter = 500000;
        int initialBpm = 120;
        bool gotTempo = false;

        for (const auto& r : raw) {
            const std::uint64_t dt = r.tick - lastTick;
            curSec += (static_cast<double>(dt) / ppqn) * (static_cast<double>(curUsPerQuarter) / 1000000.0);
            lastTick = r.tick;
            if (r.isTempo) {
                curUsPerQuarter = r.usPerQuarter;
                if (!gotTempo && curUsPerQuarter > 0) {
                    initialBpm = static_cast<int>(60000000 / curUsPerQuarter);
                    gotTempo = true;
                }
            } else {
                MidiFileEvent ev = r.ev;
                ev.timeSeconds = curSec;
                events_.push_back(ev);
            }
        }

        cursor_ = 0;
        currentTime_ = 0.0;
        duration_ = curSec;
        bpm_ = initialBpm;
        playing_ = false;
        lyrics_ = std::move(collectedLyrics);
        return !events_.empty();
    }
}

void MidiFilePlayer::unload() {
    std::lock_guard<std::mutex> lock(mutex_);
    events_.clear();
    cursor_ = 0;
    currentTime_ = 0.0;
    duration_ = 0.0;
    bpm_ = 120;
    playing_ = false;
    lyrics_.clear();
}

void MidiFilePlayer::play() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!events_.empty()) {
        playing_ = true;
    }
}

void MidiFilePlayer::pause() {
    std::lock_guard<std::mutex> lock(mutex_);
    playing_ = false;
}

void MidiFilePlayer::stop(const EventCallback& allNotesOffCb) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        playing_ = false;
        currentTime_ = 0.0;
        cursor_ = 0;
    }
    if (allNotesOffCb) {
        for (std::uint8_t ch = 0; ch < 16; ++ch) {
            allNotesOffCb(MidiFileEvent{0.0, MidiFileEventType::ControlChange, ch, 64, 0, 8192});
            allNotesOffCb(MidiFileEvent{0.0, MidiFileEventType::ControlChange, ch, 123, 0, 8192});
        }
    }
}

void MidiFilePlayer::seek(double seconds, const EventCallback& allNotesOffCb) {
    std::vector<MidiFileEvent> toDispatch;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const double clamped = std::clamp(seconds, 0.0, duration_);
        if (allNotesOffCb) {
            for (std::uint8_t ch = 0; ch < 16; ++ch) {
                toDispatch.push_back(MidiFileEvent{clamped, MidiFileEventType::ControlChange, ch, 64, 0, 8192});
                toDispatch.push_back(MidiFileEvent{clamped, MidiFileEventType::ControlChange, ch, 123, 0, 8192});
            }
        }
        currentTime_ = clamped;
        cursor_ = 0;

        int lastProg[16];
        std::fill(std::begin(lastProg), std::end(lastProg), -1);
        int lastCc[16][128];
        for (int ch = 0; ch < 16; ++ch) {
            std::fill(std::begin(lastCc[ch]), std::end(lastCc[ch]), -1);
        }
        std::uint16_t lastPitch[16];
        std::fill(std::begin(lastPitch), std::end(lastPitch), 8192);
        bool hasPitch[16]{};

        while (cursor_ < events_.size() && events_[cursor_].timeSeconds < currentTime_) {
            const auto& ev = events_[cursor_];
            if (ev.channel < 16) {
                if (ev.type == MidiFileEventType::ProgramChange) {
                    lastProg[ev.channel] = ev.data1;
                } else if (ev.type == MidiFileEventType::ControlChange && ev.data1 < 128) {
                    lastCc[ev.channel][ev.data1] = ev.data2;
                } else if (ev.type == MidiFileEventType::PitchBend) {
                    lastPitch[ev.channel] = ev.pitch14;
                    hasPitch[ev.channel] = true;
                }
            }
            ++cursor_;
        }

        if (allNotesOffCb) {
            for (std::uint8_t ch = 0; ch < 16; ++ch) {
                if (lastProg[ch] >= 0) {
                    toDispatch.push_back(MidiFileEvent{clamped, MidiFileEventType::ProgramChange, ch, static_cast<std::uint8_t>(lastProg[ch]), 0, 8192});
                }
                for (int cc : {0, 32, 7, 10, 11, 64}) {
                    if (lastCc[ch][cc] >= 0) {
                        toDispatch.push_back(MidiFileEvent{clamped, MidiFileEventType::ControlChange, ch, static_cast<std::uint8_t>(cc), static_cast<std::uint8_t>(lastCc[ch][cc]), 8192});
                    }
                }
                if (hasPitch[ch]) {
                    toDispatch.push_back(MidiFileEvent{clamped, MidiFileEventType::PitchBend, ch, 0, 0, lastPitch[ch]});
                }
            }
        }
    }
    if (allNotesOffCb) {
        for (const auto& ev : toDispatch) {
            allNotesOffCb(ev);
        }
    }
}

void MidiFilePlayer::advanceFrames(std::uint64_t frameCount, std::uint32_t sampleRate, const EventCallback& cb) {
    if (sampleRate == 0 || frameCount == 0) return;
    advance(static_cast<double>(frameCount) / static_cast<double>(sampleRate), cb);
}

void MidiFilePlayer::advance(double deltaSeconds, const EventCallback& cb) {
    if (deltaSeconds <= 0.0) return;
    std::vector<MidiFileEvent> toDispatch;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!playing_ || events_.empty()) return;

        currentTime_ += deltaSeconds;
        while (cursor_ < events_.size() && events_[cursor_].timeSeconds <= currentTime_) {
            if (cb) {
                toDispatch.push_back(events_[cursor_]);
            }
            ++cursor_;
        }
        if (cursor_ >= events_.size()) {
            playing_ = false;
        }
    }
    if (cb) {
        for (const auto& ev : toDispatch) {
            cb(ev);
        }
    }
}

bool MidiFilePlayer::isLoaded() const { std::lock_guard<std::mutex> lock(mutex_); return !events_.empty(); }
bool MidiFilePlayer::isPlaying() const { std::lock_guard<std::mutex> lock(mutex_); return playing_; }
double MidiFilePlayer::currentTimeSeconds() const { std::lock_guard<std::mutex> lock(mutex_); return currentTime_; }
double MidiFilePlayer::durationSeconds() const { std::lock_guard<std::mutex> lock(mutex_); return duration_; }
int MidiFilePlayer::bpm() const { std::lock_guard<std::mutex> lock(mutex_); return bpm_; }
std::string MidiFilePlayer::lyricsText() const { std::lock_guard<std::mutex> lock(mutex_); return lyrics_; }
std::size_t MidiFilePlayer::eventCount() const { std::lock_guard<std::mutex> lock(mutex_); return events_.size(); }

std::array<InitialChannelState, 16> MidiFilePlayer::initialChannelStates() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::array<InitialChannelState, 16> states{};
    std::array<bool, 16> gotVol{};
    std::array<bool, 16> gotProg{};
    for (const auto& ev : events_) {
        if (ev.channel >= 16) continue;
        const std::size_t ch = ev.channel;
        if (ev.type == MidiFileEventType::ControlChange) {
            if (ev.data1 == 7 && !gotVol[ch]) {
                states[ch].volume = ev.data2;
                gotVol[ch] = true;
            } else if (ev.data1 == 0 && !gotProg[ch]) {
                states[ch].msb = ev.data2;
            } else if (ev.data1 == 32 && !gotProg[ch]) {
                states[ch].lsb = ev.data2;
            }
        } else if (ev.type == MidiFileEventType::ProgramChange && !gotProg[ch]) {
            states[ch].program = ev.data1;
            gotProg[ch] = true;
        }
    }
    return states;
}

} // namespace prosound::core
