#pragma once
#include <cstdint>
#include <cmath>
#include <QString>

// Time on the timeline is stored in microseconds (int64) to avoid float drift.
using Time = int64_t;
constexpr Time kSecond = 1000000;

struct Rational {
    int num = 60;
    int den = 1;
    double value() const { return den ? double(num) / den : 0.0; }
    bool operator==(const Rational& o) const { return num == o.num && den == o.den; }
};

inline double toSeconds(Time t) { return double(t) / kSecond; }
inline Time fromSeconds(double s) { return Time(std::llround(s * kSecond)); }

// Frame <-> time helpers for a given frame rate
inline int64_t timeToFrame(Time t, Rational fps) {
    return int64_t(std::floor((double(t) + 0.5) * fps.num / (double(fps.den) * kSecond)));
}
inline Time frameToTime(int64_t f, Rational fps) {
    return Time(std::llround(double(f) * fps.den * kSecond / fps.num));
}
inline Time snapToFrame(Time t, Rational fps) {
    double f = std::round(double(t) * fps.num / (double(fps.den) * kSecond));
    return Time(std::llround(f * fps.den * kSecond / fps.num));
}

// VEGAS-style timecode: HH:MM:SS;FF
inline QString formatTimecode(Time t, Rational fps) {
    bool neg = t < 0;
    if (neg) t = -t;
    int ifps = int(std::lround(fps.value()));
    if (ifps <= 0) ifps = 30;
    int64_t frames = timeToFrame(t, fps);
    int64_t totalSec = frames / ifps;
    int ff = int(frames % ifps);
    int ss = int(totalSec % 60);
    int mm = int((totalSec / 60) % 60);
    int hh = int(totalSec / 3600);
    return QString("%1%2:%3:%4;%5").arg(neg ? "-" : "")
        .arg(hh, 2, 10, QChar('0')).arg(mm, 2, 10, QChar('0'))
        .arg(ss, 2, 10, QChar('0')).arg(ff, 2, 10, QChar('0'));
}
