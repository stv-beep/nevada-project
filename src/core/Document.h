#pragma once
#include "core/Project.h"
#include <QObject>

// Owns the project being edited, undo history and editing state
// (cursor, loop region, snapping...). All edits go through here.
class Document : public QObject {
    Q_OBJECT
public:
    explicit Document(QObject* parent = nullptr);

    ProjectData data;
    UndoStack undo;
    QString filePath;
    bool modified = false;

    // editing state
    Time cursor = 0;
    Time loopStart = 0, loopEnd = 0;
    bool loopPlayback = false;
    bool snapping = true;
    bool autoRipple = false;
    bool ignoreGrouping = false;
    int stillFrames = 0; // Zero preserves the five-second default.
    int selectedTrackId = 0;

    Time frameTime() const { return frameToTime(1, data.fps); }
    Time snap(Time t) const { return snapToFrame(t, data.fps); }
    bool hasLoop() const { return loopEnd > loopStart; }

    // Call before mutating `data` (records undo), then call commit().
    void checkpoint(const QString& label);
    void commit();             // notifies listeners that `data` changed
    void setCursor(Time t);
    void setLoop(Time a, Time b);
    void resetNew();

    // ---- editing commands (VEGAS semantics) ----
    void addTrack(TrackType type);
    void deleteSelectedTrack();
    void moveTrack(int id,int destination);
    int addMediaToTimeline(int mediaId, Time at, int preferredTrackId, bool newTracks = false);
    void addMediaToTimeline(const QList<int>& mediaIds, Time at, int preferredTrackId, bool newTracks);
    enum class ImportTarget { ExistingTracks, NewTracks, Timelapse };
    void importMedia(std::vector<MediaInfo> media, Time at, int track, ImportTarget target);
    Time mediaEnd(const MediaInfo& media, Time at) const;
    int addTitle(Time at, int preferredTrackId, const TitleStyle& style);
    void setTitle(int eventId, const TitleStyle& style);
    void splitAtCursor();                 // S
    struct MulticamSelection {
        std::vector<int> events; // Timeline track order is camera order.
        Time start = 0, end = 0;
    };
    using MulticamCuts = std::map<Time, int>; // Start time of each angle, zero-based camera index.
    std::optional<MulticamSelection> multicamSelection() const;
    bool applyMulticamCuts(const MulticamCuts& cuts);
    void deleteSelected();                // Delete
    void trimStartToCursor();             // Alt+[
    void trimEndToCursor();               // Alt+]
    enum class Edge { Start, End, FadeIn, FadeOut };
    std::vector<Event> edgePreview(int id, Edge edge, Time target);
    void editEdge(int id, Edge edge, Time target);
    void setEventGain(int id, double gain);
    static constexpr double minTrackVolumeDb = -60.0, maxTrackVolumeDb = 24.0;
    void setTrackVolumeDb(int id, double db);
    void setTrackColor(int id, QColor color, int linkedGroup=0);
    void copyClipColor(int id);
    void pasteClipColor(int id);
    bool hasCopiedClipColor() const { return m_copiedColor.has_value(); }
    void trimToLoop();                    // Ctrl+T
    void selectAll();                     // Ctrl+A
    void deselectAll();
    void groupSelected();                 // G
    bool ungroupSelected();               // U
    void moveSelectedBy(Time delta, int from=0, int to=0);      // numpad 4/6
    void addMarker(QString name = {});    // M
    void renameMarker(int index, QString name);
    void deleteMarker(int index);
    std::optional<Time> adjacentMarker(bool forward) const;
    void copySelected();                  // Ctrl+C
    void cutSelected();                   // Ctrl+X
    void paste();                         // Ctrl+V
    void undoEdit();
    void redoEdit();

    // navigation helpers
    Time prevEditPoint(Time t) const;
    Time nextEditPoint(Time t) const;
    int selectedCount() const;
    void selectWithGroup(int eventId, bool additive);
    Event* findEvent(int eventId, Track** track = nullptr);

signals:
    void changed();          // project data changed
    void cursorChanged(Time t);
    void loopChanged();
    void stateChanged();     // snapping/ripple/etc toggles or undo availability

private:
    int createTrack(TrackType type);
    int insertMedia(const MediaInfo& media, Time at, int track, bool newTracks, bool select);
    void sortEvents();
    void rippleAfter(const std::vector<std::pair<int, Time>>& cuts);
    bool supportsClipColor(const Event& event) const;
    struct ClipItem { int trackOffset; TrackType type; Event ev; };
    std::vector<ClipItem> m_clipboard;
    std::optional<ClipColor> m_copiedColor;
};
