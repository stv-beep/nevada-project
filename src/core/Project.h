#pragma once
#include "core/Types.h"
#include <QString>
#include <QJsonObject>
#include <QColor>
#include <vector>
#include <map>
#include <array>
#include <memory>
#include <optional>

enum class TrackType { Video, Audio };

struct MediaInfo {
    int id = 0;
    QString path;
    QString proxyPath; // Only set on the preview snapshot. Never serialized.
    QString videoPath() const { return proxyPath.isEmpty() ? path : proxyPath; }
    bool hasVideo = false;
    bool hasAudio = false;
    bool isImage = false;
    bool hasVideoOrientation = false;
    Time duration = 0;
    int width = 0, height = 0;
    Rational fps{0, 1};
    int sampleRate = 0;
    int channels = 0;
    QString videoCodec, audioCodec;
    QString fileName() const;
};

// Percentages for zoom, position and margins. Rotation is in clockwise degrees.
struct Framing {
    enum Field { Zoom, X, Y, Left, Right, Top, Bottom, Rotation, Count };
    std::array<double,Count> values{100,0,0,0,0,0,0,0};
    static double minimum(int i) { return i==Rotation?-360:i==Zoom?10:(i==X || i==Y)?-400:0; }
    static double maximum(int i) { return i==Rotation?360:i==Zoom?800:(i==X || i==Y)?400:49; }
    bool operator==(const Framing& other) const { return values==other.values; }
};
using PanKeys = std::map<Time,Framing>;

struct ClipColor {
    // Exposure is in hundredths of a stop, other controls are relative percentages.
    int exposure = 0;
    int contrast = 0;
    int saturation = 0;
    int temperature = 0;

    bool operator==(const ClipColor& other) const {
        return exposure == other.exposure && contrast == other.contrast &&
               saturation == other.saturation && temperature == other.temperature;
    }
    bool isNeutral() const { return *this == ClipColor{}; }
};

struct TitleStyle {
    QString text = "Título";
    QString family = "Segoe UI";
    double size = 8; // Font pixel size as a percentage of the shorter canvas side.
    double x = 50, y = 80;
    QColor color = Qt::white;
    QColor outlineColor = Qt::black;
    double outline = 5; // Stroke width as a percentage of the font size.
    bool bold = true, italic = false, shadow = true;

    QJsonObject toJson() const;
    static TitleStyle fromJson(const QJsonObject& json);
    bool operator==(const TitleStyle& other) const;
};

struct Event {
    int id = 0;
    int mediaId = 0;
    Time start = 0;      // position on timeline
    Time length = 0;     // duration on timeline
    Time offset = 0;     // in-point inside the source media
    Time fadeIn = 0;
    Time fadeOut = 0;
    double gain = 1.0;   // opacity (video) or volume (audio)
    int groupId = 0;     // events sharing groupId move together (A/V link)
    bool selected = false;
    PanKeys pan; // Source times keep motion aligned through splits and trims.
    ClipColor color;
    std::optional<TitleStyle> title;
    Framing framingAt(Time source) const;
    Time end() const { return start + length; }
};

// A crossfade spans the shared time between two consecutive clips.
// A clip fully contained in another keeps its original overlay behavior.
inline Time overlapDuration(const Event& left, const Event& right) {
    if (left.start >= right.start || left.end() >= right.end()) return 0;
    return left.end() > right.start ? left.end() - right.start : 0;
}

struct Track {
    int id = 0;
    TrackType type = TrackType::Video;
    QString name;
    QColor color;
    bool mute = false;
    bool solo = false;
    double level = 1.0;  // composite level (video) / volume (audio)
    int height = 72;     // UI height in pixels
    std::vector<Event> events;
};

struct Marker {
    Time time = 0;
    QString name;
};

struct ProjectData {
    int width = 1920;
    int height = 1080;
    Rational fps{60, 1};
    int sampleRate = 48000;
    std::vector<MediaInfo> media; // Sorted by ID, with new media appended as IDs are assigned.
    std::vector<Track> tracks;
    std::vector<Marker> markers;
    bool fillFrame = false;
    bool autoCrossfade = true;
    bool smoothGaps = false;
    int nextId = 1;
    int activeEventId = 0; // Explicit selection, transient like Event::selected (included in undo).

    int newId() { return nextId++; }
    const MediaInfo* findMedia(int id) const;
    Track* findTrack(int id);
    void assignTrackColors();
    Time duration() const;

    QJsonObject toJson() const;
    static ProjectData fromJson(const QJsonObject& o);
};

using ProjectSnapshot = std::shared_ptr<const ProjectData>;

// Undo stack based on full snapshots: robust and cheap for a project model this size.
class UndoStack {
public:
    void push(const ProjectData& before, const QString& label) {
        m_undo.push_back({before, label});
        if (m_undo.size() > 200) m_undo.erase(m_undo.begin());
        m_redo.clear();
    }
    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }
    bool undo(ProjectData& current) {
        if (m_undo.empty()) return false;
        m_redo.push_back({current, m_undo.back().label});
        current = m_undo.back().data;
        m_undo.pop_back();
        return true;
    }
    bool redo(ProjectData& current) {
        if (m_redo.empty()) return false;
        m_undo.push_back({current, m_redo.back().label});
        current = m_redo.back().data;
        m_redo.pop_back();
        return true;
    }
    QString undoLabel() const { return m_undo.empty() ? QString() : m_undo.back().label; }
    QString redoLabel() const { return m_redo.empty() ? QString() : m_redo.back().label; }
    void clear() { m_undo.clear(); m_redo.clear(); }
private:
    struct Entry { ProjectData data; QString label; };
    std::vector<Entry> m_undo, m_redo;
};
